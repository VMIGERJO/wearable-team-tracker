# Boards and interfaces

The logic in `core` never calls a chip (TT-15). It talks to interfaces. The [drivers](firmware.md) fill them in on a board, and the simulator does on a laptop.

| Interface | What it gives | Used since |
| --- | --- | --- |
| `PositionSource` | Position and number of satellites | M1 |
| `MotionSensor` | Acceleration in three directions, 50 times a second | M1 |
| `Compass` | Direction from magnetic north | M1 |
| `MagneticSensor` | The magnetic field in three directions, from which `TiltCompass` makes a direction | M8 |
| `Clock` | Seconds since power-on, and the date once GPS has set it | M1 |
| `device_kit::FlashDevice` | Reading, writing and erasing flash | M1 |
| `TeamRadio` | Sending and receiving one message, the radio setting, and the strength of what arrived | M4 |
| `device_kit::Clock` | Microseconds since power-on | M4 |
| `SecondPulse` | The moment at which a whole second of GPS time began | M4 |
| `Screen` | Dots, and a refresh for e-paper | M8 |
| `Buttons` | Whether a button is down | M4 |
| `UsbLink` | Bytes over the USB cable | M3 |
| `Battery` | Voltage | M8 |

## One folder per board

`boards/<name>/board.hpp` lists the parts of a board. `FunctionsOf` works out what the device can do with them:

| Function | T-Beam Supreme | T-Echo Lite | XIAO LoRa board |
| --- | --- | --- | --- |
| Share its position | Yes | Yes | Yes, from a fixed place |
| Record a track, follow a route | Yes | Yes | No |
| Direction arrow | Always | Only while moving | No |
| Continue without GPS | Yes | No | No |
| Recognise activity | Yes | No | No |
| Call for help | Yes | Yes | No, but it confirms the calls of others |
| Exchange over USB | Yes | Yes | No |

All of them work in simulation. The code for routes and the arrow is described in [navigation](navigation.md), that for the cable in [exchange over USB](usb.md), that for the radio in [the team](team.md), the pages in [the screen](screen.md), the estimate in [without GPS](without-gps.md), and the model in [activity](activity.md).

A part that is on the list but doesn't answer counts as missing, and the [screen](screen.md) tells which one it is (TT-16).

The build finds the folders by itself and makes one test program for each, with that board's list. A new board therefore needs only its own folder. The first two boards also have a complete program there, which runs on a laptop against simulated chips and is built for the real processor: see [the programs for the boards](firmware.md). The XIAO LoRa board has only its list. The parts lists come from the makers' descriptions and are checked at gates 1 and 5.
