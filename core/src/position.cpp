#include "team_tracker/position.hpp"

#include <cmath>

namespace team_tracker {

namespace {

constexpr float kMetresPerStep = 0.0111319F;  // 40,075 km / 360 / 1e7

// How much shorter a step east is than one north.
float Shrink(const Position& position) {
    constexpr float kRadiansPerStep = 1.745329e-9F;
    return std::cos(static_cast<float>(position.latitude) * kRadiansPerStep);
}

}  // namespace

Spot OffsetMetres(const Position& from, const Position& to) {
    // The difference is taken in whole numbers, because a float has no room for a whole latitude.
    const auto north = static_cast<float>(std::int64_t{to.latitude} - from.latitude);
    const auto east = static_cast<float>(std::int64_t{to.longitude} - from.longitude);
    return {kMetresPerStep * east * Shrink(from), kMetresPerStep * north};
}

Position Moved(const Position& from, const Spot& offset) {
    return {from.latitude + static_cast<std::int32_t>(std::lround(offset.north / kMetresPerStep)),
            from.longitude + static_cast<std::int32_t>(
                                 std::lround(offset.east / (kMetresPerStep * Shrink(from))))};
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
