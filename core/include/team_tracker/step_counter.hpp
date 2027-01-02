#pragma once

#include <cstddef>
#include <cstdint>

#include "team_tracker/devices.hpp"

namespace team_tracker {

// Counts steps in the acceleration. With every step the body goes up and down once, and the
// strength of the three directions together shows that however the device is worn.
class StepCounter {
public:
    void Add(const Acceleration* samples, std::size_t count);
    std::uint32_t Steps() const { return steps_; }
    // Steps per second over the last few steps. Keeps its value while the wearer stands still.
    float Cadence() const;

private:
    void Add(const Acceleration& sample);

    float average_ = 1000.0F;  // gravity
    float smooth_ = 0.0F;      // the difference with the average
    bool armed_ = false;       // was low enough since the last step
    int since_step_ = 1000;    // samples
    float between_steps_ = 27.0F;  // samples, 1.85 steps per second until it is measured
    std::uint32_t steps_ = 0;
};

}  // namespace team_tracker
