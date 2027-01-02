# Without GPS

When GPS is gone, or gives a position that nobody can have reached, the device goes on from steps and compass (TT-10). This is called dead reckoning. It works on a board with a motion sensor and a compass, which now is only the T-Beam Supreme. The T-Echo Lite keeps its last position and shows how old it is.

The estimate comes with a circle in which the wearer should be. The code is in `core/src/dead_reckoning.cpp`.

## What it learns

Step length and compass differ from person to person, so the device measures both while GPS works. Each time the wearer has walked 60 m, it compares that stretch with what GPS says. It learns four numbers:

| Number | Why |
| --- | --- |
| Metres per step for each step per second | Someone who takes more steps in a second also takes longer ones |
| Compass error that is always the same | The device hangs a bit turned on the vest |
| Compass error towards north and south, and towards east and west | Metal on the body pulls the needle aside, by another angle in each direction |

The method is recursive least squares. After each stretch it corrects the four numbers a little, and it also keeps how unsure it still is of each one. Nothing from before has to stay in memory. A stretch that differs by more than four standard deviations is skipped, because that was a ride and not a walk.

The difference between magnetic and true north comes from the [World Magnetic Model 2025](https://www.ncei.noaa.gov/products/world-magnetic-model), which is valid until the end of 2029. The device calculates it once, at the first GPS position after power-on. At the place of the simulated walk it is 2.2° to the east. The arrow on the screen uses it as well.

## The circle

The radius follows from what the device is unsure of: the place where GPS stopped, the four numbers, and 0.7 m² for every metre walked, for what changes on the way. It is 2.7 standard deviations. In two directions, 2.45 would hold 95% at one moment. The wearer has to be inside during the whole walk, and that takes a little more.

The circle only grows until GPS is back. When the compass stops too, every metre walked is added to the radius, because it could be a metre in any direction.

## What the rest does with it

| Part | Without GPS |
| --- | --- |
| Track | Goes on in slots of [their own kind](track.md#estimated-points), with the radius |
| Way back | Includes the estimated part |
| Warning off the route | Waits until the wearer is outside the circle as well, so a wrong turn is noticed later |
| Arrow | Goes on |
| Messages to the team | Carry the estimate and its radius, also in a call for help |
| Saving a place | Refused, because the estimate could lead to another place later |

## How good it is in simulation

`build/lose_gps` lets walkers lose GPS. Each has another step length, pace and compass error, and half of them leave the path and turn every few minutes. This table is for 1,000 walkers in each row, with seeds 1001 to 2000.

| Where | GPS before | Walked without GPS | At most 100 m off | Error, median | 90% of the errors are below | Radius, median | Never outside the circle |
| --- | --- | --- | --- | --- | --- | --- | --- |
| Path | 5 to 30 minutes | 500 m | 99.7% | 32 m | 57 m | 88 m | 98.8% |
| Path | 5 to 30 minutes | 1 km | 92.2% | 50 m | 94 m | 150 m | 98.2% |
| Path | 5 to 30 minutes | 3 km | 55.4% | 94 m | 169 m | 295 m | 97.3% |
| Anywhere | 5 to 30 minutes | 500 m | 99.4% | 30 m | 58 m | 88 m | 99.2% |
| Anywhere | 5 to 30 minutes | 1 km | 91.4% | 49 m | 96 m | 149 m | 98.8% |
| Anywhere | 5 to 30 minutes | 3 km | 48.3% | 103 m | 201 m | 356 m | 98.1% |
| Path | 1 minute | 1 km | 65.8% | 75 m | 154 m | 238 m | 96.9% |
| Anywhere | 1 minute | 1 km | 65.6% | 80 m | 173 m | 249 m | 97.3% |

After one minute of GPS the device has learned almost nothing, and TT-11 is not met. The circle is larger then, and still holds.

## Known limits

- All errors are simulated, and their sizes are estimates. See [the simulated walk](simulated-walk.md). A compass on a real body can be worse.
- After a restart without GPS there is no estimate. The last position and the learned numbers are only in memory.
- GPS that drifts away slowly is believed, and so is a jump that lasts long enough. The device then starts from a wrong place and doesn't know it.
- In the simulation GPS stops at once. A real receiver often gets worse first, for instance between houses, and that last position counts as the start.
- A ride without GPS is not noticed. The estimate stays where the walking stopped.
- Running, stairs and walking backwards were not tried.
- A way back over an estimated stretch is as far off as the estimate was, also when GPS works again.
