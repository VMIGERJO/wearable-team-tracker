#include "team_tracker/guide.hpp"

namespace team_tracker {

RouteStatus Guide::Load(const char* text, std::size_t size) {
    TextInMemory source(text, size);
    return Load(source);
}

RouteStatus Guide::Load(TextSource& text) {
    if (mode_ == GuideMode::kRoute) {
        mode_ = GuideMode::kNone;
    }
    const RouteStatus status = ReadRoute(text, route_);
    has_route_ = status == RouteStatus::kOk;
    if (has_route_) {
        on_route_.Start(route_);
        FollowRoute();
    }
    return status;
}

bool Guide::FollowRoute() {
    if (!has_route_) {
        return false;
    }
    if (on_route_.IsFinished()) {
        on_route_.Start(route_);
    }
    mode_ = GuideMode::kRoute;
    Follow();
    return true;
}

bool Guide::GoBack(TrackRecorder& recorder, std::uint8_t target, bool straight) {
    if (mode_ != GuideMode::kRoute) {
        mode_ = GuideMode::kNone;  // the way that it followed is about to change
    }
    WayBack way(way_, target);
    if (recorder.Log().ForEach(way) != device_kit::LogStatus::kOk) {
        return false;
    }
    way.Add(recorder.Waiting());
    if (here_.has_position) {
        way.Add(here_.position);
    }
    if (!way.Finish()) {
        return false;
    }
    on_way_.Start(way_);
    straight_finished_ = false;
    mode_ = straight ? GuideMode::kStraightBack : GuideMode::kTrackBack;
    Follow();
    return true;
}

void Guide::Update(const TrackPoint& here, std::uint32_t now) {
    here_ = here;
    now_ = now;
    if (here_.has_position) {
        course_.Add(here_.position, now);
        Follow();
    }
}

void Guide::Follow() {
    if (!here_.has_position || mode_ == GuideMode::kNone) {
        return;
    }
    const Line& line = Followed().line;
    const Spot spot = line.ToSpot(here_.position);
    if (mode_ == GuideMode::kStraightBack) {
        const float left = Distance(spot, line.Point(line.Count() - 1));
        straight_finished_ = straight_finished_ || left < RouteFollower::kArrived;
        return;
    }
    float course = 0.0F;
    const bool is_walking = course_.Get(now_, course);
    RouteFollower& follower = mode_ == GuideMode::kRoute ? on_route_ : on_way_;
    follower.Update(spot, is_walking ? &course : nullptr, here_.radius);
}

bool Guide::Get(Guidance& guidance) const {
    guidance = {};
    if (!here_.has_position || mode_ == GuideMode::kNone) {
        return false;
    }
    const Line& line = Followed().line;
    const Spot spot = line.ToSpot(here_.position);
    if (mode_ == GuideMode::kStraightBack) {
        const Spot& end = line.Point(line.Count() - 1);
        guidance.to_end = Distance(spot, end);
        guidance.to_next = guidance.to_end;
        guidance.direction = Direction(spot, end);
        guidance.is_finished = straight_finished_;
        return true;
    }
    const RouteFollower& follower = mode_ == GuideMode::kRoute ? on_route_ : on_way_;
    guidance.next = follower.NextCue().turn;
    guidance.to_next = follower.MetresToNextCue();
    guidance.to_end = follower.Left();
    guidance.direction = Direction(spot, follower.Aim());
    guidance.off = follower.Off();
    guidance.is_off = follower.IsOff();
    guidance.is_finished = follower.IsFinished();
    return true;
}

bool Guide::Arrow(const std::uint16_t* heading, float& degrees) const {
    Guidance guidance;
    float facing = 0.0F;
    if (!Get(guidance)) {
        return false;
    }
    if (heading != nullptr) {
        facing = static_cast<float>(*heading) / 100.0F;
    } else if (!course_.Get(now_, facing)) {
        return false;
    }
    degrees = TurnBetween(facing, guidance.direction);
    return true;
}

}  // namespace team_tracker
