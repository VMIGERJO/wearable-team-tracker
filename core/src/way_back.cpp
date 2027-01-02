#include "team_tracker/way_back.hpp"

#include <algorithm>

namespace team_tracker {
namespace {

// All in metres.
constexpr float kSpacing = 10.0F;
constexpr float kSamePlace = 15.0F;  // two passes of the same path can differ this much in GPS
constexpr float kMostThinned = 10.0F;
constexpr float kShortestLoop = 40.0F;  // the last part of the track is always close by

}  // namespace

WayBack::WayBack(Route& way, std::uint8_t target) : way_(way), target_(target) { Restart(false); }

void WayBack::Restart(bool collect) {
    collecting_ = collect;
    way_.line.Start({});
    way_.cue_count = 0;
    way_.margin = 0.0F;
}

void WayBack::OnSlot(const device_kit::SlotBytes& slot) {
    switch (KindOf(slot)) {
        case SlotKind::kMark:
            Restart(DecodeMark(slot).is_start && target_ == kStartOfWalk);
            break;
        case SlotKind::kSaved: {
            const SavedPoint saved = DecodeSaved(slot);
            if (saved.number == target_) {
                Restart(true);
                Add(saved.position);
            }
            break;
        }
        case SlotKind::kPart:
            Add(DecodePart(slot));
            break;
        case SlotKind::kHeard:
        case SlotKind::kUnknown:
            break;
    }
}

void WayBack::Add(const TrackPart& part) {
    for (std::size_t i = 0; i < part.count; ++i) {
        if (part.points[i].has_position) {
            Add(part.points[i].position);
        }
    }
}

void WayBack::Add(const Position& position) {
    if (!collecting_) {
        return;
    }
    Line& line = way_.line;
    if (line.Count() == 0) {
        line.Start(position);
    }
    newest_ = position;
    const Spot spot = line.ToSpot(position);
    if (line.Count() == 0 || Distance(line.Point(line.Count() - 1), spot) >= kSpacing) {
        Append(spot);
    }
}

void WayBack::Append(const Spot& spot) {
    Line& line = way_.line;
    if (line.Length() > kShortestLoop) {
        const Line::Near before = line.Nearest(spot, 0.0F, line.Length() - kShortestLoop);
        if (before.distance <= kSamePlace + std::min(way_.margin, kMostThinned)) {
            line.CutAt(before.place);
        }
    }
    if (line.Count() == Line::kMostPoints) {
        line.Thin();
    }
    line.Add(spot);
    way_.margin = line.Moved();
}

bool WayBack::Finish() {
    Line& line = way_.line;
    if (line.Count() == 0) {
        return false;
    }
    Append(line.ToSpot(newest_));
    line.TurnAround();
    way_.cues[0] = {static_cast<std::uint16_t>(line.Count() - 1), Turn::kFinish};
    way_.cue_count = 1;
    return true;
}

}  // namespace team_tracker
