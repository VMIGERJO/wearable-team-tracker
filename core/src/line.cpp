#include "team_tracker/line.hpp"

#include <algorithm>
#include <cmath>

namespace team_tracker {
namespace {

constexpr float kFar = 1e9F;
constexpr float kAgainst = 20.0F;  // metres that a part against the direction of walking counts extra
constexpr float kMovedStep = 0.25F;
constexpr float kSameDistance = 0.1F;
constexpr float kRadiansPerDegree = 0.01745329F;

Spot Between(const Spot& a, const Spot& b, float share) {
    return {a.east + share * (b.east - a.east), a.north + share * (b.north - a.north)};
}

// The part of the way from a to b that is closest to the spot, from `low` to `high`.
float ClosestShare(const Spot& spot, const Spot& a, const Spot& b, float low, float high) {
    const float east = b.east - a.east;
    const float north = b.north - a.north;
    const float size = east * east + north * north;
    if (size <= 0.0F) {
        return low;
    }
    const float share = ((spot.east - a.east) * east + (spot.north - a.north) * north) / size;
    return std::clamp(share, low, high);
}

}  // namespace

void Line::Start(const Position& origin) {
    origin_ = origin;
    count_ = 0;
}

bool Line::Add(const Spot& spot) {
    if (count_ == kMostPoints) {
        return false;
    }
    at_[count_] = count_ == 0 ? 0.0F : at_[count_ - 1] + Distance(points_[count_ - 1], spot);
    points_[count_] = spot;
    moved_[count_] = 0;
    ++count_;
    return true;
}

// The number of the point before this place. The last point starts no piece.
std::size_t Line::PieceAt(float place) const {
    if (count_ < 2) {
        return 0;
    }
    const auto end = at_.begin() + static_cast<std::ptrdiff_t>(count_) - 1;
    const auto after = std::upper_bound(at_.begin() + 1, end, place);
    return static_cast<std::size_t>(after - at_.begin()) - 1;
}

Spot Line::SpotAt(float place) const {
    if (count_ < 2) {
        return points_[0];
    }
    const std::size_t i = PieceAt(place);
    const float length = at_[i + 1] - at_[i];
    const float share = length > 0.0F ? (place - at_[i]) / length : 0.0F;
    return Between(points_[i], points_[i + 1], std::clamp(share, 0.0F, 1.0F));
}

Line::Near Line::Nearest(const Spot& spot, float from, float to, const float* course) const {
    from = std::clamp(from, 0.0F, Length());
    to = std::clamp(to, from, Length());
    if (count_ < 2) {
        return {Distance(spot, points_[0]), 0.0F, false};
    }
    const float course_east = course == nullptr ? 0.0F : std::sin(*course * kRadiansPerDegree);
    const float course_north = course == nullptr ? 0.0F : std::cos(*course * kRadiansPerDegree);
    Near near{kFar, from, false};
    float best = kFar;
    float skip = from;
    for (std::size_t i = PieceAt(from); i + 1 < count_ && at_[i] <= to; ++i) {
        if (at_[i + 1] < skip) {
            continue;
        }
        const Spot& a = points_[i];
        const Spot& b = points_[i + 1];
        const float length = at_[i + 1] - at_[i];
        const float low = length > 0.0F ? std::max(0.0F, (from - at_[i]) / length) : 0.0F;
        const float high = length > 0.0F ? std::min(1.0F, (to - at_[i]) / length) : 0.0F;
        const float share = ClosestShare(spot, a, b, low, high);
        const float distance = Distance(spot, Between(a, b, share));
        const float forward =
            course_east * (b.east - a.east) + course_north * (b.north - a.north);
        const bool against = forward < 0.0F;
        const float cost = distance + (against ? kAgainst : 0.0F);
        near.distance = std::min(near.distance, distance);
        if (cost < best - kSameDistance) {
            best = cost;
            near.place = at_[i] + share * length;
            near.against = against;
        }
        // Along the line it takes at least as many metres to come closer as in a straight line, so
        // the search can skip the part that is too short for that.
        skip = at_[i + 1] + Distance(spot, b) - best;
    }
    return near;
}

void Line::CutAt(float place) {
    if (count_ < 2) {
        return;
    }
    const Spot end = SpotAt(place);
    count_ = PieceAt(place) + 1;
    if (Distance(points_[count_ - 1], end) > 0.01F) {
        const std::uint8_t moved = moved_[count_];
        Add(end);
        moved_[count_ - 1] = moved;
    }
}

void Line::TurnAround() {
    const auto count = static_cast<std::ptrdiff_t>(count_);
    std::reverse(points_.begin(), points_.begin() + count);
    if (count_ > 1) {
        std::reverse(moved_.begin() + 1, moved_.begin() + count);
    }
    Measure();
}

// How far the line is from everything that was left out between two points, when point `i` goes too.
std::uint8_t Line::MovedWithout(std::size_t before, std::size_t i) const {
    const Spot& a = points_[before];
    const Spot& b = points_[i + 1];
    const Spot closest = Between(a, b, ClosestShare(points_[i], a, b, 0.0F, 1.0F));
    const auto already = static_cast<float>(std::max(moved_[i], moved_[i + 1]));
    const float moved = already + std::ceil(Distance(points_[i], closest) / kMovedStep);
    return static_cast<std::uint8_t>(std::min(moved, 255.0F));
}

void Line::Thin() {
    constexpr std::size_t kEnough = kMostPoints * 3 / 4;
    const auto keep = [this](std::size_t to, std::size_t from) {
        points_[to] = points_[from];
        moved_[to] = moved_[from];
    };
    // First what makes the least difference, and more only if that is not enough.
    for (std::uint32_t limit = 2; count_ > kEnough; limit += limit / 2) {
        std::size_t kept = 0;
        std::size_t i = 1;
        while (i + 1 < count_) {
            const std::uint8_t moved = MovedWithout(kept, i);
            if (moved <= limit) {
                moved_[i + 1] = moved;
                ++i;  // the next one stays, which spreads what is left out over the line
            }
            if (i + 1 < count_) {
                keep(++kept, i);
                ++i;
            }
        }
        keep(++kept, count_ - 1);
        count_ = kept + 1;
    }
    Measure();
}

float Line::Moved() const {
    const auto end = moved_.begin() + static_cast<std::ptrdiff_t>(count_);
    return count_ < 2 ? 0.0F : kMovedStep * static_cast<float>(*std::max_element(moved_.begin() + 1, end));
}

void Line::Measure() {
    for (std::size_t i = 1; i < count_; ++i) {
        at_[i] = at_[i - 1] + Distance(points_[i - 1], points_[i]);
    }
}

}  // namespace team_tracker
