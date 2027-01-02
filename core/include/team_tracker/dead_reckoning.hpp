#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

#include "team_tracker/position.hpp"

namespace team_tracker {

// Continues the position from steps and compass when GPS is gone (TT-10, TT-11), which is called
// dead reckoning. While GPS works, it learns how far this wearer gets with a step, and how far the
// compass is off in each direction. It also keeps how sure it is of both, and the size of the
// circle follows from that.
class DeadReckoning {
public:
    // Call both every second, this one first. `direction` is that of the compass in degrees from
    // true north, or null without a measurement.
    void Walk(std::uint32_t steps, float cadence, const float* direction);
    // With a position from GPS that can be right, or null.
    void Gps(const Position* position);

    // The estimate, and the metres around it in which the wearer should be. Returns false when
    // there never was a position to start from.
    bool Get(Position& position, float& radius) const;

    // What it has learned, for a wearer with this cadence.
    float StepLength(float cadence) const { return learned_[0] * cadence; }

private:
    // Four numbers are learned, which fit in one linear equation with the measured displacement:
    // metres per step for each step per second, and the same times the angle that the compass is
    // off: always, towards the east, and towards the north.
    static constexpr std::size_t kLearned = 4;
    using Row = std::array<float, kLearned>;

    // A part of the walk, as the numbers by which the four above have to be multiplied.
    struct Stretch {
        Row east{};
        Row north{};
        float metres = 0.0F;
    };

    static void Add(Stretch& stretch, float weight, float metres, float direction);
    void Learn(const Spot& moved);
    void Correct(const Row& row, float difference, float variance);
    float Between(const Row& a, const Row& b) const;  // the covariance of two sums
    void Grow();

    Row learned_{0.39F, 0.0F, 0.0F, 0.0F};
    // How unsure it is, as a covariance matrix.
    std::array<Row, kLearned> doubt_{{{0.0025F, 0.0F, 0.0F, 0.0F},
                                      {0.0F, 0.0036F, 0.0F, 0.0F},
                                      {0.0F, 0.0F, 0.0012F, 0.0F},
                                      {0.0F, 0.0F, 0.0F, 0.0012F}}};

    // Since the last GPS position.
    bool has_start_ = false;
    Position start_;
    Stretch since_;
    float blind_ = 0.0F;  // metres without a direction
    float radius_ = 0.0F;

    // The stretch that it learns from.
    bool is_learning_ = false;
    Position learn_from_;
    Stretch lesson_;

    bool has_direction_ = false;
    float direction_ = 0.0F;
};

}  // namespace team_tracker
