#pragma once

#include <cstddef>
#include <cstdint>

#include "team_tracker/course.hpp"
#include "team_tracker/route.hpp"
#include "team_tracker/route_follower.hpp"
#include "team_tracker/track_recorder.hpp"
#include "team_tracker/way_back.hpp"

namespace team_tracker {

enum class GuideMode : std::uint8_t {
    kNone,
    kRoute,         // follow the loaded route
    kTrackBack,     // back along the recorded track
    kStraightBack,  // back in a straight line, which ignores water, fences and private land
};

// What the screen has to show.
struct Guidance {
    Turn next = Turn::kFinish;
    float to_next = 0.0F;   // metres
    float to_end = 0.0F;    // metres
    float direction = 0.0F;  // to walk in, degrees from true north
    float off = 0.0F;       // metres from the route
    bool is_off = false;
    bool is_finished = false;
};

// Leads the wearer along a route (TT-08) or back (TT-09). Takes about 23 kB, so it should not be on
// the stack of a chip. Boards without `follow_route` leave it out.
class Guide {
public:
    Guide() = default;
    // The followers point into this object.
    Guide(const Guide&) = delete;
    Guide& operator=(const Guide&) = delete;

    // Reads a route from the routes app and starts to follow it. After an error there is no route.
    RouteStatus Load(TextSource& text);
    RouteStatus Load(const char* text, std::size_t size);
    bool HasRoute() const { return has_route_; }
    // Goes on with the route after going back, or starts it again after the finish. Returns false
    // when there is none.
    bool FollowRoute();
    // To the start of the walk (WayBack::kStartOfWalk) or a saved point. The track comes from the
    // flash, so this also works after a power cut. Returns false, and changes nothing else than
    // forgetting the last way back, when there is no such point or no track.
    bool GoBack(TrackRecorder& recorder, std::uint8_t target, bool straight);
    void Stop() { mode_ = GuideMode::kNone; }

    // Call every second, with uptime in seconds.
    void Update(const TrackPoint& here, std::uint32_t now);

    GuideMode Mode() const { return mode_; }
    // Returns false when there is nothing to follow or no position at this moment.
    bool Get(Guidance& guidance) const;
    // Degrees to turn right (or left, when negative) from where the wearer faces. `heading` is that
    // of the compass in hundredths of a degree from true north, or null on a board without one.
    // Then the arrow works only while walking.
    bool Arrow(const std::uint16_t* heading, float& degrees) const;

    // The route or way that is followed, to draw on a map.
    const Route& Followed() const { return mode_ == GuideMode::kRoute ? route_ : way_; }

private:
    void Follow();

    Route route_;
    Route way_;
    RouteFollower on_route_;
    RouteFollower on_way_;
    bool has_route_ = false;
    GuideMode mode_ = GuideMode::kNone;
    Course course_;
    TrackPoint here_;
    std::uint32_t now_ = 0;
    bool straight_finished_ = false;
};

}  // namespace team_tracker
