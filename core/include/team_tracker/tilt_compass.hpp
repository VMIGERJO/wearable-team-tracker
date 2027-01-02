#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

#include "device_kit/radio.hpp"
#include "team_tracker/calibration.hpp"
#include "team_tracker/devices.hpp"
#include "team_tracker/safe_store.hpp"

namespace team_tracker {

// Finds the middle of a sphere from points on it, without keeping the points.
class SphereFit {
public:
    void Clear() { *this = {}; }
    void Add(float x, float y, float z);
    std::uint32_t Count() const { return count_; }
    // Returns false when the points don't make a sphere. `error` is the usual distance from it.
    bool Get(std::array<float, 3>& middle, float& radius, float& error) const;
    // How far the points reach in the direction where they reach least.
    float LeastSpan() const;

private:
    std::uint32_t count_ = 0;
    std::array<float, 3> low_{};
    std::array<float, 3> high_{};
    // Sums of products of (x, y, z, 1, x² + y² + z²), the upper half. Doubles, because the sums get
    // large and their differences matter.
    std::array<double, 15> sums_{};
};

// Turns three numbers of a magnetic sensor into a heading. The motion sensor tells which way is up,
// so the device need not be level. Passes the samples of that sensor on, because reading takes them
// out of the chip.
//
// Metal and magnets in the device add a field that turns with it. Turning the device in all
// directions shows how large that is. Until that was done once, there is no heading: one that is
// wrong by a quarter turn would be worse. Iron that bends the field, instead of adding to it, is not
// corrected.
class TiltCompass : public Compass, public MotionSensor, public Calibration {
public:
    static constexpr std::uint64_t kLongest = 90'000'000;  // microseconds of turning

    // `store` has two sectors and keeps the correction.
    TiltCompass(MagneticSensor& magnetic, MotionSensor& motion, device_kit::FlashDevice& flash,
                device_kit::Clock& clock)
        : magnetic_(magnetic), motion_(motion), store_(flash), clock_(clock) {}

    // After every start.
    void Boot();
    // Call at least 20 times a second.
    void Poll();

    bool Read(std::uint16_t& heading) override;
    std::size_t Read(Acceleration* samples, std::size_t max) override;

    void Begin() override;
    CalibrationState State() const override { return state_; }
    std::uint8_t Progress() const override;

private:
    static constexpr std::uint64_t kFresh = 2'000'000;
    void Finish();

    MagneticSensor& magnetic_;
    MotionSensor& motion_;
    SafeStore store_;
    device_kit::Clock& clock_;
    CalibrationState state_ = CalibrationState::kNone;
    bool has_correction_ = false;
    std::array<float, 3> correction_{};  // microtesla
    std::uint64_t began_ = 0;
    SphereFit fit_;
    bool has_field_ = false;
    std::uint64_t field_at_ = 0;
    std::array<float, 3> field_{};  // as measured
    bool has_up_ = false;
    std::array<float, 3> up_{};  // in g
};

}  // namespace team_tracker
