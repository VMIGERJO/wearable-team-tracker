#pragma once

#include "team_tracker/drivers/bus.hpp"

namespace team_tracker {

// The magnetic sensors QMC6310 and QMC6309. The T-Beam Supreme was made with three versions of them,
// each at its own address, so the driver looks which one is there.
class Qmc63xx : public MagneticSensor {
public:
    Qmc63xx(I2cBus& bus, Delay& delay, const Mounting& mounting)
        : bus_(bus), delay_(delay), mounting_(mounting) {}

    // Returns false when none of them answers.
    bool Begin();
    // At most ten new ones a second.
    bool Read(Magnetic& field) override;

    std::uint8_t Address() const { return address_; }

private:
    bool BeginAt(std::uint8_t address);

    I2cBus& bus_;
    Delay& delay_;
    Mounting mounting_;
    std::uint8_t address_ = 0;
    // Steps of the chip in a gauss, which is 100 microtesla.
    std::int32_t steps_per_gauss_ = 1;
};

}  // namespace team_tracker
