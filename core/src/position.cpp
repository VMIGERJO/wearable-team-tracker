#include "team_tracker/position.hpp"

#include <cmath>

namespace team_tracker {

float DistanceMetres(const Position& from, const Position& to) {
    constexpr float kMetresPerStep = 0.0111319F;  // 40,075 km / 360 / 1e7
    constexpr float kRadiansPerStep = 1.745329e-9F;
    // The difference is taken in whole numbers, because a float has no room for a whole latitude.
    const auto north = static_cast<float>(std::int64_t{to.latitude} - from.latitude);
    const auto east = static_cast<float>(std::int64_t{to.longitude} - from.longitude);
    const float shrink = std::cos(static_cast<float>(from.latitude) * kRadiansPerStep);
    return kMetresPerStep * std::hypot(north, east * shrink);
}

}  // namespace team_tracker
