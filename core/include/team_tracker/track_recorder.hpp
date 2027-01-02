#pragma once

#include <cstdint>

#include "device_kit/hash_log.hpp"
#include "team_tracker/track.hpp"

namespace team_tracker {

enum class RecordStatus {
    kOk,
    kNotStarted,  // no walk is being recorded
    kFull,
    kStorageError,
    kRefused,  // it would lose something
};

struct PointTime {
    std::uint32_t seconds = 0;
    bool clock_was_set = false;
};

// Gathers points and stores them per ten seconds, so a power cut loses at most the last ten (TT-14).
class TrackRecorder {
public:
    TrackRecorder(device_kit::FlashDevice& flash, device_kit::Sha256 sha256,
                  std::uint64_t device_id)
        : log_(flash, sha256, IsKnownSlot), device_id_(device_id) {}

    // Call after every start of the device. A walk that was under way goes on. Passes everything
    // that is stored to `sink`, if there is one.
    RecordStatus Mount(device_kit::SlotSink* sink = nullptr);

    bool IsRecording() const { return recording_; }
    std::uint16_t Walk() const { return walk_; }

    RecordStatus Start(const PointTime& time);
    // Also stores the points that were still waiting. In a full log the walk ends without a mark,
    // and goes on after a restart.
    RecordStatus Stop(const PointTime& time);

    // Call every kSecondsPerPoint. `steps` counts since the last call, and `heading` is null without
    // a compass. After an error the waiting points are kept, and the next call first tries to store
    // them again. If that fails too, its own point is lost.
    RecordStatus Add(const PointTime& time, const TrackPoint& point, std::uint32_t steps,
                     const std::uint16_t* heading);

    // A message of a teammate that arrived now (TT-18). It is stored together with the next one or
    // with the next part of the track, so a power cut loses no more of these than of the track.
    RecordStatus AddHeard(const PointTime& time, const HeardMessage& message);

    // Stores a place to go back to, and the waiting points before it. The first of a walk gets
    // number 1. There is room for 255.
    RecordStatus SavePoint(const PointTime& time, const Position& position);
    std::uint8_t SavedPoints() const { return saved_; }

    // Removes all walks. Returns kRefused while one is being recorded. The next walk still gets the
    // next number. After a power cut in the middle the oldest walks may still be there.
    RecordStatus Erase();
    // The same, also during a walk, which is then over.
    RecordStatus EraseAnyway();
    // The next walk gets a higher number than this one.
    void NumberAfter(std::uint16_t walk);

    const TrackPart& Waiting() const { return part_; }
    const device_kit::HashLog& Log() const { return log_; }
    device_kit::HashLog& Log() { return log_; }

private:
    bool BelongsToPart(const PointTime& time, const TrackPoint& point) const;
    void Gather(std::uint32_t steps, const std::uint16_t* heading);
    RecordStatus StoreWaiting();
    RecordStatus StorePart();
    RecordStatus StoreHeard();
    RecordStatus Store(device_kit::SlotBytes slot);

    device_kit::HashLog log_;
    std::uint64_t device_id_;
    bool recording_ = false;
    std::uint16_t walk_ = 0;
    std::uint8_t saved_ = 0;  // in this walk
    TrackPart part_;
    HeardPair heard_;
    // The sum of the directions of all headings in the part. An average of the numbers themselves
    // would go wrong around north, between 359 and 1.
    float heading_north_ = 0.0F;
    float heading_east_ = 0.0F;
};

}  // namespace team_tracker
