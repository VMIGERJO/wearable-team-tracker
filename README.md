# Wearable team tracker

A small device on a vest that records a walk and guides the wearer along a route and back. It shares positions with up to eight teammates in short encrypted radio messages, without a phone network, and can call them for help.

Status: milestones 1 to 8 are done in simulation. The device records a simulated walk and keeps the track through power cuts. It follows a route from my routes app, warns when the walker leaves it, and leads back along the track. Routes and recorded walks go over a simulated USB cable. Eight simulated devices take turns on the radio, stay within the limit on airtime, and confirm a call for help. When messages get lost, they change to another radio setting together and fill in lost positions from later messages. A route can go to the others by radio. Without GPS the device estimates its position from steps and compass, and says how far off it can be. A small neural network tells lying still, walking and running apart. It was tested on recordings of two people that it was not trained on. There are programs for two boards, the T-Beam Supreme and the T-Echo Lite, with drivers for their chips. Both are built at every change and tested against simulated chips, and the first also runs in an emulator of its processor. Nothing has run on a real board.

- Live demo: https://teamtracker.jordivanmigerode.be/demo/. It runs this code in the browser, on simulated hardware.
- Tracker app: https://teamtracker.jordivanmigerode.be. It is for a real tracker on a USB cable, and shows the team on a map. It has only been tried with simulated trackers.

- [Boards and interfaces](docs/boards.md)
- [The programs for the boards: drivers, emulator, building](docs/firmware.md)
- [The screen and the buttons](docs/screen.md)
- [Design of the track](docs/track.md)
- [Navigation](docs/navigation.md)
- [Exchange over USB](docs/usb.md)
- [The team: turns, airtime, encryption and SOS](docs/team.md)
- [Lost messages: radio settings, repair data and a route by radio](docs/losses.md)
- [Without GPS: steps, compass and the circle](docs/without-gps.md)
- [Activity: the model, its training and its limits](docs/activity.md)
- [The simulated walk](docs/simulated-walk.md)
- [M1 test report](docs/test-report-m1.md)
- [M2 test report](docs/test-report-m2.md)
- [M3 test report](docs/test-report-m3.md)
- [M4 test report](docs/test-report-m4.md)
- [M5 test report](docs/test-report-m5.md)
- [M6 test report](docs/test-report-m6.md)
- [M7 test report](docs/test-report-m7.md)
- [M8 test report](docs/test-report-m8.md)

## Milestones

These need no hardware. Every result from a simulated part is labelled as simulated.

- [x] M1: Interfaces, a simulated walk, and a track that survives power cuts (TT-14, TT-15)
- [x] M2: Follow a route, warn when off it, and guide back along the track (TT-08, TT-09)
- [x] M3: Exchange routes and walks with the routes app over USB (TT-13)
- [x] M4: Share positions between eight simulated devices, with SOS (TT-01 to TT-04)
- [x] M5: Change radio settings together, and add repair data (TT-05 to TT-07)
- [x] M6: Continue without GPS, from steps and compass (TT-10, TT-11)
- [x] M7: Tell walking, running and lying still apart with a small AI model (TT-12)
- [x] M8: Drivers, the firmware in an emulator, and a build for the second board (TT-15, TT-16, TT-18)
- [ ] M9: Test plan for the hardware gates

## Hardware gates

These come last. Until its gate is passed, a result that depends on real parts or people is not proven.

- [ ] Gate 1: First board on the desk and outside
- [ ] Gate 2: Follow a real route and walk back
- [ ] Gate 3: Radio range, losses and SOS
- [ ] Gate 4: Walk without GPS, and check the activity model
- [ ] Gate 5: The same logic on the second board
- [ ] Gate 6: Wear it for 12 hours

## Layout

| Folder | Contents |
| --- | --- |
| `core` | Device logic in C++17, without calls to a chip |
| `drivers` | The code for each chip: radio, GPS, sensors, screens and power |
| `boards` | One folder per board, with the list of its parts and the program that runs on it |
| `cmake` | The outside libraries, and which files of them are used |
| `simulation` | A walker on an invented path, with GPS, motion sensor, compass and clock, two routes, a radio net with teammates, simulated chips, a bench that tests a complete program, a program that compares radio settings, and one that lets walkers lose GPS |
| `tests` | Tests for a laptop, built once for each board |
| `model` | Python programs that prepare the recordings and train the activity model |
| `tools` | A Python program that sends a route and copies walks as GPX, and sets up a team, for browsers that can't use a USB port |
| `demo` | The site: the live demo and the tracker app. See [its README](demo/README.md) |

The log in flash, its simulated memory chip, the radio messages and the encryption come from [device-kit](https://github.com/VMIGERJO/device-kit).

## Run the tests

Needs CMake, Ninja, OpenSSL (on Linux) and a C++17 compiler. GoogleTest and device-kit are downloaded on the first build.

```bash
cmake -G Ninja -S . -B build && cmake --build build && ctest --test-dir build -j 8
```

All walks, places and device numbers in this repository are invented. The recordings in `tests/recordings` are of two volunteers in the public dataset PAMAP2, and have [their own licence](tests/recordings/README.md).

The Python tool has its own tests, which talk to the simulated device. They need `pyserial`:

```bash
python3 -m unittest discover tools
```

To build the programs for the boards, or to run one in the emulator, see [the programs for the boards](docs/firmware.md).

## Licence

[MIT](LICENSE)
