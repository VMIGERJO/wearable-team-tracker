# Activity

The device tells lying still, walking and running apart with a small neural network (TT-12). It needs a motion sensor, so the T-Echo Lite can't do it. The code is in `core/src/activity.cpp`.

`Tracker::Activity()` gives the answer of this second. Nothing else uses it yet: it is not stored with the track, and it does not go to teammates.

| Answer | Meaning |
| --- | --- |
| Lying | The body is down, on the back, the side or the front |
| Upright | Sitting, or on the feet without walking |
| Walking | Also on stairs |
| Running | |
| Unknown | Too few steps since power-on, or no motion sensor |

TT-12 asks for three activities. Upright was added because a wearer stands still often, and a model with three answers would have to call that lying or walking.

"Lying still" says nothing about someone's health.

## Which way is up

A sensor that hangs at an angle measures something else for the same movement. The device first learns where up is: the average direction of gravity in the seconds with a step. After 8 of those seconds it knows enough, and then it keeps following slowly. Each sample is split in two numbers, the acceleration along that direction and the one across it. The model sees only those, so it doesn't matter how the device is turned.

The price is that there is no answer before the first steps, and so none for someone who switches the device on while lying down. The direction is only in memory, and is learned again after a power cut.

## The model

It looks at the last 128 samples, 2.56 seconds, and answers every second.

| Layer | Output | Trained numbers |
| --- | --- | --- |
| Convolution over 7 moments | 8 values at 61 moments | 120 |
| Convolution over 5 moments | 16 values at 29 moments | 656 |
| Convolution over 5 moments | 16 values at 13 moments | 1,296 |
| Average over the moments, then one score for each activity | 4 scores | 68 |

A convolution slides the same small set of weights over time, so it finds a step wherever it is in the window. Together the layers have 2,140 numbers, 8.6 kB as 32-bit floats, and take about 42,000 multiplications for one answer. The time on a chip has not been measured.

The calculation is about 50 lines of C++ without a library. The cold chain logger uses LiteRT for its forecast, but this project also has to run on a second chip, and one kind of layer needs little code. A test compares the scores with those of Keras.

A damaged weight can give a wrong answer, but the sizes are fixed when the program is compiled, so it can't make the code read outside its memory. A result that is not a number gives unknown.

## Training

The recordings are from [PAMAP2](https://archive.ics.uci.edu/dataset/231/pamap2+physical+activity+monitoring): nine people with a sensor on the chest. The ninth only jumped rope and is left out. Persons 105 and 108 were set apart before the first training, and the model learned from the other six.

Nordic walking and stairs count as walking in the training, and ironing and vacuum cleaning as upright. Without them, the model called bending over and going down the stairs running. Cycling and jumping rope are not in the training.

```bash
curl -o pamap2.zip "https://archive.ics.uci.edu/static/public/231/pamap2+physical+activity+monitoring.zip"   # 690 MB
pip install tensorflow==2.22.1 numpy==2.3.5
python3 model/recordings.py pamap2.zip build/recordings tests/recordings
mkdir -p build/windows
for file in build/recordings/*.bin; do build/activity_windows $file build/windows/$(basename $file .bin).f32; done
python3 model/train.py compare build/windows      # leaves out each of the six in turn
python3 model/train.py final build/windows core/src/activity_model.cpp
```

`activity_windows` prepares the input with the code of the device, so that training and device can't differ. On the same computer, the same recordings give the same model, byte for byte.

## Compared with three limits

`train.py` also has a rule without AI: lying if the average acceleration along up is below 0.5 g, and otherwise upright, walking or running by how much it varies (limits at 0.15 g and 0.65 g). The limits were set by looking at the six people of the training.

| On the two people set apart | Model | Three limits |
| --- | --- | --- |
| Lying, walking and running together | 95.0% | 95.4% |
| Upright | 96.7% | 98.8% |
| Down the stairs, seen as walking | 85% | 74% |
| Cycling, seen as walking | 42% | 47% |

For what TT-12 asks, the model is no better than the rule. It is a little better on stairs. It stays because TT-12 asks for a model, and gate 4 has to compare both again with the real sensor. If the rule still does as well there, the rule is the better choice for the device.

## Known limits

- Eight people is few, and all but one of the nine in PAMAP2 are men, 27 years old on average.
- The recordings come from another sensor than the one on the T-Beam Supreme, strapped tightly to the chest. A device that swings on a vest will measure something else.
- The sensor of PAMAP2 measures up to 16 g. The [driver](firmware.md#from-chip-to-logic) uses the same range on the T-Beam Supreme, so that the steps of a runner are not cut off. That has not been tried with the real chip.
- Someone who leans back halfway is between upright and lying, and the answer can be either.
- On a bicycle the answer is walking or upright.

## Model card

Made with reference to NATO's Principles of Responsible Use of AI.

| | |
| --- | --- |
| Purpose | Tell what the wearer is doing: lying, upright, walking or running |
| Not for | Saying whether someone is well, hurt or asleep |
| Data | PAMAP2, six people for training and two for the test |
| Known failures | The seconds in which someone lies down, gets up, starts or stops |
| Human check | Nothing happens by itself on this answer |
| When it fails | The track, the route and the radio don't use it, and work as before |
