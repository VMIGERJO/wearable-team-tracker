#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

#include "team_tracker/position.hpp"

namespace team_tracker {

// A route or track as straight pieces between points, in metres from its first point. A place on it
// is a number: the metres to walk from the start.
class Line {
public:
    // The routes app never sends a watch more points, whatever the length of the route.
    static constexpr std::size_t kMostPoints = 800;

    // Removes all points. `origin` becomes the place from which everything is measured.
    void Start(const Position& origin);
    const Position& Origin() const { return origin_; }
    Spot ToSpot(const Position& position) const { return OffsetMetres(origin_, position); }
    // Returns false when there is no room.
    bool Add(const Spot& spot);

    std::size_t Count() const { return count_; }
    const Spot& Point(std::size_t i) const { return points_[i]; }
    // The place of a point.
    float At(std::size_t i) const { return at_[i]; }
    float Length() const { return count_ == 0 ? 0.0F : at_[count_ - 1]; }
    Spot SpotAt(float place) const;

    struct Near {
        float distance = 0.0F;  // to the closest part, in metres
        float place = 0.0F;
        bool against = false;  // the line runs against the direction of walking there
    };
    // Searches between two places. When the line passes twice, `course` decides: a part that runs
    // against the direction of walking counts as 20 metres further. Without it the first one wins.
    // Needs at least one point.
    Near Nearest(const Spot& spot, float from, float to, const float* course = nullptr) const;

    // Removes everything after this place.
    void CutAt(float place);
    void TurnAround();
    // Makes room by leaving out the points that matter least.
    void Thin();
    // How many metres the line can be from the points that were left out. Never too low.
    float Moved() const;

private:
    std::size_t PieceAt(float place) const;
    void Measure();
    std::uint8_t MovedWithout(std::size_t before, std::size_t i) const;

    Position origin_;
    std::size_t count_ = 0;
    std::array<Spot, kMostPoints> points_{};
    std::array<float, kMostPoints> at_{};
    // For the piece that ends in each point, in quarters of a metre.
    std::array<std::uint8_t, kMostPoints> moved_{};
};

}  // namespace team_tracker
