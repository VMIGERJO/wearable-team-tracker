# M3 test report

Date: 1 January 2027. Scope: routes and walks over USB (TT-13), on Linux. All 675 tests pass or are skipped for a board without GPS, with checks for memory errors and undefined behaviour switched on. They are 225 tests, built once for each of three boards. The cable, the flash and the walker are simulated.

## On the device

| Test | Result |
| --- | --- |
| Pull the cable at every seventh byte of a route | The route arrives. The old one stays until then |
| Pull it three times in the longest route, of 800 points and 400 turns | Goes on with the next byte that is missing |
| Pull it while walks are copied | Every slot arrives once, and is the same as in flash |
| Cut the power while a route is stored | After the restart there is the old route or the new one |
| Cut the power halfway a walk along a route | The route is still there, and the device finds its place on it |
| Cut the power at any moment of an erase | A walk is there as a whole or gone. No number is used twice |
| Erase during a walk, or when something was recorded since the copy | Refused |
| A full log | Can be copied and erased |
| Damaged frames, a text that is no route, a route that is too long | Refused. The stored route stays |

## With the computer

| Test | Result |
| --- | --- |
| The Python tool with the simulated device, over a pseudo-terminal. The cable is pulled after every few thousand bytes | Walks and routes arrive |
| The page of the routes app with the device code, compiled to WebAssembly | 17 tests pass. A walk that is copied twice is stored once, and walks of two trackers are not mixed |
| The whole routes app in Chromium with the simulated device. The cable is pulled every 6,000 bytes | A route of 22 km and a walk of 50 minutes arrive. The walk shows on the map, and the tracker is erased |
| The distance of a walk of 3.9 km | 4.0 km. Wandering of GPS of less than 5 m is left out |

To check that the tests can fail, 45 faults were put in the code one at a time, 28 on the device and 17 in the routes app. The tests caught 35. The other 10 now have a test that catches them.

## Not proven yet

- A real USB port. Chromium ran with a stand-in for its serial port, and Edge and Firefox were not tried.
- That a real board stays on when a page opens its port. Some boards restart then.
- How long a copy and an erase take. Erasing 1 MB can take tens of seconds on a real chip.
- Whether the flash of both boards has room for the route and the walk numbers next to the track and the program. That follows in M8.
- What happens when the laptop sleeps with the cable in. The device should start a new walk after 60 seconds, and refuse to erase it.
