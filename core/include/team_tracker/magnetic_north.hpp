#pragma once

#include <cstdint>

#include "team_tracker/position.hpp"

namespace team_tracker {

// How many degrees a compass points east of true north at this place and time (west is negative),
// by the World Magnetic Model 2025. That holds until the end of 2029, and a later date counts as
// the end of 2029. Takes a few thousand steps of calculation, so once per walk is enough.
float MagneticNorth(const Position& position, std::uint32_t unix_seconds);

}  // namespace team_tracker
