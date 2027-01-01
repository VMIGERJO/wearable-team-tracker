# Wearable team tracker

A small device on a vest that records a walk and guides the wearer along a route and back. Later it will also share positions with teammates in short encrypted radio messages, without a phone network.

Status: milestones 1 to 3 are done in simulation. The device records a simulated walk and keeps the track through power cuts. It follows a route from my routes app, warns when the walker leaves it, and leads back along the track. Routes and recorded walks go over a simulated USB cable. Nothing has run on a real board.

Live demo: https://teamtracker.jordivanmigerode.be. It runs this code in the browser, on simulated hardware.

- [Boards and interfaces](docs/boards.md)
- [Design of the track](docs/track.md)
- [Navigation](docs/navigation.md)
- [Exchange over USB](docs/usb.md)
- [The simulated walk](docs/simulated-walk.md)
- [M1 test report](docs/test-report-m1.md)
- [M2 test report](docs/test-report-m2.md)
- [M3 test report](docs/test-report-m3.md)

## Milestones

These need no hardware. Every result from a simulated part is labelled as simulated.

- [x] M1: Interfaces, a simulated walk, and a track that survives power cuts (TT-14, TT-15)
- [x] M2: Follow a route, warn when off it, and guide back along the track (TT-08, TT-09)
- [x] M3: Exchange routes and walks with the routes app over USB (TT-13)
- [ ] M4: Share positions between eight simulated devices, with SOS (TT-01 to TT-04)
- [ ] M5: Change radio settings together, and add repair data (TT-05 to TT-07)
- [ ] M6: Continue without GPS, from steps and compass (TT-10, TT-11)
- [ ] M7: Tell walking, running and lying still apart with a small AI model (TT-12)
- [ ] M8: Drivers, the firmware in an emulator, and a build for the second board (TT-15, TT-16)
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
| `boards` | One folder per board, with the list of its parts. The drivers come here in M8 |
| `simulation` | A walker on an invented path, with GPS, motion sensor, compass and clock, and two routes |
| `tests` | Tests for a laptop, built once for each board |
| `tools` | A Python program that sends a route and copies walks as GPX, for browsers that can't use a USB port |
| `demo` | The live demo. See [its README](demo/README.md) |

The log in flash, its simulated memory chip, and later the radio and encryption, come from [device-kit](https://github.com/VMIGERJO/device-kit).

## Run the tests

Needs CMake, Ninja, OpenSSL (on Linux) and a C++17 compiler. GoogleTest and device-kit are downloaded on the first build.

```bash
cmake -G Ninja -S . -B build && cmake --build build && ctest --test-dir build -j 8
```

All walks, places and device numbers in this repository are invented.

The Python tool has its own tests, which talk to the simulated device. They need `pyserial`:

```bash
python3 -m unittest discover tools
```

## Licence

[MIT](LICENSE)
