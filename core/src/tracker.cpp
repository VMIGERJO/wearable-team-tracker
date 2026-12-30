#include "team_tracker/tracker.hpp"

#include <array>

namespace team_tracker {

RecordStatus Tracker::Boot(device_kit::SlotSink* sink) {
    const RecordStatus status = recorder_.Mount(sink);
    if (status != RecordStatus::kOk || recorder_.IsRecording()) {
        return status;
    }
    return recorder_.Start(Time());
}

RecordStatus Tracker::Second() {
    ReadSteps();
    ReadPosition();
    has_heading_ = devices_.compass != nullptr && devices_.compass->Read(heading_);
    if (devices_.clock.Uptime() % kSecondsPerPoint != 0) {
        return RecordStatus::kOk;
    }
    const std::uint32_t steps = Steps() - steps_stored_;
    steps_stored_ = Steps();
    return recorder_.Add(Time(), here_, steps, has_heading_ ? &heading_ : nullptr);
}

RecordStatus Tracker::SavePoint() {
    if (!here_.has_position) {
        return RecordStatus::kNotStarted;
    }
    return recorder_.SavePoint(Time(), here_.position);
}

PointTime Tracker::Time() {
    PointTime time;
    time.clock_was_set = devices_.clock.Now(time.seconds);
    if (!time.clock_was_set) {
        time.seconds = devices_.clock.Uptime();
    }
    return time;
}

void Tracker::ReadSteps() {
    if (devices_.motion == nullptr) {
        return;
    }
    std::array<Acceleration, MotionSensor::kSamplesPerSecond> samples{};
    std::size_t count = 0;
    // More than one round when the processor was busy.
    do {
        count = devices_.motion->Read(samples.data(), samples.size());
        steps_.Add(samples.data(), count);
    } while (count == samples.size());
}

void Tracker::ReadPosition() {
    Fix fix;
    const bool has_fix = devices_.gps != nullptr && devices_.gps->Read(fix);
    satellites_ = has_fix ? fix.satellites : std::uint8_t{0};
    here_ = {};
    if (has_fix && jumps_.Accept(fix.position, devices_.clock.Uptime())) {
        here_ = {true, fix.position};
    }
}

}  // namespace team_tracker
