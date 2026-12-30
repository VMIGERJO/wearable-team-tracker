#pragma once

namespace team_tracker {

// What is on a board. Each folder in boards/ has one of these in its board.hpp.
struct Parts {
    bool gps;
    bool motion_sensor;
    bool compass;
    bool screen;
    bool sos_button;
    bool usb;
};

enum class Arrow { kNever, kWhileMoving, kAlways };

// What a device can do. This follows from its parts alone, so a new board needs no change here.
struct Functions {
    bool share_position;
    bool record_track;
    bool follow_route;
    Arrow direction_arrow;
    bool continue_without_gps;
    bool recognise_activity;
    bool exchange_over_usb;
};

constexpr Functions FunctionsOf(const Parts& parts) {
    // The radio-only boards also have a USB port, but no track or route to exchange.
    return {
        true,
        parts.gps,
        parts.gps && parts.screen,
        !parts.screen ? Arrow::kNever
        : parts.compass ? Arrow::kAlways
        : parts.gps     ? Arrow::kWhileMoving
                        : Arrow::kNever,
        parts.gps && parts.motion_sensor && parts.compass,
        parts.gps && parts.motion_sensor,
        parts.gps && parts.usb,
    };
}

}  // namespace team_tracker
