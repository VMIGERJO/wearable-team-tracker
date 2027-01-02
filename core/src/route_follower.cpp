#include "team_tracker/route_follower.hpp"

#include <algorithm>

namespace team_tracker {
namespace {

// All in metres.
constexpr float kBehind = 50.0F;
constexpr float kAhead = 250.0F;
constexpr float kEndOfLoop = 100.0F;
constexpr float kPassed = 5.0F;  // a turn counts until the wearer is this far past it
constexpr float kTurnedAround = 8.0F;  // GPS is not exact enough to wait for the very point
constexpr float kLookAhead = 20.0F;
// Positions. The course is some seconds late, so after a turn this has to wait.
constexpr int kWrongWay = 20;

}  // namespace

void RouteFollower::Start(const Route& route) {
    *this = {};
    route_ = &route;
}

// The search stays close to where the wearer was. Then a route that crosses itself, or ends where it
// starts, does not jump ahead. The rest is searched as well when the wearer is away from the line,
// for someone who cut a corner, and after walking against its direction for a while. A route out and
// back passes every place twice, and then this was the wrong one of the two.
void RouteFollower::Update(const Spot& here, const float* course, float radius) {
    const Line& line = route_->line;
    const float margin = route_->margin + radius;
    const float limit = kOffRoute + margin;
    Line::Near near =
        line.Nearest(here, std::max(done_ - kBehind, turned_at_), done_ + kAhead, course);
    against_in_a_row_ = near.against ? against_in_a_row_ + 1 : 0;
    const bool wrong_way = against_in_a_row_ >= kWrongWay;
    if (near.distance > limit || wrong_way) {
        // In the first half the last part does not count, because a loop ends at its start.
        const bool first_half = done_ < line.Length() / 2.0F;
        const float end = first_half ? line.Length() - kEndOfLoop : line.Length();
        const Line::Near other = line.Nearest(here, 0.0F, end, course);
        const bool other_way = wrong_way && !other.against && other.distance <= limit;
        if (other.distance < near.distance || other_way) {
            near = other;
            turned_at_ = std::min(turned_at_, near.place);
            against_in_a_row_ = 0;
        }
    }
    off_ = near.distance;
    closest_ = near.place;
    if (off_ > (IsOff() ? kBackOn + margin : limit)) {
        off_in_a_row_ = std::min(off_in_a_row_ + 1, kPositionsOff);
        return;
    }
    off_in_a_row_ = 0;
    done_ = near.place;
    // After a turn around, the route goes back over the same path. Then only the way back counts, or
    // the wearer would seem to walk the first part in reverse.
    if (NextCue().turn == Turn::kAround && MetresToNextCue() < kTurnedAround) {
        turned_at_ = line.At(NextCue().point);
        done_ = turned_at_ + kPassed;
    }
    finished_ = finished_ || Left() < kArrived;
}

const Cue& RouteFollower::NextCue() const {
    std::size_t i = 0;
    while (i + 1 < route_->cue_count && route_->line.At(route_->cues[i].point) <= done_ - kPassed) {
        ++i;
    }
    return route_->cues[i];
}

float RouteFollower::MetresToNextCue() const {
    return std::max(0.0F, route_->line.At(NextCue().point) - done_);
}

// Not past the next turn, so that nobody cuts its corner.
Spot RouteFollower::Aim() const {
    if (IsOff()) {
        return route_->line.SpotAt(closest_);
    }
    const float turn = std::max(route_->line.At(NextCue().point), done_ + kPassed);
    return route_->line.SpotAt(std::min(done_ + kLookAhead, turn));
}

}  // namespace team_tracker
