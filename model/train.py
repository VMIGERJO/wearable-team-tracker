"""Trains the activity model on people from PAMAP2 and writes it as C++ code for the tracker.

    python3 model/train.py compare build/windows      # each person in turn is left out
    python3 model/train.py final build/windows core/src/activity_model.cpp

The rows come from `build/activity_windows`, which prepares them with the code of the tracker.
"""

import os
import sys
from pathlib import Path

os.environ["TF_DETERMINISTIC_OPS"] = "1"

import keras
import numpy as np

SAMPLES, CHANNELS = 128, 2
ACTIVITIES = ("lying", "upright", "walking", "running")
LYING, UPRIGHT, WALKING, RUNNING = range(len(ACTIVITIES))
# Other activities in PAMAP2, by the label that recordings.py gives them minus 1. Without them the
# model took bending over for running, and going down the stairs too.
COUNTS_AS = {
    106: WALKING,  # Nordic walking
    111: WALKING,  # up the stairs
    112: WALKING,  # down the stairs
    115: UPRIGHT,  # vacuum cleaning
    116: UPRIGHT,  # ironing
}
# Chosen before anything was trained, and only used by tests/activity_test.cpp.
TEST_PEOPLE = (105, 108)
SEED = 1
EPOCHS = 30
BATCH = 64
# The same sizes as in activity_model.hpp: outputs and width.
LAYERS = ((8, 7), (16, 5), (16, 5))

Rows = tuple[np.ndarray, np.ndarray]


def load(folder: Path, person: int) -> Rows:
    rows = np.fromfile(folder / f"{person}.f32", np.float32).reshape(-1, 1 + SAMPLES * CHANNELS)
    return rows[:, 1:].reshape(-1, SAMPLES, CHANNELS), rows[:, 0].astype(int) - 1


def lessons(rows: Rows) -> Rows:
    """What the model learns from: the four activities, and others that belong with one of them."""
    inputs, labels = rows
    answers = np.where(labels < len(ACTIVITIES), labels, -1)
    for activity, answer in COUNTS_AS.items():
        answers[labels == activity] = answer
    return inputs[answers >= 0], answers[answers >= 0]


def network() -> keras.Sequential:
    slides = [keras.layers.Conv1D(out, width, 2, activation="relu") for out, width in LAYERS]
    return keras.Sequential(
        [
            keras.Input((SAMPLES, CHANNELS)),
            *slides,
            keras.layers.GlobalAveragePooling1D(),
            keras.layers.Dense(len(ACTIVITIES)),
        ]
    )


def train(people: list[Rows]) -> keras.Sequential:
    keras.utils.set_random_seed(SEED)
    inputs = np.concatenate([inputs for inputs, _ in people])
    labels = np.concatenate([labels for _, labels in people])
    # Every activity counts the same, however long it was recorded.
    counts = np.bincount(labels, minlength=len(ACTIVITIES))
    weights = (len(labels) / len(ACTIVITIES) / counts)[labels]
    model = network()
    steps = EPOCHS * (len(labels) // BATCH + 1)
    model.compile(
        optimizer=keras.optimizers.Adam(keras.optimizers.schedules.CosineDecay(3e-3, steps)),
        loss=keras.losses.SparseCategoricalCrossentropy(from_logits=True),
    )
    model.fit(inputs, labels, BATCH, EPOCHS, sample_weight=weights, verbose=0)
    return model


def rule(inputs: np.ndarray) -> np.ndarray:
    """Three limits by hand, to compare with: how far the wearer leans, and how much it bounces."""
    up, bounce = inputs[:, :, 0].mean(1) + 1, inputs[:, :, 0].std(1)
    still = np.where(up < 0.5, LYING, UPRIGHT)
    moving = np.where(bounce < 0.65, WALKING, RUNNING)
    return np.where((bounce < 0.15) | (up < 0.5), still, moving)


def show(title: str, answers: np.ndarray, labels: np.ndarray) -> list[float]:
    """Prints which share of the windows is right, for each activity."""
    shares = [
        float((answers[labels == n] == n).mean()) if (labels == n).any() else float("nan")
        for n in range(len(ACTIVITIES))
    ]
    print(title, *(f"{share:.1%}" for share in shares), sep="\t")
    return shares


def compare(folder: Path) -> None:
    everyone = {
        int(file.stem): load(folder, int(file.stem))
        for file in sorted(folder.glob("*.f32"))
        if int(file.stem) not in TEST_PEOPLE
    }
    print("left out", *ACTIVITIES, sep="\t")
    models, rules = [], []
    for person, (inputs, labels) in everyone.items():
        others = [lessons(rows) for number, rows in everyone.items() if number != person]
        answers = train(others).predict(inputs, verbose=0).argmax(1)
        models.append(show(f"{person} model", answers, labels))
        rules.append(show(f"{person} rule", rule(inputs), labels))
    for name, shares in (("model", models), ("rule", rules)):
        print(f"all {name}", *(f"{share:.1%}" for share in np.nanmean(shares, 0)), sep="\t")


def numbers(values: np.ndarray, indent: str) -> str:
    texts = [f"{value:.8g}" for value in values.astype(np.float32).ravel()]
    texts = [(text if {".", "e"} & set(text) else text + ".0") + "F" for text in texts]
    lines, line = [], indent
    for text in texts:
        if len(line) + len(text) > 96:
            lines.append(line.rstrip())
            line = indent
        line += text + ", "
    return "\n".join([*lines, line.rstrip()])


def as_code(model: keras.Sequential) -> str:
    parts = [
        "// Made by model/train.py from PAMAP2 (CC BY 4.0). Do not edit. docs/activity.md says where the",
        "// recordings come from.",
        '#include "team_tracker/activity_model.hpp"',
        "",
        "namespace team_tracker::activity_model {",
        "",
    ]
    layers = [layer for layer in model.layers if layer.get_weights()]
    for name, layer in zip(("First", "Second", "Third", "Last"), layers, strict=True):
        weights, bias = layer.get_weights()
        # Keras has the outputs last, and the tracker reads the numbers of one output in a row.
        by_output = np.moveaxis(weights, -1, 0)
        parts += [
            f"const {name} k{name}{{",
            "    {{",
            numbers(by_output, " " * 8),
            "    }},",
            "    {{",
            numbers(bias, " " * 8),
            "    }},",
            "};",
            "",
        ]
    parts.append("}  // namespace team_tracker::activity_model\n")
    return "\n".join(parts)


def final(folder: Path, output: Path) -> None:
    people = [int(file.stem) for file in sorted(folder.glob("*.f32"))]
    model = train([lessons(load(folder, n)) for n in people if n not in TEST_PEOPLE])
    output.write_text(as_code(model))
    print(f"{model.count_params()} numbers, {4 * model.count_params() / 1000:.1f} kB")
    wave = np.sin(0.1 * np.arange(SAMPLES * CHANNELS, dtype=np.float32))
    scores = model.predict(wave.reshape(1, SAMPLES, CHANNELS), verbose=0)[0]
    print("scores of a wave, for tests/activity_test.cpp:", *(f"{score:.4f}" for score in scores))


if __name__ == "__main__":
    if sys.argv[1] == "compare":
        compare(Path(sys.argv[2]))
    else:
        final(Path(sys.argv[2]), Path(sys.argv[3]))
