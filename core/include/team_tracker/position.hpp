#pragma once

#include <cstdint>

namespace team_tracker {

// In 1e-7 of a degree, as GPS receivers report it. One step is about 1 cm.
struct Position {
    std::int32_t latitude = 0;
    std::int32_t longitude = 0;

    friend bool operator==(const Position& a, const Position& b) {
        return a.latitude == b.latitude && a.longitude == b.longitude;
    }
};

// Treats the earth as flat between the two, which is fine for a walk.
float DistanceMetres(const Position& from, const Position& to);

}  // namespace team_tracker
