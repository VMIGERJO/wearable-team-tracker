# M6 test report

Date: 2 January 2027. Scope: the position without GPS (TT-10, TT-11), on Linux. Of 1,200 tests, 1,033 pass and 167 are skipped on a board without the part that they need. They are 400 tests, built once for each of three boards, with checks for memory errors and undefined behaviour switched on. The walkers, GPS, the motion sensor, the compass and the radio are simulated.

## A thousand walks

1,000 walkers lose GPS after 5 to 30 minutes and go on for a kilometre. Each has another step length, pace and compass error. Half of them stay on the path, and half walk anywhere with a turn every few minutes.

| Requirement | Asked | Result |
| --- | --- | --- |
| TT-10: inside the circle | 95% of the walks | 98.4%, counted only when the walker was inside in every second |
| TT-11: at most 100 m off after 1 km | 90% of the walks | 90.9% |
| TT-10 after only one minute of GPS | 95% of the walks | 97.2% |

After one minute of GPS only about 66% are within 100 m, so TT-11 needs some minutes of walking with GPS first. [Without GPS](without-gps.md#how-good-it-is-in-simulation) has the whole table.

The settings were chosen on walks with seeds from 100,000 on. The first test, with seeds 1 to 1000, gave 95.5% and 96.3% inside the circle on the path and anywhere, and 93.9% and 94.6% after one minute of GPS. That last case was below the 95%, so the circle was made 10% larger. Seeds 1001 to 2000 had not been used before, and the results above are from those. TT-11 did not change by this, because it is about the estimate and not the circle.

TT-11 is met with less than one percentage point to spare. How much the simulated compass and step length vary was decided before the first test, and with larger errors it would not be met.

## The rest of TT-10

| Test | Result |
| --- | --- |
| Magnetic north at six places | Within 0.006° of the published test values of the World Magnetic Model 2025 |
| A wearer with short steps and a compass that is 12° off | Learned after 2 km round a square |
| GPS jumps 230 m away for ten seconds | The estimate takes its place, and is less than 30 m off |
| The compass stops as well | The radius grows by every metre walked |
| A ride with GPS | Changes nothing in what was learned |
| Back to the start of an 800-second walk without GPS, ten walkers | All arrive inside the circle. They end 50 to 117 m from the start, 8 of them within 100 m |
| Five minutes without GPS on a route | The walker finishes the route |
| Stored track | Points from GPS and estimates are never in one slot |
| Team | Teammates get the estimate with its radius, also in a call for help and in positions that are filled in later |
| Restart without GPS | No position, and no estimate from an old place |

## The demo

Its 56 tests pass. They run the compiled device code, and cover the circle, a jump, a wrong turn without GPS and the way back without GPS. The page was opened in Chrome on a wide and a narrow screen.

## Faults put in on purpose

To check that the tests can fail, 26 faults were put in the device code one at a time. The tests missed 4 of them in the first round. They were: a compass that stops, the largest radius in a slot, the wider warning limit in the guide, and rounding the time of an earlier position. New tests were added, and all 26 are now caught.

## A mistake from M3

`tools/tracker.py` put points in the wrong place, by up to a few metres, when GPS was missing for the first points of a slot or for some in the middle. It took the differences in the order of the points that were there. That is fixed and has a test.

## Not proven yet

- Everything about a real body: how regular the steps are, whether the counter finds them, and how far metal, a radio or a phone pulls the compass aside. That is for gate 4, and it may cost more accuracy than there is to spare.
- GPS that gets worse before it goes, as between houses. The simulated one stops at once.
- Running, stairs, and carrying the device another way than it was learned.
- How long the calculations take on a chip. They were only run on a laptop.
- Turning the device around to calibrate the compass. That comes with the drivers in M8.
- The routes app showed a gap there when this was written. Since 2 January 2027 it draws the estimated parts dashed.
