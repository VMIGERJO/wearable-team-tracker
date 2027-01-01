#pragma once

#include <cstdint>

#include "team_tracker/team_memory.hpp"
#include "team_tracker/team_message.hpp"

namespace team_tracker {

// Everyone sends in turn (TT-03). Ten seconds are divided into slots of one second, in which each
// device has the one of its number. The tenth is free.
//
// The time comes from GPS. Without GPS the device counts on, and follows a teammate who does have
// it. A message takes 0.27 seconds and stands in the middle of its slot. Two clocks may therefore
// be 0.7 seconds apart before their messages can touch.
class SlotClock {
public:
    static constexpr std::uint64_t kSecond = 1'000'000;
    static constexpr std::uint64_t kCycle = 10 * kSecond;
    static_assert(kMostMembers * kSecond <= kCycle);
    // From GPS, and not older than this, counts as the best time there is.
    static constexpr std::uint64_t kFresh = 600 * kSecond;

    // All times are in microseconds since power-on.

    // At `at` a whole second of world time began, and this was it.
    void FromGps(std::uint64_t at, std::uint32_t unix_seconds);
    // A message of this teammate began at `at`.
    void FromTeammate(std::uint64_t at, std::uint8_t sender, std::uint32_t airtime,
                      TimeLevel level, std::uint8_t own, std::uint64_t now);

    TimeLevel Level(std::uint64_t now) const;
    // Where in the ten seconds this is.
    std::uint64_t Phase(std::uint64_t at) const { return (at + ahead_) % kCycle; }
    // When the message of this device begins, as a phase.
    static std::uint64_t StartOf(std::uint8_t number, std::uint32_t airtime) {
        return (number - 1U) * kSecond + (kSecond - airtime) / 2;
    }

private:
    void Set(std::uint64_t at, std::uint64_t phase) { ahead_ = kCycle + phase - at % kCycle; }

    std::uint64_t ahead_ = 0;
    std::uint64_t gps_at_ = 0;
    bool had_gps_ = false;
    bool has_time_ = false;
};

}  // namespace team_tracker
