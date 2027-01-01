#include "team_tracker/sos_button.hpp"

namespace team_tracker {

bool SosButton::Update(bool is_down, std::uint64_t now) {
    if (!is_down) {
        is_held_ = is_held_ && now - last_down_ < kSlip;
        return false;
    }
    if (!is_held_) {
        is_held_ = true;
        is_done_ = false;
        since_ = now;
    }
    last_down_ = now;
    if (is_done_ || now - since_ < kHold) {
        return false;
    }
    is_done_ = true;
    return true;
}

}  // namespace team_tracker
