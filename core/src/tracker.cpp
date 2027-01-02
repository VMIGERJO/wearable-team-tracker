#include "team_tracker/tracker.hpp"

#include <array>
#include <cmath>

#include "team_tracker/crc32.hpp"
#include "team_tracker/magnetic_north.hpp"
#include "team_tracker/safe_store.hpp"

namespace team_tracker {

RecordStatus Tracker::Boot(device_kit::SlotSink* sink) {
    RecordStatus status = recorder_.Mount(sink);
    if (status == RecordStatus::kOk) {
        status = FinishErase();
    }
    if (status != RecordStatus::kOk || recorder_.IsRecording()) {
        return status;
    }
    return recorder_.Start(Time());
}

RecordStatus Tracker::Second() {
    ReadSteps();
    ReadPosition();
    has_heading_ = devices_.compass != nullptr && devices_.compass->Read(heading_);
    FindNorth();
    ContinuePosition();
    // Between two walks there is nothing to store.
    if (devices_.clock.Uptime() % kSecondsPerPoint != 0 || !recorder_.IsRecording()) {
        return RecordStatus::kOk;
    }
    const std::uint32_t steps = Steps() - steps_stored_;
    steps_stored_ = Steps();
    return recorder_.Add(Time(), here_, steps, has_heading_ ? &heading_ : nullptr);
}

RecordStatus Tracker::SavePoint() {
    if (!here_.has_position || here_.is_estimated) {
        return RecordStatus::kNotStarted;
    }
    return recorder_.SavePoint(Time(), here_.position);
}

void Tracker::OnHeard(const HeardMessage& message) {
    if (recorder_.IsRecording()) {
        recorder_.AddHeard(Time(), message);
    }
}

// A power cut can stop an erase halfway. The oldest walks are then still there, and the last of them
// may have lost its end. Going on with that walk would hide the new points behind a walk that the
// routes app already has. So what was meant to go, goes now.
RecordStatus Tracker::FinishErase() {
    std::uint16_t erased = 0;
    // Recording matters more than the number, so without it the walk goes on.
    if (devices_.numbers == nullptr || !ReadErased(erased)) {
        return RecordStatus::kOk;
    }
    if (erased > 0 && UsedSlots() > 0 && recorder_.Walk() <= erased) {
        if (const RecordStatus status = recorder_.EraseAnyway(); status != RecordStatus::kOk) {
            return status;
        }
    }
    recorder_.NumberAfter(erased);
    return RecordStatus::kOk;
}

RecordStatus Tracker::EndWalk() {
    return recorder_.IsRecording() ? recorder_.Stop(Time()) : RecordStatus::kOk;
}

RecordStatus Tracker::StartWalk() {
    return recorder_.IsRecording() ? RecordStatus::kOk : recorder_.Start(Time());
}

std::size_t Tracker::UsedSlots() const {
    return recorder_.Log().CapacitySlots() - recorder_.Log().FreeSlots();
}

RecordStatus Tracker::EraseWalks(std::size_t used_slots, std::uint16_t last_walk) {
    if (devices_.numbers == nullptr || recorder_.IsRecording() || used_slots != UsedSlots() ||
        last_walk != recorder_.Walk()) {
        return RecordStatus::kRefused;
    }
    // The number goes first. See FinishErase.
    return StoreErased(last_walk) ? recorder_.Erase() : RecordStatus::kStorageError;
}

bool Tracker::ReadErased(std::uint16_t& walk) {
    walk = 0;
    SafeStore store(*devices_.numbers);
    if (store.Mount() != SafeStore::Status::kOk) {
        return false;
    }
    std::array<std::uint8_t, 2> bytes{};
    store.Read(0, bytes.data(), bytes.size());
    walk = static_cast<std::uint16_t>(bytes[0] | bytes[1] << 8U);
    return true;
}

bool Tracker::StoreErased(std::uint16_t walk) {
    const std::array<std::uint8_t, 2> bytes{static_cast<std::uint8_t>(walk),
                                            static_cast<std::uint8_t>(walk >> 8U)};
    using Status = SafeStore::Status;
    SafeStore store(*devices_.numbers);
    return store.Mount() == Status::kOk &&
           store.Begin(bytes.size(), Crc32(bytes.data(), bytes.size())) == Status::kOk &&
           store.Add(bytes.data(), bytes.size()) == Status::kOk && store.Check() == Status::kOk &&
           store.Commit() == Status::kOk;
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
        const std::uint32_t before = steps_.Steps();
        steps_.Add(samples.data(), count);
        activity_.Add(samples.data(), count, steps_.Steps() > before);
    } while (count == samples.size());
}

void Tracker::ReadPosition() {
    Fix fix;
    const bool has_fix = devices_.gps != nullptr && devices_.gps->Read(fix);
    satellites_ = has_fix ? fix.satellites : std::uint8_t{0};
    here_ = {};
    if (has_fix && jumps_.Accept(fix.position, devices_.clock.Uptime())) {
        here_.has_position = true;
        here_.position = fix.position;
    }
}

// Once is enough: on foot it changes by far less than the compass is off.
void Tracker::FindNorth() {
    std::uint32_t now = 0;
    if (!knows_north_ && here_.has_position && devices_.clock.Now(now)) {
        knows_north_ = true;
        magnetic_north_ = MagneticNorth(here_.position, now);
    }
}

std::uint16_t Tracker::TrueHeading() const {
    const auto turned = static_cast<std::int32_t>(std::lround(magnetic_north_ * 100.0F));
    return static_cast<std::uint16_t>((heading_ + turned + 36000) % 36000);
}

void Tracker::ContinuePosition() {
    if (devices_.motion == nullptr || devices_.compass == nullptr) {
        return;
    }
    const float direction = static_cast<float>(TrueHeading()) / 100.0F;
    reckoning_.Walk(Steps() - steps_reckoned_, steps_.Cadence(),
                    has_heading_ ? &direction : nullptr);
    steps_reckoned_ = Steps();
    reckoning_.Gps(here_.has_position ? &here_.position : nullptr);
    if (!here_.has_position && reckoning_.Get(here_.position, here_.radius)) {
        here_.has_position = true;
        here_.is_estimated = true;
    }
}

}  // namespace team_tracker
