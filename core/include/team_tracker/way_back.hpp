#pragma once

#include <cstdint>

#include "device_kit/hash_log.hpp"
#include "team_tracker/route.hpp"
#include "team_tracker/track.hpp"

namespace team_tracker {

// Turns the recorded track into a route back (TT-09). It takes the stored slots one by one, so the
// track of a whole day never has to be in memory. Where the track comes back to a place that it
// passed before, the loop in between is left out.
class WayBack : public device_kit::SlotSink {
public:
    static constexpr std::uint8_t kStartOfWalk = 0;

    // The way leads to the start of the walk or to a saved point with this number.
    WayBack(Route& way, std::uint8_t target);

    void OnSlot(const device_kit::SlotBytes& slot) override;
    void Add(const TrackPart& part);
    void Add(const Position& position);
    // Call after the last position. Returns false when the target was not found.
    bool Finish();

private:
    void Restart(bool collect);
    void Append(const Spot& spot);

    Route& way_;
    std::uint8_t target_;
    bool collecting_ = false;
    Position newest_;
};

}  // namespace team_tracker
