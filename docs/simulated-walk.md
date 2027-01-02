# Simulated walk

`simulation/simulated_walk.cpp` moves someone round an invented path of 2.4 km. It can also leave the path, in a given direction or by following the arrow of the device. All sensors belong to that one walker, so their measurements fit together. The map lies in the North Sea, so no real place is on it.

| Part | What it does | Size |
| --- | --- | --- |
| Walker | 1.3 m/s with small changes, steps of 72 cm | Assumed |
| GPS | An error that drifts, and is a new one after about half a minute | 2.5 m in each direction, 6 m under trees |
| | Search after power-on | 4 seconds |
| | Can be blocked, or jump 230 m away | |
| Motion sensor | Gravity plus one wave per step, with noise, for a device that hangs at an angle | 0.25 g |
| | Running: a push of 0.6 of each step, and floating in between | 2.6 g, sideways 0.7 g |
| | Lying on the back: gravity comes from the front | |
| Compass | 2° between magnetic and true north, up to 6° from metal nearby, and noise from the swinging body | 5° noise |

For the [walks without GPS](without-gps.md), `Person::Random` makes another walker for each seed:

| What differs | Size |
| --- | --- |
| Step length at the usual speed | 72 cm, with a standard deviation of 6 cm |
| The same on the way, over about two minutes | 4% |
| Pace, over about five minutes | 7% |
| Magnetic north | 2° east, with a standard deviation of 1° |
| Metal on the body | 0° to 8° at most, in any direction |
| How the device is turned on the vest | 5° |
| Metal along the path, over about a minute | 4° |

The wave of a runner was shaped after the six people in PAMAP2 that the [activity model](activity.md) learned from. That the model recognises this walker is therefore no proof that it works on people.

**All these sizes are estimates.** They test whether the code handles such errors, and tell nothing about a real receiver or compass. Gates 1, 2 and 4 measure those.

The steps are more regular than those of a person. The step counter finds every one of them in half an hour of simulated walking, which it will not do on a real body.

The random numbers come from a seed, so a test sees the same walk every time.
