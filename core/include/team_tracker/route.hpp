#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

#include "team_tracker/line.hpp"

namespace team_tracker {

// The codes of the routes app. Watches use them too, so they never change.
enum class Turn : std::uint8_t {
    kStart = 0,
    kStraight = 1,
    kSlightRight = 2,
    kRight = 3,
    kSharpRight = 4,
    kAround = 5,
    kSharpLeft = 6,
    kLeft = 7,
    kSlightLeft = 8,
    kFinish = 10,
};

struct Cue {
    std::uint16_t point = 0;  // of the line
    Turn turn = Turn::kFinish;
};

struct Route {
    // At most half of the points can be turns.
    static constexpr std::size_t kMostCues = Line::kMostPoints / 2;

    Line line;
    // Only where something has to be done. The last one is always the finish.
    std::array<Cue, kMostCues> cues{};
    std::size_t cue_count = 0;
    // How many metres the line may differ from the real path.
    float margin = 0.0F;
};

enum class RouteStatus {
    kOk,
    kNotReadable,   // cut off, or not JSON
    kOtherVersion,  // of the format
    kTooLong,       // more points or turns than fit
    kWrong,         // readable, but it can't be a route
};

// Reads a route as the routes app sends it to a watch: JSON, version 1. docs/navigation.md describes
// it. Uses no memory besides `route`, which is only usable after kOk.
RouteStatus ReadRoute(const char* text, std::size_t size, Route& route);

}  // namespace team_tracker
