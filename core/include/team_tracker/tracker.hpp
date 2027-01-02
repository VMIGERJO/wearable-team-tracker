#pragma once

#include <cstdint>

#include "team_tracker/activity.hpp"
#include "team_tracker/dead_reckoning.hpp"
#include "team_tracker/devices.hpp"
#include "team_tracker/heard.hpp"
#include "team_tracker/jump_check.hpp"
#include "team_tracker/step_counter.hpp"
#include "team_tracker/track_recorder.hpp"

namespace team_tracker {

// The parts of a board that the track needs. A part that the board doesn't have is null.
struct TrackerDevices {
    Clock& clock;
    device_kit::FlashDevice& flash;
    PositionSource* gps = nullptr;
    MotionSensor* motion = nullptr;
    Compass* compass = nullptr;
    // Two sectors, for the number of the last walk that was erased. Without them walks can't be
    // erased.
    device_kit::FlashDevice* numbers = nullptr;
};

// The device as it is worn: it reads the sensors and records the track.
class Tracker : public HeardSink {
public:
    Tracker(const TrackerDevices& devices, device_kit::Sha256 sha256, std::uint64_t device_id)
        : devices_(devices), recorder_(devices.flash, sha256, device_id) {}

    // Call once after the power comes on. Goes on with a walk that was cut off, or starts one.
    RecordStatus Boot(device_kit::SlotSink* sink = nullptr);
    // Call every second.
    RecordStatus Second();

    // Saves the place of this second, to go back to. Returns kNotStarted without a position from
    // GPS. An estimate could send the wearer to the wrong place later, when GPS works again.
    RecordStatus SavePoint();

    // Stores how well a message of a teammate arrived (TT-18). Between two walks it does nothing.
    void OnHeard(const HeardMessage& message) override;

    // For the exchange with the routes app (TT-13). Both return kOk when there is nothing to do.
    RecordStatus EndWalk();
    RecordStatus StartWalk();
    // Slots of the log in use. Together with the number of the last walk this tells whether
    // something was recorded since.
    std::size_t UsedSlots() const;
    // Removes all walks, if the log is still as the caller saw it. Returns kRefused otherwise, and
    // while a walk is being recorded.
    RecordStatus EraseWalks(std::size_t used_slots, std::uint16_t last_walk);

    // The position of this second. On a board with a motion sensor and a compass it goes on as an
    // estimate when GPS has none (TT-10). Before the first one, `has_position` is false.
    const TrackPoint& Here() const { return here_; }
    std::uint8_t Satellites() const { return satellites_; }
    bool HasHeading() const { return has_heading_; }
    std::uint16_t Heading() const { return heading_; }  // from magnetic north, as measured
    // The same from true north, which differs by what the World Magnetic Model says for this place
    // and date. Before the first GPS position that is not known, and then it is the same.
    std::uint16_t TrueHeading() const;
    std::uint32_t Steps() const { return steps_.Steps(); }
    // In metres, for someone who walks as fast as the wearer last did. Learned while GPS works.
    float StepLength() const { return reckoning_.StepLength(steps_.Cadence()); }
    // Recognised by the small AI model. Unknown without a motion sensor, and until the wearer has
    // walked a little (TT-12).
    team_tracker::Activity Activity() const { return activity_.Get(); }
    std::uint32_t RefusedPositions() const { return jumps_.Refused(); }
    TrackRecorder& Recorder() { return recorder_; }

private:
    PointTime Time();
    bool ReadErased(std::uint16_t& walk);
    bool StoreErased(std::uint16_t walk);
    RecordStatus FinishErase();
    void ReadSteps();
    void ReadPosition();
    void FindNorth();
    void ContinuePosition();

    TrackerDevices devices_;
    TrackRecorder recorder_;
    StepCounter steps_;
    ActivityMonitor activity_;
    JumpCheck jumps_;
    DeadReckoning reckoning_;
    std::uint32_t steps_reckoned_ = 0;
    bool knows_north_ = false;
    float magnetic_north_ = 0.0F;  // degrees east of true north
    TrackPoint here_;
    std::uint8_t satellites_ = 0;
    bool has_heading_ = false;
    std::uint16_t heading_ = 0;
    std::uint32_t steps_stored_ = 0;
};

}  // namespace team_tracker
