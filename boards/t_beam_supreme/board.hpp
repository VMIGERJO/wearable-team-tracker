#pragma once

// The full version, with an ESP32-S3 chip.
#include "team_tracker/parts.hpp"

namespace board {

inline constexpr char kName[] = "T-Beam Supreme";

inline constexpr team_tracker::Parts kParts{
    true,  // gps
    true,  // motion_sensor
    true,  // compass
    true,  // screen
    true,  // sos_button
    true,  // usb
};

}  // namespace board
