#pragma once

// The boards of the cold chain project. They only have the radio, for a teammate at a fixed place.
#include "team_tracker/parts.hpp"

namespace board {

inline constexpr char kName[] = "Cold chain board";

inline constexpr team_tracker::Parts kParts{
    false,  // gps
    false,  // motion_sensor
    false,  // compass
    false,  // screen
    false,  // sos_button
    true,  // usb
};

}  // namespace board
