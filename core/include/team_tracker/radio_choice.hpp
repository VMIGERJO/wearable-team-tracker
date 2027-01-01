#pragma once

#include <cstdint>

#include "team_tracker/team_radio.hpp"

namespace team_tracker {

// The setting that the team agreed on, and how many times it agreed on one. 0 is never.
struct Choice {
    std::uint8_t number = 0;
    std::uint8_t setting = kUsualSetting;

    friend bool operator==(const Choice& a, const Choice& b) {
        return a.number == b.number && a.setting == b.setting;
    }
};

// Of the last ten messages that a teammate sent, which ones got lost.
class LossHistory {
public:
    static constexpr int kMessages = 10;

    // A message arrived, and this many just before it did not.
    void Heard(std::uint32_t missed);
    void Clear() { lost_ = 0; }
    int Lost() const;

private:
    std::uint32_t lost_ = 0;  // one bit for each message, the newest lowest
};

// How a team changes its radio setting without a leader (TT-05).
//
// Any device can propose a setting. Its messages then carry a choice with a higher number, and
// everyone who hears it repeats it. A choice never counts at once: it starts for everyone at the
// same moment, after the next two rounds in which all devices use the setting that reaches
// furthest. A device that missed it hears it in those rounds, now or four minutes later.
class RadioChoice {
public:
    static constexpr std::uint64_t kMinute = 60'000'000;
    // Lost messages out of the last ten from one teammate. The repair data makes good for fewer.
    static constexpr int kTooMany = 4;
    // From here on the others are told not to go back to less reach.
    static constexpr int kSome = 2;
    // Without losses for this long, less reach is tried. Twice as long after each time it failed.
    static constexpr std::uint64_t kQuiet = 30 * kMinute;
    static constexpr std::uint64_t kMostQuiet = 240 * kMinute;

    void Restart(std::uint64_t now);

    // Returns true when this is newer than what was known, and the next messages carry it.
    bool Heard(const Choice& theirs);
    // What this device finds of the last messages of the teammate that it hears worst, and whether
    // it heard anyone lately. Returns true when it proposes another setting. Call this only just
    // before a message goes out: a choice that nobody hears would start for this device alone.
    bool Review(int most_lost, bool hears_someone, std::uint64_t now);
    // Someone in the team misses messages.
    void SomeoneMisses(std::uint64_t now) { quiet_since_ = now; }
    // The rounds on the common setting are over. Returns true when another setting starts.
    bool Start(std::uint64_t now);

    std::uint8_t Current() const { return current_; }
    const Choice& Agreed() const { return agreed_; }

private:
    void Propose(std::uint8_t setting);

    Choice agreed_;
    std::uint8_t current_ = kUsualSetting;
    bool knows_team_ = false;  // once there were common rounds to hear a choice in
    bool has_gone_back_ = false;
    std::uint64_t quiet_since_ = 0;
    std::uint64_t quiet_needed_ = kQuiet;
};

}  // namespace team_tracker
