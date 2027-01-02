"""Turns the public PAMAP2 recordings into what the tracker would measure.

PAMAP2 has nine people with a motion sensor on the chest, among other places. This takes the
acceleration from there, 50 times a second in thousandths of g as in devices.hpp, and keeps the label
of each moment. Download the dataset from https://archive.ics.uci.edu/dataset/231 and run:

    python3 model/recordings.py pamap2.zip build/recordings tests/recordings
"""

import io
import sys
import zipfile
from collections.abc import Iterator
from pathlib import Path

import numpy as np

STANDARD_GRAVITY = 9.80665
# Columns of a recording. The chest sensor starts at column 20 with its temperature, and the next
# three are the acceleration up to 16 g.
LABEL, CHEST = 1, (21, 22, 23)
# The labels of PAMAP2 that the model has to tell apart. The numbers on the right are those of
# Activity in activity.hpp. Sitting and standing are both upright.
LYING, UPRIGHT, WALKING, RUNNING = 1, 2, 3, 4
ACTIVITIES = {1: LYING, 2: UPRIGHT, 3: UPRIGHT, 4: WALKING, 5: RUNNING}
# Anything else that someone did is kept with this number plus that of PAMAP2, to see what the model
# makes of it. 0 is the time in between, when it is not known what someone did.
OTHER = 100
SECONDS_TO_LEARN = 30
# train.py keeps these people out of the training. Their recordings are in the repository, for
# tests/activity_test.cpp.
TEST_PEOPLE = (105, 108)
ROW = np.dtype([("label", "<i2"), ("x", "<i2"), ("y", "<i2"), ("z", "<i2")])


def read(file: io.BufferedIOBase) -> tuple[np.ndarray, np.ndarray]:
    """The label and the acceleration in m/s², 100 times a second."""
    rows = np.loadtxt(file, usecols=(LABEL, *CHEST))
    labels, movement = rows[:, 0].astype(int), rows[:, 1:]
    # The wireless link lost some samples.
    at = np.arange(len(rows))
    for axis in movement.T:
        lost = np.isnan(axis)
        axis[lost] = np.interp(at[lost], at[~lost], axis[~lost])
    return labels, movement


def as_tracker(labels: np.ndarray, movement: np.ndarray) -> np.ndarray:
    """Two samples become one, and the label is that of the first."""
    count = len(labels) // 2
    halved = movement[: 2 * count].reshape(count, 2, 3).mean(1)
    rows = np.zeros(count, ROW)
    rows["label"] = [ACTIVITIES.get(n, OTHER + n if n else 0) for n in labels[: 2 * count : 2]]
    thousandths = np.clip(np.rint(halved / STANDARD_GRAVITY * 1000), -32768, 32767)
    rows["x"], rows["y"], rows["z"] = thousandths.T
    return rows


def walk_first(rows: np.ndarray) -> np.ndarray:
    """The tracker learns from some steps which way is up, but these people first lay down.

    So the first seconds of walking also come at the start. They lose their label, so that they don't
    count in the training or the test.
    """
    walking = np.flatnonzero(rows["label"] == WALKING)[: 50 * SECONDS_TO_LEARN]
    rows["label"][walking] = 0
    return np.concatenate([rows[walking], rows])


def people(archive: Path) -> Iterator[tuple[int, np.ndarray]]:
    """The archive holds another archive in newer downloads."""
    with zipfile.ZipFile(archive) as outer:
        inner = [name for name in outer.namelist() if name.endswith(".zip")]
        source = zipfile.ZipFile(io.BytesIO(outer.read(inner[0]))) if inner else outer
        for name in sorted(source.namelist()):
            if "/Protocol/subject" in name and name.endswith(".dat"):
                with source.open(name) as file:
                    yield int(Path(name).stem.removeprefix("subject")), as_tracker(*read(file))


def main(archive: Path, output: Path, tests: Path) -> None:
    output.mkdir(parents=True, exist_ok=True)
    tests.mkdir(parents=True, exist_ok=True)
    for person, rows in people(archive):
        if not (rows["label"] == WALKING).any():
            continue  # the ninth person only jumped rope
        rows = walk_first(rows)
        rows.tofile(output / f"{person}.bin")
        if person in TEST_PEOPLE:
            asked = np.isin(rows["label"], (LYING, UPRIGHT, WALKING, RUNNING))
            asked[: 50 * SECONDS_TO_LEARN] = True
            rows[asked].tofile(tests / f"{person}.bin")
        seconds = {
            int(label): round(int((rows["label"] == label).sum()) / 50)
            for label in np.unique(rows["label"])
        }
        print(person, seconds)


if __name__ == "__main__":
    main(*(Path(name) for name in sys.argv[1:4]))
