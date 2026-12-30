#pragma once

#include <cstdint>

#include "team_tracker/devices.hpp"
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
};

// The device as it is worn: it reads the sensors and records the track.
class Tracker {
public:
    Tracker(const TrackerDevices& devices, device_kit::Sha256 sha256, std::uint64_t device_id)
        : devices_(devices), recorder_(devices.flash, sha256, device_id) {}

    // Call once after the power comes on. Goes on with a walk that was cut off, or starts one.
    RecordStatus Boot(device_kit::SlotSink* sink = nullptr);
    // Call every second.
    RecordStatus Second();

    // Saves the place of this second, to go back to. Returns kNotStarted without a position.
    RecordStatus SavePoint();

    // The position of this second. Without one, `has_position` is false.
    const TrackPoint& Here() const { return here_; }
    std::uint8_t Satellites() const { return satellites_; }
    bool HasHeading() const { return has_heading_; }
    std::uint16_t Heading() const { return heading_; }
    std::uint32_t Steps() const { return steps_.Steps(); }
    std::uint32_t RefusedPositions() const { return jumps_.Refused(); }
    TrackRecorder& Recorder() { return recorder_; }

private:
    PointTime Time();
    void ReadSteps();
    void ReadPosition();

    TrackerDevices devices_;
    TrackRecorder recorder_;
    StepCounter steps_;
    JumpCheck jumps_;
    TrackPoint here_;
    std::uint8_t satellites_ = 0;
    bool has_heading_ = false;
    std::uint16_t heading_ = 0;
    std::uint32_t steps_stored_ = 0;
};

}  // namespace team_tracker
