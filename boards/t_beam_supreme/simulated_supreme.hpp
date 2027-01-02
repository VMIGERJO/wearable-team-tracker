#pragma once

#include "bench_board.hpp"
#include "supreme.hpp"

// The simulated chips of a T-Beam Supreme, with their wires, and the program for it.
class SimulatedSupreme : public BenchBoard {
public:
    SimulatedSupreme(Ask ask, device_kit::Clock& clock, team_tracker::Delay& delay,
                     device_kit::FlashDevice& flash);

    Supreme& Program() { return program_; }

protected:
    // move <x> <y> <z>    one of 50 samples a second, in thousandths of g
    // field <x> <y> <z>   in hundredths of a microtesla
    // battery <millivolts>
    bool Apply(const std::vector<std::string>& words) override;
    void Break(const std::string& part) override;
    bool HasNewPicture() override;
    std::vector<bool> Picture() override { return screen_.Dots(); }
    bool IsLit() override { return screen_.IsOn(); }

private:
    SimulatedI2cBus power_bus_;
    SimulatedI2cBus sensor_bus_;
    SimulatedAxp2101 power_;
    SimulatedQmc63xx magnetic_;
    SimulatedSh1106 screen_;
    SimulatedQmi8658 motion_;
    Pin sos_;
    team_tracker::Magnetic field_;
    std::size_t shown_bytes_ = 0;
    Supreme program_;
};
