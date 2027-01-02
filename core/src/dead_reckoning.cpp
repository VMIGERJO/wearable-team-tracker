#include "team_tracker/dead_reckoning.hpp"

#include <algorithm>
#include <cmath>

namespace team_tracker {
namespace {

constexpr float kRadiansPerDegree = 0.01745329F;
// Metres. Over a shorter stretch, the error of GPS hides what there is to learn.
constexpr float kLesson = 60.0F;
// The normal error of GPS in one direction, in square metres: 3.5 metres.
constexpr float kGpsVariance = 12.0F;
// The same for the position to start from, which may have been under trees.
constexpr float kStartVariance = 40.0F;
// What no lesson can teach, because it changes on the way: square metres for each metre.
constexpr float kVariancePerMetre = 0.7F;
// How much the four numbers may change during one lesson. Without this it would stop learning.
constexpr float kLengthChanges = 1e-5F;
constexpr float kAngleChanges = 1e-5F;
// More standard deviations than this is no error but a ride.
constexpr float kStrange = 4.0F;
// 2.45 standard deviations hold 95% of a normal distribution in two directions, at one moment. The
// wearer has to be inside the whole way, and that takes a little more.
constexpr float kCircle = 2.7F;

float Times(const std::array<float, 4>& a, const std::array<float, 4>& b) {
    float sum = 0.0F;
    for (std::size_t i = 0; i < a.size(); ++i) {
        sum += a[i] * b[i];
    }
    return sum;
}

}  // namespace

// The direction is off by a small angle, so the step moves a little to the right of where the
// compass says. That is a straight line in the angle, and so in the numbers to learn.
void DeadReckoning::Add(Stretch& stretch, float weight, float metres, float direction) {
    const float east = std::sin(direction);
    const float north = std::cos(direction);
    const Row forward_and_right_east{east, north, north * east, north * north};
    const Row forward_and_right_north{north, -east, -east * east, -east * north};
    for (std::size_t i = 0; i < kLearned; ++i) {
        stretch.east[i] += weight * forward_and_right_east[i];
        stretch.north[i] += weight * forward_and_right_north[i];
    }
    stretch.metres += metres;
}

void DeadReckoning::Walk(std::uint32_t steps, float cadence, const float* direction) {
    if (direction != nullptr) {
        has_direction_ = true;
        direction_ = *direction * kRadiansPerDegree;
    }
    if (steps == 0) {
        return;
    }
    // Someone who takes more steps in a second also takes longer ones.
    const float weight = static_cast<float>(steps) * cadence;
    const float metres = weight * learned_[0];
    if (direction == nullptr) {
        is_learning_ = false;
        blind_ += metres;
    } else {
        Add(since_, weight, metres, direction_);
        Add(lesson_, weight, metres, direction_);
    }
    Grow();
}

void DeadReckoning::Gps(const Position* position) {
    if (position == nullptr) {
        is_learning_ = false;
        return;
    }
    has_start_ = true;
    start_ = *position;
    since_ = {};
    blind_ = 0.0F;
    radius_ = 0.0F;
    Grow();
    if (is_learning_ && lesson_.metres >= kLesson) {
        Learn(OffsetMetres(learn_from_, *position));
        is_learning_ = false;
    }
    if (!is_learning_) {
        is_learning_ = true;
        learn_from_ = *position;
        lesson_ = {};
    }
}

float DeadReckoning::Between(const Row& a, const Row& b) const {
    float sum = 0.0F;
    for (std::size_t i = 0; i < kLearned; ++i) {
        sum += a[i] * Times(doubt_[i], b);
    }
    return sum;
}

// Least squares, one measurement at a time.
void DeadReckoning::Learn(const Spot& moved) {
    // GPS is off at both ends.
    const float variance = 2.0F * kGpsVariance + kVariancePerMetre * lesson_.metres;
    const float east = moved.east - Times(lesson_.east, learned_);
    const float north = moved.north - Times(lesson_.north, learned_);
    const float expected = Between(lesson_.east, lesson_.east) +
                           Between(lesson_.north, lesson_.north) + 2.0F * variance;
    if (east * east + north * north > kStrange * kStrange * expected) {
        return;
    }
    Correct(lesson_.east, east, variance);
    Correct(lesson_.north, moved.north - Times(lesson_.north, learned_), variance);
    doubt_[0][0] += kLengthChanges;
    for (std::size_t i = 1; i < kLearned; ++i) {
        doubt_[i][i] += kAngleChanges;
    }
}

void DeadReckoning::Correct(const Row& row, float difference, float variance) {
    Row gain{};
    for (std::size_t i = 0; i < kLearned; ++i) {
        gain[i] = Times(doubt_[i], row);
    }
    const float all = Times(gain, row) + variance;
    for (std::size_t i = 0; i < kLearned; ++i) {
        learned_[i] += gain[i] / all * difference;
        for (std::size_t j = 0; j < kLearned; ++j) {
            doubt_[i][j] -= gain[i] * gain[j] / all;
        }
    }
}

// The longest half of the ellipse, so the circle is a little too large in the other direction.
void DeadReckoning::Grow() {
    const float own = kStartVariance + kVariancePerMetre * since_.metres;
    const float east = Between(since_.east, since_.east) + own;
    const float north = Between(since_.north, since_.north) + own;
    const float both = Between(since_.east, since_.north);
    const float middle = (east + north) / 2.0F;
    const float longest = middle + std::hypot((east - north) / 2.0F, both);
    // Someone who turns around may come closer to the start, where the errors cancel out. The
    // circle stays as it is then.
    radius_ = std::max(radius_, kCircle * std::sqrt(longest) + blind_);
}

bool DeadReckoning::Get(Position& position, float& radius) const {
    if (!has_start_) {
        return false;
    }
    position = Moved(start_, {Times(since_.east, learned_), Times(since_.north, learned_)});
    radius = radius_;
    return true;
}

}  // namespace team_tracker
