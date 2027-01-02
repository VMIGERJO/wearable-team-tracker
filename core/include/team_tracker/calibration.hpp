#pragma once

#include <cstdint>

namespace team_tracker {

enum class CalibrationState : std::uint8_t {
    kNone,     // never done. The heading can be far off
    kRunning,  // the wearer turns the device in all directions
    kDone,
    kFailed,   // too long, or the field was not steady. What was there before is kept
};

// A compass that learns what the metal of the device itself adds to the field of the earth.
class Calibration {
public:
    Calibration() = default;
    virtual ~Calibration() = default;
    Calibration(const Calibration&) = delete;
    Calibration& operator=(const Calibration&) = delete;

    virtual void Begin() = 0;
    virtual CalibrationState State() const = 0;
    // From 0 to 100, while it runs.
    virtual std::uint8_t Progress() const = 0;
};

}  // namespace team_tracker
