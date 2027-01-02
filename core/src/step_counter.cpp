#include "team_tracker/step_counter.hpp"

#include <cmath>

namespace team_tracker {
namespace {

constexpr float kAverageShare = 0.01F;  // follows gravity in about two seconds
constexpr float kSmoothShare = 0.3F;    // takes away most of what is faster than a step
// In thousandths of g. A step has to pass both, so shaking around the average is not counted.
constexpr float kHigh = 60.0F;
constexpr float kLow = -40.0F;
constexpr int kShortestStep = MotionSensor::kSamplesPerSecond * 3 / 10;  // 0.3 seconds
constexpr int kLongestStep = MotionSensor::kSamplesPerSecond * 3 / 2;    // longer is a pause
constexpr float kPaceShare = 0.15F;  // follows the pace in about seven steps

}  // namespace

void StepCounter::Add(const Acceleration* samples, std::size_t count) {
    for (std::size_t i = 0; i < count; ++i) {
        Add(samples[i]);
    }
}

void StepCounter::Add(const Acceleration& sample) {
    const auto x = static_cast<float>(sample.x);
    const auto y = static_cast<float>(sample.y);
    const auto z = static_cast<float>(sample.z);
    const float strength = std::sqrt(x * x + y * y + z * z);
    average_ += kAverageShare * (strength - average_);
    smooth_ += kSmoothShare * (strength - average_ - smooth_);
    if (since_step_ <= kLongestStep) {
        ++since_step_;
    }
    if (smooth_ < kLow) {
        armed_ = true;
    } else if (smooth_ > kHigh && armed_ && since_step_ >= kShortestStep) {
        armed_ = false;
        if (since_step_ <= kLongestStep) {
            between_steps_ += kPaceShare * (static_cast<float>(since_step_) - between_steps_);
        }
        since_step_ = 0;
        ++steps_;
    }
}

float StepCounter::Cadence() const {
    return static_cast<float>(MotionSensor::kSamplesPerSecond) / between_steps_;
}

}  // namespace team_tracker
