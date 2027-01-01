#include "team_tracker/radio_choice.hpp"

#include <algorithm>

namespace team_tracker {

void LossHistory::Heard(std::uint32_t missed) {
    constexpr std::uint32_t kAll = (1U << static_cast<unsigned>(kMessages)) - 1;
    for (std::uint32_t i = std::min<std::uint32_t>(missed, kMessages); i > 0; --i) {
        lost_ = lost_ << 1U | 1U;
    }
    lost_ = lost_ << 1U & kAll;
}

int LossHistory::Lost() const {
    int count = 0;
    for (std::uint32_t left = lost_; left != 0; left &= left - 1) {
        ++count;
    }
    return count;
}

void RadioChoice::Restart(std::uint64_t now) {
    *this = {};
    quiet_since_ = now;
}

bool RadioChoice::Heard(const Choice& theirs) {
    if (theirs.number == 0 || theirs.setting >= kSettings) {
        return false;
    }
    // The numbers go round, so a small one can be newer than a large one.
    const auto ahead = static_cast<std::int8_t>(theirs.number - agreed_.number);
    // Two devices that proposed at the same time: the one with more reach counts.
    const bool is_newer = agreed_.number == 0 || ahead > 0 ||
                          (ahead == 0 && theirs.setting > agreed_.setting);
    if (is_newer) {
        agreed_ = theirs;
    }
    return is_newer;
}

bool RadioChoice::Review(int most_lost, bool hears_someone, std::uint64_t now) {
    if (most_lost >= kSome) {
        quiet_since_ = now;
    }
    if (!knows_team_ || !hears_someone || agreed_.setting != current_) {
        return false;
    }
    if (most_lost >= kTooMany && current_ < kFarSetting) {
        Propose(static_cast<std::uint8_t>(current_ + 1));
        return true;
    }
    if (current_ > kUsualSetting && now - quiet_since_ >= quiet_needed_) {
        Propose(static_cast<std::uint8_t>(current_ - 1));
        return true;
    }
    return false;
}

void RadioChoice::Propose(std::uint8_t setting) {
    agreed_.setting = setting;
    ++agreed_.number;
    if (agreed_.number == 0) {
        agreed_.number = 1;  // 0 means never
    }
}

bool RadioChoice::Start(std::uint64_t now) {
    knows_team_ = true;
    if (current_ == agreed_.setting) {
        return false;
    }
    if (agreed_.setting < current_) {
        has_gone_back_ = true;
    } else if (has_gone_back_) {
        quiet_needed_ = std::min(2 * quiet_needed_, kMostQuiet);
        has_gone_back_ = false;
    }
    current_ = agreed_.setting;
    quiet_since_ = now;
    return true;
}

}  // namespace team_tracker
