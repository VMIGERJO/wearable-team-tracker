#pragma once

// A XIAO ESP32S3 with a LoRa radio and no other parts. It stays at a fixed place.
#include "team_tracker/parts.hpp"

namespace board {

inline constexpr char kName[] = "XIAO LoRa board";

inline constexpr team_tracker::Parts kParts{
    false,  // gps
    false,  // motion_sensor
    false,  // compass
    false,  // screen
    false,  // sos_button
    true,  // usb
};

}  // namespace board
