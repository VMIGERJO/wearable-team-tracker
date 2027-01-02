#pragma once

#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include "team_tracker/track.hpp"

// Everything that is stored, in the order in which it was stored.
class Collector : public device_kit::SlotSink {
public:
    void OnSlot(const device_kit::SlotBytes& slot) override {
        if (team_tracker::KindOf(slot) == team_tracker::SlotKind::kMark) {
            marks.push_back(team_tracker::DecodeMark(slot));
        } else if (team_tracker::KindOf(slot) == team_tracker::SlotKind::kSaved) {
            saved.push_back(team_tracker::DecodeSaved(slot));
        } else if (team_tracker::KindOf(slot) == team_tracker::SlotKind::kHeard) {
            heard.push_back(team_tracker::DecodeHeard(slot));
        } else {
            parts.push_back(team_tracker::DecodePart(slot));
        }
    }

    struct TimedPoint {
        std::uint32_t time = 0;
        team_tracker::TrackPoint point;
    };
    std::vector<TimedPoint> Points() const {
        std::vector<TimedPoint> points;
        for (const auto& part : parts) {
            for (std::size_t i = 0; i < part.count; ++i) {
                points.push_back({part.time + static_cast<std::uint32_t>(i) *
                                                  team_tracker::kSecondsPerPoint,
                                  part.points[i]});
            }
        }
        return points;
    }

    std::vector<team_tracker::WalkMark> marks;
    std::vector<team_tracker::TrackPart> parts;
    std::vector<team_tracker::SavedPoint> saved;
    std::vector<team_tracker::HeardPair> heard;
};

// A route that the code of the routes app made. simulation/routes/README.md tells how.
inline std::string RouteFile(const std::string& name) {
    std::ifstream file(std::string(SOURCE_FOLDER) + "/simulation/routes/" + name);
    return {std::istreambuf_iterator<char>(file), {}};
}
