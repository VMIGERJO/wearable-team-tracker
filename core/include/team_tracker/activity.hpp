#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

#include "team_tracker/devices.hpp"

namespace team_tracker {

// What the wearer does, as far as the motion sensor can tell (TT-12). It says nothing about health.
enum class Activity : std::uint8_t {
    kUnknown,  // not enough measured yet
    kLying,
    kUpright,  // sitting, or on the feet without walking
    kWalking,
    kRunning,
};

// The last seconds of movement, in the form that the model takes.
//
// How the device hangs differs from one vest to the next. So it first learns which way is up: that is
// the average direction of gravity while the wearer takes steps. Every sample is then split into the
// part along that direction and the part across it, and the model sees only those two.
class MotionWindow {
public:
    static constexpr std::size_t kSamples = 128;  // 2.56 seconds
    static constexpr std::size_t kChannels = 2;
    // In g. First the acceleration along "up" minus 1 and then the one across it, for each sample.
    using Input = std::array<float, kSamples * kChannels>;

    // Samples of about a second, and whether the wearer took a step in them.
    void Add(const Acceleration* samples, std::size_t count, bool has_step);
    // Returns false while there are too few samples, or too few steps to know which way is up.
    bool Get(Input& input) const;

private:
    // This many seconds with steps are enough to know which way is up.
    static constexpr std::uint32_t kSecondsToLearn = 8;
    // After that the direction follows slowly, for when the device is hung in another way.
    static constexpr std::uint32_t kSlowest = 60;

    void LearnUp(const Acceleration* samples, std::size_t count);

    std::array<Acceleration, kSamples> samples_{};  // a ring, `next_` is the oldest
    std::size_t next_ = 0;
    std::size_t filled_ = 0;
    std::array<float, 3> up_{};  // in thousandths of g, not yet of length 1
    std::uint32_t learned_ = 0;  // seconds
};

// The trained network. Returns kUnknown if the result is not a number.
Activity Recognise(const MotionWindow::Input& input);

// Follows the activity of the wearer from the samples of the motion sensor.
class ActivityMonitor {
public:
    // Call every second with the samples of that second.
    void Add(const Acceleration* samples, std::size_t count, bool has_step);
    Activity Get() const { return activity_; }

private:
    MotionWindow window_;
    Activity activity_ = Activity::kUnknown;
};

}  // namespace team_tracker
