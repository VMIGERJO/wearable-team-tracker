# M5 test report

Date: 1 January 2027. Scope: changing radio settings, repair data and a route by radio (TT-05 to TT-07), on Linux. Of 1,047 tests, 935 pass and 112 are skipped on a board without the part that they need. They are 349 tests, built once for each of three boards, with checks for memory errors and undefined behaviour switched on. The radio, the walkers, GPS and the flash are simulated.

## Radio settings (TT-05)

| Test | Result |
| --- | --- |
| 45% of the messages get lost | The team agrees on a setting with more reach, and all devices start it within the same second |
| The losses stop after one change | The team stays on the strong setting, and does not go on to the far one |
| A device is out of contact during the change | Back in contact within 10 minutes. Tried at 24 moments, with 30% of the messages lost |
| A device restarts after the change | Finds the setting of the team within 5 minutes, and does not pull the others back |
| A device without GPS starts while the team uses another setting | Finds the team |
| Two devices of the team still miss each other | The team does not go back to less reach |
| Everyone is close together again | Back to the usual setting within 2 hours |
| A call for help in each setting | Confirmed within 22 seconds |
| A call from a place that only the far setting reaches | Confirmed within 270 seconds, in the common rounds |
| The busiest hour of each device | Below 1% in the first band and 10% in the second |

## Repair data (TT-06)

| Test | Result |
| --- | --- |
| 30% of the messages lost at random, eight devices, four hours | At least 90% of the positions arrive between every two devices. Without repair it would be less than 75% for the worst two |
| Positions that were filled in | The same place and time as where the teammate was |
| A teammate restarts | Does not count as a loss |

## A route by radio (TT-07)

| Test | Result |
| --- | --- |
| A route of 3 kB to one teammate, 20% of the pieces lost | Complete within 400 seconds |
| A route of 10 kB to seven teammates, 20% lost for each of them | Complete for all seven |
| 20% of the pieces lost in a row | Complete |
| Every combination of losses in a small route | Complete whenever enough pieces are left |
| Positions and calls while a route goes out | No collisions, and a call is confirmed within 22 seconds |
| Two people share a route at the same time | One waits, and both routes arrive |
| A damaged or replaced route | Dropped |

With random losses, a short unlucky streak can take more pieces than there are spares. The sender then has to send the route again.

## Settings compared

[Lost messages](losses.md#what-the-settings-give) has the table. In a team that is spread out, changing brings the missing positions from 28.5% to 1.4%. A team that always uses the strong setting gets 3.7% and sends less than half as long. When losses have nothing to do with distance, changing does not help and costs energy.

## The demo

Its 53 tests pass. They run the compiled device code, and cover a change of setting, positions that are filled in, and a route to all seven teammates. The page was opened in Chromium on a wide and a narrow screen.

## Faults put in on purpose

To check that the tests can fail, 36 faults were put in the device code one at a time. In the first round, 7 of 35 went unnoticed. One of those was in code that turned out to be unnecessary, and that code is gone. New tests were added for the other six. The 35 faults that remain are now all caught.

The code of this milestone was written before most of its tests. The faults were the check that the tests can fail.

## Not proven yet

- How far each setting reaches with real antennas, hills and bodies. That is for gate 3, and so is the assumption of 35 dB for each tenfold distance.
- How fast a real radio chip changes its setting. The simulated one does it at once, and a device changes twice in every round for the pieces of a route.
- The power that leaves a real antenna, which has to stay below the limit of each band.
- Accepting a route that came by radio. The device keeps it, and there is no screen or button to start it.
- Two people who can't hear each other and share a route at the same time. Their pieces can collide.
