# M1 test report

Date: 30 December 2026. Scope: the interfaces, the simulated walk, and the track on simulated flash, on Linux. All 192 tests pass or are skipped for a board without GPS, with checks for memory errors and undefined behaviour switched on. All results here are simulated.

## Track (TT-14)

| Test | Result |
| --- | --- |
| A walk of 12 hours | Every point read back. 276,544 bytes |
| 100 random power cuts in one track, repeated with 20 different random sequences | At most 10 seconds lost per cut. Nothing that was stored was lost or changed |
| 100 random cuts during a whole simulated walk, with GPS searching again after each | The same |
| A cut at each byte of a write, 5 variants each | The same |
| A write that did not stick, or a failed check after it | Stored once, not twice |
| A full log | New points refused, old ones kept |
| Every combination of points with and without a position | Comes back as it was, within 6 cm |

## Logic without a chip (TT-15)

| Test | Result |
| --- | --- |
| Every `#include` in `core` | Only the project, device-kit and the C++ standard library |
| The same tests with the parts list of each of the three boards | Pass on a laptop. The cold chain board skips the walk, because it has no GPS |

## Sensors

| Test | Result |
| --- | --- |
| Steps in half an hour at four speeds, from slow walking to jogging | Within 2% |
| Half an hour of standing still | No steps |
| GPS jump of 230 m for 10 seconds | All 10 positions refused, the next good one accepted |

To check that the tests can fail, 14 faults were put in the code one at a time, such as forgetting the last walk after a restart. The tests caught 13. The other, losing motion samples while the processor is busy, now has a test too.

## Not proven yet

- Anything on a real board: real GPS, real flash, real power cuts. That is for gates 1, 2 and 6.
- TT-15 is only half done. The builds for the two real boards come in M8.
- The sizes of the simulated errors. See [the simulated walk](simulated-walk.md).
- Counting the steps of a real person.
- Reading the clock. The device takes the date from GPS and has not met a wrong one.
- Battery use, and how long a restart takes with a full log.
- That the memory of each board has room for 277 kB of track next to the program.
