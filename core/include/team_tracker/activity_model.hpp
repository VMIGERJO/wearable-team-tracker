#pragma once

#include <array>
#include <cstddef>

#include "team_tracker/activity.hpp"

// The numbers that were trained. model/train.py writes activity_model.cpp, and the sizes here have to
// be the same as in that program.
namespace team_tracker::activity_model {

// A layer that slides over time. Each output looks at `kWidth` moments, and moves on by two.
template <std::size_t In, std::size_t Out, std::size_t Width>
struct Convolution {
    static constexpr std::size_t kIn = In;
    static constexpr std::size_t kOut = Out;
    static constexpr std::size_t kWidth = Width;
    static constexpr std::size_t kStep = 2;
    static constexpr std::size_t After(std::size_t moments) {
        return (moments - Width) / kStep + 1;
    }

    std::array<float, Out * Width * In> weights;  // by output, then moment, then input
    std::array<float, Out> bias;
};

// The last layer, which gives one score for each activity.
template <std::size_t In, std::size_t Out>
struct Scores {
    std::array<float, Out * In> weights;
    std::array<float, Out> bias;
};

using First = Convolution<MotionWindow::kChannels, 8, 7>;
using Second = Convolution<First::kOut, 16, 5>;
using Third = Convolution<Second::kOut, 16, 5>;
inline constexpr std::array<Activity, 4> kActivities{Activity::kLying, Activity::kUpright,
                                                     Activity::kWalking, Activity::kRunning};
using Last = Scores<Third::kOut, kActivities.size()>;

extern const First kFirst;
extern const Second kSecond;
extern const Third kThird;
extern const Last kLast;

// The result of the network, before the highest one wins. In the order of `kActivities`.
std::array<float, kActivities.size()> ScoresOf(const MotionWindow::Input& input);

}  // namespace team_tracker::activity_model
