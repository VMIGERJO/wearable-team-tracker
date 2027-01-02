#pragma once

#include <cstddef>

#include "team_tracker/route.hpp"

namespace team_tracker {

// Where the wearer is on a route (TT-08). The method is that of the watch app of the routes app.
// Here a warning lasts longer, until the wearer is clearly back.
class RouteFollower {
public:
    static constexpr float kOffRoute = 35.0F;  // metres, plus the margin of the route
    static constexpr float kBackOn = 20.0F;    // the warning stays until this close, plus the margin
    static constexpr int kPositionsOff = 3;    // one bad position is not a wrong turn
    static constexpr float kArrived = 15.0F;   // metres before the end

    // Begins at the start of the route, which must stay where it is.
    void Start(const Route& route);
    // `course` is the direction of walking in degrees from north, or null when that is unknown.
    // `radius` is that of the circle around an estimated position. So much further from the route
    // is no wrong turn yet, because the wearer may still be on it (TT-10).
    void Update(const Spot& here, const float* course, float radius = 0.0F);

    bool IsOff() const { return off_in_a_row_ >= kPositionsOff; }
    bool IsFinished() const { return finished_; }
    // Metres to the closest part of the route.
    float Off() const { return off_; }
    // Metres along the route. Stays where the wearer left it while off the route.
    float Done() const { return done_; }
    float Left() const { return route_->line.Length() - done_; }

    const Cue& NextCue() const;
    float MetresToNextCue() const;
    // Where to walk to now: some way ahead on the route, or its closest part when off it.
    Spot Aim() const;

private:
    const Route* route_ = nullptr;
    float done_ = 0.0F;
    float off_ = 0.0F;
    float closest_ = 0.0F;
    float turned_at_ = 0.0F;  // where the wearer last had to turn around
    int off_in_a_row_ = 0;
    int against_in_a_row_ = 0;
    bool finished_ = false;
};

}  // namespace team_tracker
