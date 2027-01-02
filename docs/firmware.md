# The programs for the boards

Each board has a program that puts the drivers and the logic together.

| | T-Beam Supreme | T-Echo Lite |
| --- | --- | --- |
| Processor | ESP32-S3 | nRF52840 |
| Made with | [ESP-IDF](https://docs.espressif.com/projects/esp-idf/en/v6.0.3/esp32s3/) 6.0.3 | [Zephyr](https://docs.zephyrproject.org/latest/) 4.5.1 |
| Folder | `boards/t_beam_supreme/firmware` | `boards/t_echo_lite/firmware` |
| Parts put together in | `supreme.cpp` | `echo_lite.cpp` |
| The wires: pins and buses | `firmware/main/wires.cpp` | `firmware/src/wires.cpp` and the board files next to it |

Neither has run on a real board.

## From chip to logic

`drivers` has one class for each chip. A driver knows the registers of its chip, and reaches it through a small interface for the wires: "write these bytes to address 0x34", or "is this pin high". That interface is the only part that differs between ESP-IDF, Zephyr and a laptop, so the same driver runs on all three.

| Chip | Driver | Interface of the logic |
| --- | --- | --- |
| SX1262, LoRa radio, both boards | `LoraRadio`, on top of [RadioLib](https://github.com/jgromes/RadioLib) 8.0.0 | `TeamRadio` |
| L76K, GPS, both boards | `L76k` | `PositionSource`, `SecondPulse`, `Clock` |
| QMI8658, motion | `Qmi8658` | `MotionSensor` |
| QMC6310 or QMC6309, magnetic field | `Qmc63xx` | `MagneticSensor` |
| SH1106, OLED | `Sh1106` | `Screen` |
| SSD1681, e-paper | `Ssd1681` | `Screen` |
| AXP2101, power | `Axp2101` | `Battery`, and the select button |

The motion sensor measures up to 16 g, 125 times a second, and keeps the values in its own memory until the program takes them. The driver makes 50 a second of them, as the [activity model](activity.md) expects.

The program runs its steps 20 times a second. When it hangs for 20 seconds, the watchdog restarts the chip. The watchdog is a counter in the chip that the program has to reset.

## Simulated chips

`simulation/chips` has a stand-in for each chip that keeps its registers and refuses what the real one would refuse, as the datasheets describe it. An e-paper chip that gets a command while it is drawing fails the test, for example. The stand-ins were written from the same documents as the drivers, so a mistake in reading a document can be in both.

`tests/device` runs the complete program of a board on these chips. It plays a wearer with teammates, a cable and broken parts, and cuts the power.

## The emulator

Espressif's version of [QEMU](https://docs.espressif.com/projects/esp-idf/en/v6.0.3/esp32s3/api-guides/tools/qemu.html) runs the machine code of an ESP32-S3 on a laptop, with its flash, timers and watchdog, but without the pins to other chips. `boards/t_beam_supreme/emulator` is therefore the program of the board with the simulated chips around it. They ask the test on the laptop over a serial line what happens in the world. `simulation/chips/bench_board.hpp` describes that line.

```bash
. ~/esp-idf/export.sh                                   # ESP-IDF 6.0.3, with its tool qemu-xtensa
idf.py -C boards/t_beam_supreme/emulator build
cd boards/t_beam_supreme/emulator/build
python -m esptool --chip esp32s3 merge-bin --pad-to-size 8MB -o flash.bin @flash_args
cd -
export TEAM_TRACKER_QEMU=$(which qemu-system-xtensa)
export TEAM_TRACKER_FLASH=$PWD/boards/t_beam_supreme/emulator/build/flash.bin
build/device_tests_emulator
```

Without these two variables the tests are skipped.

## Build for the T-Beam Supreme

```bash
. ~/esp-idf/export.sh
idf.py -C boards/t_beam_supreme/firmware build
idf.py -C boards/t_beam_supreme/firmware -p PORT flash
```

The flash of 8 MB has 3 MB for the program and 4 MB for the walks. `partitions.csv` has the exact places. Writing a new program leaves the walks alone.

USB carries the messages of [the exchange](usb.md). What the program reports comes out of the serial pins.

## Build for the T-Echo Lite

Zephyr needs only four of its modules for this chip:

```bash
mkdir ~/zephyr && cd ~/zephyr
python3 -m venv venv && . venv/bin/activate && pip install west
git clone --depth 1 --branch v4.5.1 https://github.com/zephyrproject-rtos/zephyr
west init -l zephyr
west update --narrow --fetch-opt=--depth=1 cmsis_6 hal_nordic mbedtls tf-psa-crypto
pip install -r zephyr/scripts/requirements-base.txt
west sdk install --gnu-toolchains arm-zephyr-eabi
```

Then, in this repository:

```bash
export ZEPHYR_BASE=~/zephyr/zephyr
cd boards/t_echo_lite/firmware
cmake -G Ninja -S . -B build && cmake --build build
```

Zephyr does not know this board, so `firmware/boards` describes it. The result is `build/zephyr/zephyr.uf2`. Press the reset button twice, and the board shows up as a USB drive. Copy the file to it. The maker's bootloader stays in place, and the program begins behind it at 0x26000.

## A new board

Add a folder in `boards` with `board.hpp`, a file that puts its chips together and the program with its wires. A chip that no other board has also needs a driver. The logic stays as it is, and the tests in `tests` run for the new board by themselves (TT-15).

## Before the first real run

- Compare the pins in `wires` with the version that is printed on the board.
- Connect the antenna first. Sending without one can damage the radio.
- Check the sensors with the board flat, on its side and turned. The directions in which they are mounted were not in the documents.
- The battery of the T-Beam Supreme is charged with 0.5 A up to 4.2 V. Check that the cell allows it.
