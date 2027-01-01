#include "team_tracker/slot_clock.hpp"

namespace team_tracker {

void SlotClock::FromGps(std::uint64_t at, std::uint32_t unix_seconds) {
    Set(at, unix_seconds * kSecond % kAllRounds);
    gps_at_ = at;
    had_gps_ = true;
    has_time_ = true;
}

void SlotClock::FromTeammate(std::uint64_t at, std::uint8_t sender, std::uint32_t airtime,
                             std::uint8_t round, TimeLevel level, std::uint8_t own,
                             std::uint64_t now) {
    const TimeLevel mine = Level(now);
    // When nobody has GPS, all clocks are equally good, and everyone follows the lowest number.
    // That does not hold for a clock that a teammate with GPS set a short while ago.
    const bool has_better = heard_gps_ && now - heard_gps_at_ <= kFresh;
    const bool is_equal = level == mine && mine != TimeLevel::kGps && !has_better;
    if (level > mine || (is_equal && sender < own)) {
        if (level == TimeLevel::kGps) {
            heard_gps_ = true;
            heard_gps_at_ = now;
        }
        Set(at, round * kCycle + StartOf(sender, airtime));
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
