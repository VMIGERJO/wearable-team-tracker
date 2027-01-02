#pragma once

// What a driver needs from a board: the wires to its chip. Each board fills these in for its own
// processor, and the tests and the emulator put a simulated chip at the other end.

#include <cstddef>
#include <cstdint>

#include "team_tracker/devices.hpp"

namespace team_tracker {

// Two wires that many chips share. Each chip has an address.
class I2cBus : public Device {
public:
    // Both return false when no chip answers.
    virtual bool Write(std::uint8_t address, const std::uint8_t* data, std::size_t size) = 0;
    // Writes the number of a register, and reads from there on.
    virtual bool Read(std::uint8_t address, std::uint8_t from, std::uint8_t* data,
                      std::size_t size) = 0;
};

// One chip on an SPI bus, which has a wire of its own to select it.
class SpiChip : public Device {
public:
    // Selects the chip, sends `size` bytes and receives as many. `in` may be null.
    virtual bool Exchange(const std::uint8_t* out, std::uint8_t* in, std::size_t size) = 0;
};

class OutputPin : public Device {
public:
    virtual void Set(bool high) = 0;
};

class InputPin : public Device {
public:
    virtual bool IsHigh() = 0;
};

// Two wires for bytes in both directions, without a clock.
class SerialPort : public Device {
public:
    virtual std::size_t Read(std::uint8_t* data, std::size_t max) = 0;
    virtual void Write(const std::uint8_t* data, std::size_t size) = 0;
};

class Delay : public Device {
public:
    virtual void WaitMs(std::uint32_t milliseconds) = 0;
};

// How a sensor chip is soldered on the board. For each direction of the device (right, forward, up)
// the axis of the chip, from 0 for x to 2 for z, and whether that axis points the other way.
struct Mounting {
    struct Axis {
        std::uint8_t from;
        bool is_reversed;
    };
    Axis right{0, false};
    Axis forward{1, false};
    Axis up{2, false};
};

// Three numbers of a chip, turned to the directions of the device.
template <typename Vector, typename Number>
Vector Turned(const Mounting& mounting, const Number (&chip)[3]) {
    const auto get = [&chip](const Mounting::Axis& axis) {
        return static_cast<std::int16_t>(axis.is_reversed ? -chip[axis.from] : chip[axis.from]);
    };
    return {get(mounting.right), get(mounting.forward), get(mounting.up)};
}

}  // namespace team_tracker
