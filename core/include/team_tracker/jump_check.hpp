#pragma once

#include <cstdint>

#include "team_tracker/position.hpp"

namespace team_tracker {

// Refuses GPS positions that nobody can have reached on foot since the last good one. The distance
// allowed grows with time, so after a while a position that stays the same is believed again. A
// slow drift passes unnoticed.
class JumpCheck {
public:
    static constexpr float kFastest = 8.0F;  // metres per second, a fast run
    static constexpr float kMargin = 25.0F;  // metres, for the normal error of GPS

    // `now` is in seconds since power-on.
    bool Accept(const Position& position, std::uint32_t now);
    std::uint32_t Refused() const { return refused_; }

private:
    bool has_last_ = false;
    Position last_;
    std::uint32_t last_time_ = 0;
    std::uint32_t refused_ = 0;
};

}  // namespace team_tracker
