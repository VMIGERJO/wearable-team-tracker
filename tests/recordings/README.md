# Recordings of real people

The acceleration at the chest of persons 105 and 108 of PAMAP2, for `tests/activity_test.cpp`. The model was not trained on them.

Source: Attila Reiss, [PAMAP2 Physical Activity Monitoring](https://archive.ics.uci.edu/dataset/231/pamap2+physical+activity+monitoring), UCI Machine Learning Repository, 2012, [doi:10.24432/C5NW2H](https://doi.org/10.24432/C5NW2H), licensed under [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/). The dataset gives people only a number.

Changed by `model/recordings.py`: only lying, sitting, standing, walking and running, 50 samples a second instead of 100, in thousandths of g. The first 30 seconds of walking come first and have label 0, so that the device can learn which way is up.

Each sample has four 16-bit numbers, lowest byte first: the label (1 lying, 2 sitting or standing, 3 walking, 4 running) and the acceleration in three directions.
