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

// Metres east and north of some position.
struct Spot {
    float east = 0.0F;
    float north = 0.0F;
};

// Where `to` lies, seen from `from`.
Spot OffsetMetres(const Position& from, const Position& to);
// The other way around: the position that lies there, seen from `from`.
Position Moved(const Position& from, const Spot& offset);
float Distance(const Spot& a, const Spot& b);
// Degrees from true north, clockwise, from 0 up to 360.
float Direction(const Spot& from, const Spot& to);
// How far to turn from one direction to the other, from -180 to 180. Right is positive.
float TurnBetween(float from, float to);

// Treats the earth as flat between the two, which is fine for a walk.
float DistanceMetres(const Position& from, const Position& to);

}  // namespace team_tracker
