# M8 test report

Date: 2 January 2027. Scope: drivers, and the complete programs of the T-Beam Supreme and the T-Echo Lite (TT-15), going on without a part (TT-16), and keeping the signal strength of messages (TT-18). Of 1,534 tests on Linux, 1,306 pass and 228 are skipped on a board without the part that they need. Checks for memory errors and undefined behaviour were switched on.

Nothing in this report ran on a real board. The chips are simulated, and so is the processor in the emulator.

## The same tests in four places

| Where | What ran | Result |
| --- | --- | --- |
| Laptop | The logic, with the parts list of each of the three boards | Pass |
| Laptop | The drivers, with simulated chips | 67 tests pass |
| Laptop | The complete program of the T-Beam Supreme and that of the T-Echo Lite, with their drivers and simulated chips | 11 of 12 pass, and 7 of 12. The others need a part that is not there |
| ESP32-S3 in the QEMU emulator | The complete program of the T-Beam Supreme, as machine code | 12 of 12 pass |

The 12 tests play a wearer. They start the board with all parts, with parts that are broken and without a screen, form a team, send a route over USB and copy the walk back, call for help, take GPS away, cut the power five times and let the program hang. In the emulator the watchdog then started it again.

TT-15 asks that the tests pass in the builds for both boards. For the T-Echo Lite that is only half done: its program is built for the real chip, but the tests ran on a laptop. I found no emulator that has this chip with its radio and e-paper.

`NoChipCalls` reads the source of `core` and `drivers` and fails when they name a chip maker's library. Adding the T-Echo Lite changed nothing in `core`.

## Size and speed

| | T-Beam Supreme | T-Echo Lite |
| --- | --- | --- |
| Program | 410 kB of 3 MB | 180 kB of 792 KB |
| Of which the activity model | 8.6 kB | not used |
| Fixed memory | 105 kB of 342 kB | 103 kB of 256 KB |
| Free memory while running | at least 325 kB, in the emulator | not measured |
| Stack used | about 7 kB of 16 kB, in the emulator | not measured, 12 kB set apart |

So the model, the route and the rest fit together in the T-Beam Supreme.

The program takes a step 20 times a second. The longest one in the emulator took 48 milliseconds, mostly waiting for the radio chip. The emulator does not count time as the real chip does, so this has to be measured again at gate 1.

A walk of 12 hours with eight teammates takes 608 kB of the 4 MB for walks. At the start the device reads all of that. The start took about 3 seconds, and with a completely full memory 10 seconds, of which a part is a second try for a missing screen. The watchdog waits for 20.

## Messages with their signal (TT-18)

Each walk holds the strength, the signal-to-noise ratio, the sender and its position, the radio setting, the power and the number of missed messages. A test copies the walk over USB from the complete program and finds them there, as the simulated radio chip gave them.

## What the simulated chips found

These mistakes were in the first version of the drivers:

- The command that asks the GPS receiver for only two kinds of sentences had a wrong checksum. The receiver would have ignored it.
- Without an answer from the radio chip, RadioLib searches for about ten seconds, and the buttons did nothing during that time. The driver now first asks the chip for its name.
- The e-paper got commands while it was still drawing.
- With the usual 100 clock ticks a second of the operating system, sending a message held up the program for 138 milliseconds and receiving one for 228. It now has 1,000 ticks.

## Faults put in on purpose

38 faults were put in one at a time, in the drivers, the screen pages and the code that puts the boards together. The tests missed 10 in the first round. Nine got a new or better test: a pulse of GPS that is too old, a button that seems held after a loose wire, a screen that lost its picture, e-paper that stays busy for ever, a stuck chip that needs its power switched, a screen at its other address, a compass that is the only part missing, a press that is a little too short for SOS, and a contact that bounces. The tenth changes nothing that a wearer or a teammate can notice: it goes on drawing for e-paper that is not there.

## The demo

Its 67 tests pass. The details of the tracker now show its screen, drawn by the device code, with the select button. The page was opened in Chromium on a wide and a narrow screen.

## Not proven yet

- Anything on a real board. That is for gate 1, and for the T-Echo Lite gate 5.
- The pins, and the directions in which the motion and magnetic sensors are mounted.
- The registers of the QMC6309, the magnetic sensor on newer boards. Its datasheet could not be opened, so they come from other open-source drivers.
- The number of the flash chip on the T-Echo Lite, which was derived from a smaller version, and whether the board has the slow crystal that the program expects.
- The program of the T-Echo Lite as a whole on its processor: its wires, USB, watchdog and start behind the bootloader.
- Battery life of 12 hours (TT-17). The light sleep of the ESP32-S3 is not used yet, and the other chips stay on.
- How long writing and erasing take on a real flash chip, and a start with a full memory.
- Real signal strengths, and radio range (gate 3).
- Whether the screens can be read outside, and the buttons used with gloves.
- A radio chip that restarts by itself while it listens. The driver does not notice until the next message goes out.
