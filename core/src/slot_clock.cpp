#include "team_tracker/slot_clock.hpp"

namespace team_tracker {

void SlotClock::FromGps(std::uint64_t at, std::uint32_t unix_seconds) {
    Set(at, unix_seconds * kSecond % kCycle);
    gps_at_ = at;
    had_gps_ = true;
    has_time_ = true;
}

void SlotClock::FromTeammate(std::uint64_t at, std::uint8_t sender, std::uint32_t airtime,
                             TimeLevel level, std::uint8_t own, std::uint64_t now) {
    const TimeLevel mine = Level(now);
    // When nobody ever had GPS, everyone follows the lowest number.
    const bool none_has_time = level == TimeLevel::kNone && mine == TimeLevel::kNone;
    if (level > mine || (none_has_time && sender < own)) {
        Set(at, StartOf(sender, airtime));
        has_time_ = level != TimeLevel::kNone;
    }
}

TimeLevel SlotClock::Level(std::uint64_t now) const {
    if (had_gps_ && now - gps_at_ <= kFresh) {
        return TimeLevel::kGps;
    }
    return has_time_ ? TimeLevel::kKept : TimeLevel::kNone;
}

}  // namespace team_tracker
