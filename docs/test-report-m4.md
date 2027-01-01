# M4 test report

Date: 1 January 2027. Scope: sharing positions, encryption, airtime and SOS (TT-01 to TT-04), on Linux. Of 882 tests, 770 pass and 112 are skipped on a board without the part that they need. They are 294 tests, built once for each of three boards, with checks for memory errors and undefined behaviour switched on. The radio, the walkers, GPS and the flash are simulated.

## List of teammates (TT-01)

| Test | Result |
| --- | --- |
| Eight devices walk for some minutes | Each knows the name, distance, direction and age of the seven others |
| Nine devices, so eight teammates | All are heard |
| A teammate goes out of reach, or loses GPS | The last position stays, and its age goes up |
| A restart | The names are still there. The positions come back once the others are heard |

## Encryption (TT-02)

| Test | Result |
| --- | --- |
| Change any bit of a message | Refused |
| Repeat a recorded message, also after a restart of the receiver | Refused |
| Cut the power at any write while numbers are stored | No number of an own message is used twice, and nothing that was heard counts as new |
| Cut the power during the setup of a team | Afterwards there is the old team, the new one or none |
| A device with the key and the number of someone else | Refused by the one that has that number too |
| The encryption in the browser | Gives the result that the GCM specification lists |

## Time slots and airtime (TT-03)

| Test | Result |
| --- | --- |
| Moving devices | Never silent for more than 60 seconds |
| A device that is still | Never silent for more than 5 minutes |
| The busiest hour of each device, also with many restarts | Below 36 seconds, 1% |
| Nobody has GPS any more, for four hours | No collisions |
| One device has GPS and the others do not | No collisions |

## SOS (TT-04)

| Test | Result |
| --- | --- |
| Hold the button for 3 seconds | The call arrives and is confirmed, each within 11 seconds |
| Nobody is in reach for hours | The call is repeated at least every minute. It arrives within 70 seconds once someone is |
| 70% of the messages are lost | Confirmed within 3 minutes |
| A power cut during a call | The call goes on |
| Two devices call at the same time | Both are confirmed |
| An old confirmation is sent again | Does not stop a new call |

## With the computer

| Test | Result |
| --- | --- |
| The Python tool sets up simulated devices one after another | They are a team. The same device twice is refused |
| The tracker app with the device code, compiled to WebAssembly | Same names, distances and ages as on the device. Goes on after a pulled cable |
| The whole app in Chromium, with a stand-in for the serial port and a map file of Ghent | The team shows on the map in light and dark, on a wide and a narrow screen |
| The part of the site that gives the map | Gives parts of the map, and no other file from the bucket |

To check that the tests can fail, 38 faults were put in the device code one at a time. Six of them did not compile. Of the other 32, the tests caught 21 at first. Now they catch all but one, which changes nothing that can be seen from outside. The limit of 16 million messages in one session is not tested.

## Not proven yet

- Range and losses with real radios, and SOS outside. That is for gate 3. The 3 km in the simulation is an assumption.
- The pulse of a real GPS receiver, and whether both boards connect it to the processor.
- Airtime on a real radio. It is calculated from the formula of the chip maker.
- A screen. The list shows in the demo and on a laptop, and there is no code for the screen of the device yet.
- The app with a real USB port, and with Edge or Firefox.
- That people notice a call. The confirmation comes from the device of a teammate.
