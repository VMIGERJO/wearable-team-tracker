#pragma once

// The light version, with an nRF52840 chip and a separate GPS module.
#include "team_tracker/parts.hpp"

namespace board {

inline constexpr char kName[] = "T-Echo Lite";

inline constexpr team_tracker::Parts kParts{
    true,  // gps
    false,  // motion_sensor
    false,  // compass
    true,  // screen
    true,  // sos_button
    true,  // usb
};

}  // namespace board
