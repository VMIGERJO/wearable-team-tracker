#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

#include "device_kit/hash_log.hpp"
#include "team_tracker/heard.hpp"
#include "team_tracker/position.hpp"

namespace team_tracker {

inline constexpr std::uint32_t kSecondsPerPoint = 2;
inline constexpr std::size_t kPointsPerSlot = 5;

// The start or end of a walk.
struct WalkMark {
    bool is_start = true;
    std::uint16_t walk = 0;
    std::uint32_t time = 0;
    bool clock_was_set = false;  // otherwise the time is in seconds since power-on
    std::uint64_t device_id = 0;
};

// A place that the wearer wants to find again.
struct SavedPoint {
    std::uint16_t walk = 0;
    std::uint8_t number = 0;  // 1 for the first of the walk
    std::uint32_t time = 0;
    bool clock_was_set = false;
    Position position;
};

struct TrackPoint {
    bool has_position = false;
    Position position;
    // From steps and compass, because GPS has no position that can be right (TT-10).
    bool is_estimated = false;
    float radius = 0.0F;  // metres around the estimate in which the wearer should be
};

// Up to ten seconds of a walk: one point every two seconds, without gaps.
// All positions in it come from GPS, or all of them are estimates.
struct TrackPart {
    std::uint16_t walk = 0;
    std::uint32_t time = 0;  // of the first point
    bool clock_was_set = false;
    std::size_t count = 0;
    std::array<TrackPoint, kPointsPerSlot> points{};
    std::uint8_t steps = 0;    // since the part before
    bool has_heading = false;
    std::uint16_t heading = 0;  // the average, in hundredths of a degree from magnetic north
    bool is_estimated = false;
    float radius = 0.0F;  // the largest, of an estimated part. That has no heading
};

// One or two messages of teammates (TT-18).
struct HeardPair {
    static constexpr std::size_t kMost = 2;
    static constexpr std::uint32_t kMostBetween = 255;  // seconds

    std::uint16_t walk = 0;
    std::uint32_t time = 0;  // of the first
    bool clock_was_set = false;
    std::size_t count = 0;
    std::uint32_t between = 0;  // seconds from the first to the second, at most kMostBetween
    std::array<HeardMessage, kMost> messages{};
};

// The device's own 32 bytes of a slot. docs/track.md has the layout.
device_kit::SlotBytes Encode(const WalkMark& mark);
device_kit::SlotBytes Encode(const SavedPoint& saved);
// Returns false when the points are too far apart for one slot.
bool Encode(const TrackPart& part, device_kit::SlotBytes& slot);

device_kit::SlotBytes Encode(const HeardPair& pair);

enum class SlotKind { kUnknown, kMark, kPart, kSaved, kHeard };
SlotKind KindOf(const device_kit::SlotBytes& slot);
bool IsKnownSlot(const device_kit::SlotBytes& slot);
WalkMark DecodeMark(const device_kit::SlotBytes& slot);
SavedPoint DecodeSaved(const device_kit::SlotBytes& slot);
TrackPart DecodePart(const device_kit::SlotBytes& slot);
HeardPair DecodeHeard(const device_kit::SlotBytes& slot);

}  // namespace team_tracker
