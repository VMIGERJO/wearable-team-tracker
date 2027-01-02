#include "team_tracker/activity.hpp"

#include <algorithm>
#include <cmath>

#include "team_tracker/activity_model.hpp"

namespace team_tracker {
namespace {

// Slides the layer over all moments. What comes out below zero becomes zero.
template <typename Layer, std::size_t Moments>
std::array<float, Layer::After(Moments) * Layer::kOut> Slide(
    const Layer& layer, const std::array<float, Moments * Layer::kIn>& input) {
    constexpr std::size_t kReach = Layer::kWidth * Layer::kIn;
    std::array<float, Layer::After(Moments) * Layer::kOut> output;
    for (std::size_t moment = 0; moment < Layer::After(Moments); ++moment) {
        const float* seen = input.data() + moment * Layer::kStep * Layer::kIn;
        for (std::size_t out = 0; out < Layer::kOut; ++out) {
            const float* weights = layer.weights.data() + out * kReach;
            float sum = layer.bias[out];
            for (std::size_t i = 0; i < kReach; ++i) {
                sum += weights[i] * seen[i];
            }
            output[moment * Layer::kOut + out] = std::max(sum, 0.0F);
        }
    }
    return output;
}

}  // namespace

void MotionWindow::Add(const Acceleration* samples, std::size_t count, bool has_step) {
    for (std::size_t i = 0; i < count; ++i) {
        samples_[next_] = samples[i];
        next_ = (next_ + 1) % kSamples;
    }
    filled_ = std::min(filled_ + count, kSamples);
    if (has_step && count > 0) {
        LearnUp(samples, count);
    }
}

void MotionWindow::LearnUp(const Acceleration* samples, std::size_t count) {
    std::array<float, 3> sum{};
    for (std::size_t i = 0; i < count; ++i) {
        sum[0] += static_cast<float>(samples[i].x);
        sum[1] += static_cast<float>(samples[i].y);
        sum[2] += static_cast<float>(samples[i].z);
    }
    learned_ = std::min(learned_ + 1, kSlowest);
    for (std::size_t axis = 0; axis < up_.size(); ++axis) {
        const float average = sum[axis] / static_cast<float>(count);
        up_[axis] += (average - up_[axis]) / static_cast<float>(learned_);
    }
}

bool MotionWindow::Get(Input& input) const {
    const float length = std::sqrt(up_[0] * up_[0] + up_[1] * up_[1] + up_[2] * up_[2]);
    if (filled_ < kSamples || learned_ < kSecondsToLearn || length < 1.0F) {
        return false;
    }
    for (std::size_t i = 0; i < kSamples; ++i) {
        const Acceleration& sample = samples_[(next_ + i) % kSamples];
        const float x = static_cast<float>(sample.x) / 1000.0F;
        const float y = static_cast<float>(sample.y) / 1000.0F;
        const float z = static_cast<float>(sample.z) / 1000.0F;
        const float along = (x * up_[0] + y * up_[1] + z * up_[2]) / length;
        const float rest = x * x + y * y + z * z - along * along;
        input[i * kChannels] = along - 1.0F;
        input[i * kChannels + 1] = std::sqrt(std::max(rest, 0.0F));
    }
    return true;
}

namespace activity_model {

std::array<float, kActivities.size()> ScoresOf(const MotionWindow::Input& input) {
    constexpr std::size_t kAfterFirst = First::After(MotionWindow::kSamples);
    constexpr std::size_t kAfterSecond = Second::After(kAfterFirst);
    constexpr std::size_t kAfterThird = Third::After(kAfterSecond);
    const auto found = Slide<Third, kAfterSecond>(
        kThird,
        Slide<Second, kAfterFirst>(kSecond, Slide<First, MotionWindow::kSamples>(kFirst, input)));

    // The average over all moments, so it does not matter when in the window a step began.
    std::array<float, Third::kOut> average{};
    for (std::size_t i = 0; i < found.size(); ++i) {
        average[i % Third::kOut] += found[i] / static_cast<float>(kAfterThird);
    }
    std::array<float, kActivities.size()> scores = kLast.bias;
    for (std::size_t i = 0; i < scores.size(); ++i) {
        for (std::size_t in = 0; in < average.size(); ++in) {
            scores[i] += kLast.weights[i * average.size() + in] * average[in];
        }
    }
    return scores;
}

}  // namespace activity_model

Activity Recognise(const MotionWindow::Input& input) {
    const auto scores = activity_model::ScoresOf(input);
    if (!std::all_of(scores.begin(), scores.end(), [](float score) { return std::isfinite(score); })) {
        return Activity::kUnknown;
    }
    const auto best = std::max_element(scores.begin(), scores.end()) - scores.begin();
    return activity_model::kActivities[static_cast<std::size_t>(best)];
}

void ActivityMonitor::Add(const Acceleration* samples, std::size_t count, bool has_step) {
    if (count == 0) {
        return;
    }
    window_.Add(samples, count, has_step);
    MotionWindow::Input input;
    activity_ = window_.Get(input) ? Recognise(input) : Activity::kUnknown;
}

}  // namespace team_tracker
