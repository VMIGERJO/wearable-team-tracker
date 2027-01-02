#pragma once

#include "team_tracker/drivers/bus.hpp"

namespace team_tracker {

// The AXP2101 power chip: it gives each part of the board its voltage, charges the battery, and has
// the power button. That button is read from its notes of "went down" and "came up", because the
// processor has no wire to it.
class Axp2101 : public Battery {
public:
    // One bit for each regulator, in the order of the chip.
    enum Rail : std::uint8_t {
        kAldo1 = 1U << 0U,
        kAldo2 = 1U << 1U,
        kAldo3 = 1U << 2U,
        kAldo4 = 1U << 3U,
        kBldo1 = 1U << 4U,
        kBldo2 = 1U << 5U,
    };

    Axp2101(I2cBus& bus, Delay& delay) : bus_(bus), delay_(delay) {}

    // Gives these regulators 3.3 V and turns the others off. What is on may have to start afresh, so
    // it turns all of them off first when `restart` is true. Returns false when the chip is not there.
    bool Begin(std::uint8_t rails, bool restart);

    bool ReadMillivolts(std::uint16_t& millivolts) override;
    // Call at least 20 times a second. A press that began and ended since the last call counts as
    // down for one call.
    bool IsButtonDown();

private:
    bool Write(std::uint8_t from, std::uint8_t value);
    bool Change(std::uint8_t from, std::uint8_t mask, std::uint8_t value);

    I2cBus& bus_;
    Delay& delay_;
    bool is_down_ = false;
};

}  // namespace team_tracker
