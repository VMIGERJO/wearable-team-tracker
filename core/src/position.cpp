#include "team_tracker/position.hpp"

#include <cmath>

namespace team_tracker {

Spot OffsetMetres(const Position& from, const Position& to) {
    constexpr float kMetresPerStep = 0.0111319F;  // 40,075 km / 360 / 1e7
    constexpr float kRadiansPerStep = 1.745329e-9F;
    // The difference is taken in whole numbers, because a float has no room for a whole latitude.
    const auto north = static_cast<float>(std::int64_t{to.latitude} - from.latitude);
    const auto east = static_cast<float>(std::int64_t{to.longitude} - from.longitude);
    const float shrink = std::cos(static_cast<float>(from.latitude) * kRadiansPerStep);
    return {kMetresPerStep * east * shrink, kMetresPerStep * north};
}

float Distance(const Spot& a, const Spot& b) { return std::hypot(b.east - a.east, b.north - a.north); }

float Direction(const Spot& from, const Spot& to) {
    constexpr float kDegreesPerRadian = 57.29578F;
    const float degrees = std::atan2(to.east - from.east, to.north - from.north) * kDegreesPerRadian;
    return degrees < 0.0F ? degrees + 360.0F : degrees;
}

float TurnBetween(float from, float to) { return std::remainder(to - from, 360.0F); }

float DistanceMetres(const Position& from, const Position& to) {
    const Spot offset = OffsetMetres(from, to);
    return std::hypot(offset.east, offset.north);
}

}  // namespace team_tracker
