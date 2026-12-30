#include "team_tracker/jump_check.hpp"

namespace team_tracker {

bool JumpCheck::Accept(const Position& position, std::uint32_t now) {
    if (has_last_) {
        const auto seconds = static_cast<float>(now - last_time_);
        if (DistanceMetres(last_, position) > kMargin + kFastest * seconds) {
            ++refused_;
            return false;
        }
    }
    has_last_ = true;
    last_ = position;
    last_time_ = now;
    return true;
}

}  // namespace team_tracker
