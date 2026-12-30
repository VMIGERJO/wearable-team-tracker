# M2 test report

Date: 30 December 2026. Scope: following a route, the warning and the way back, on Linux. All 582 tests pass or are skipped for a board without GPS, with checks for memory errors and undefined behaviour switched on. They are 194 tests, built once for each of three boards. All results here are simulated.

In the walks below, the simulated walker sees no map and turns to where the arrow points. Each walk is repeated with 10 walkers, who have different GPS and compass errors. The two routes were made by the routes app, over an invented network of paths.

## Follow a route (TT-08)

| Test | Result |
| --- | --- |
| Once round a route of 2.4 km | All arrive, without a false warning. At most 18 m from the path with a compass, 30 m without |
| A route out and back over the same path | All arrive. The turning point is recognised |
| A wrong turn after 15 minutes | The warning comes at the third position over the limit. The arrow leads back within 90 seconds |
| GPS jump of 230 m for 10 seconds | No warning |
| Power cut on the way back of an out and back route | After 45 seconds of walking the device knows that it is on the way back |
| A route text cut off at every byte, or with random damage | Refused, or read as a valid route. No memory error |

## Guide back (TT-09)

| Test | Result |
| --- | --- |
| Back to the start after 1000 seconds, along the track | All arrive. At most 21 m from the track with a compass, 34 m without |
| Back to a saved point after a power cut | All arrive within 35 m of it |
| Back in a straight line | All arrive |
| A track with a loop or a dead end | Left out of the way back |
| Two streets 40 m apart | Kept apart |
| A winding track of 45 km | Fits in 800 points, and stays within the margin that it reports |

The distances contain the GPS error of the simulation. They say nothing about a real receiver.

To check that the tests can fail, 28 faults were put in the code one at a time. The tests caught 20. The other 8 now have a test that catches them.

## Not proven yet

- Following a real route with real GPS and a real compass. That is for gate 2.
- Whether 35 m and three positions are good limits between houses or under trees. The simulated GPS error is an estimate.
- That a person can follow the arrow. The simulated walker always does what it says.
- Speed and memory on a chip.
- Showing it on a screen. There is no code for one yet.
- Getting a route from the routes app into the device. The tests read a file. The connection comes with M3, and so does keeping the route after a power cut.
