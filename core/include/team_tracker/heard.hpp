#pragma once

#include <cstdint>

#include "team_tracker/position.hpp"
#include "team_tracker/team_radio.hpp"

namespace team_tracker {

// A message of a teammate, as it arrived (TT-18). With enough of these, a later program can learn
// how far the radios reach on which ground.
struct HeardMessage {
    static constexpr std::uint8_t kMostMissed = 126;
    static constexpr std::uint8_t kNotKnown = 127;

    std::uint8_t sender = 0;   // the number in the team, from 1
    std::uint8_t setting = 0;  // the index in kRadioSettings
    std::uint8_t power_dbm = 0;  // at which the sender sends with that setting
    bool has_signal = false;
    Signal signal;
    // Of this sender, since the message before. The first one after a restart can't tell.
    std::uint8_t missed = kNotKnown;
    // In the message itself. A piece of a route has none.
    bool has_position = false;
    bool is_estimated = false;
    Position position;
};

// Gets every message of the team that was opened.
class HeardSink {
public:
    HeardSink() = default;
    virtual ~HeardSink() = default;
    HeardSink(const HeardSink&) = delete;
    HeardSink& operator=(const HeardSink&) = delete;

    virtual void OnHeard(const HeardMessage& message) = 0;
};

}  // namespace team_tracker
