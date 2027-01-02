#include "team_tracker/track_recorder.hpp"

#include <algorithm>
#include <cmath>

namespace team_tracker {
namespace {

using device_kit::HashLog;
using device_kit::LogStatus;
using device_kit::SlotBytes;
using device_kit::SlotSink;

constexpr float kRadiansPerHundredth = 1.745329e-4F;

// Remembers where the last walk stands, while it passes every slot on.
class Tail : public SlotSink {
public:
    explicit Tail(SlotSink* next) : next_(next) {}

    void OnSlot(const SlotBytes& slot) override {
        last = slot;
        if (KindOf(slot) == SlotKind::kMark) {
            const WalkMark mark = DecodeMark(slot);
            walk = mark.walk;
            under_way = mark.is_start;
            saved = 0;
        } else if (KindOf(slot) == SlotKind::kSaved) {
            saved = DecodeSaved(slot).number;
        }
        if (next_ != nullptr) {
            next_->OnSlot(slot);
        }
    }

    std::uint16_t walk = 0;
    bool under_way = false;
    std::uint8_t saved = 0;
    SlotBytes last{};

private:
    SlotSink* next_;
};

bool SameData(const SlotBytes& a, const SlotBytes& b) {
    return std::equal(a.begin(), a.begin() + device_kit::kHashOffset, b.begin());
}

RecordStatus Translate(LogStatus status) {
    switch (status) {
        case LogStatus::kOk:
            return RecordStatus::kOk;
        case LogStatus::kFull:
            return RecordStatus::kFull;
        default:
            return RecordStatus::kStorageError;
    }
}

}  // namespace

RecordStatus TrackRecorder::Mount(SlotSink* sink) {
    Tail tail(sink);
    const LogStatus status = log_.Mount({}, &tail);
    recording_ = status == LogStatus::kOk && tail.under_way;
    walk_ = tail.walk;
    saved_ = tail.saved;
    part_ = {};
    heard_ = {};
    return Translate(status);
}

RecordStatus TrackRecorder::Start(const PointTime& time) {
    WalkMark mark;
    mark.is_start = true;
    mark.walk = static_cast<std::uint16_t>(walk_ + 1U);
    mark.time = time.seconds;
    mark.clock_was_set = time.clock_was_set;
    mark.device_id = device_id_;
    const RecordStatus status = Store(Encode(mark));
    if (status == RecordStatus::kOk) {
        walk_ = mark.walk;
        recording_ = true;
        saved_ = 0;
        part_ = {};
        heard_ = {};
    }
    return status;
}

RecordStatus TrackRecorder::Stop(const PointTime& time) {
    if (!recording_) {
        return RecordStatus::kNotStarted;
    }
    // A full log has no room for the end. The walk has to be over anyway, or nobody could erase it.
    if (log_.FreeSlots() == 0) {
        recording_ = false;
        part_ = {};
        heard_ = {};
        return RecordStatus::kOk;
    }
    if (const RecordStatus status = StoreWaiting(); status != RecordStatus::kOk) {
        return status;
    }
    if (log_.FreeSlots() == 0) {
        recording_ = false;
        return RecordStatus::kOk;
    }
    WalkMark mark;
    mark.is_start = false;
    mark.walk = walk_;
    mark.time = time.seconds;
    mark.clock_was_set = time.clock_was_set;
    mark.device_id = device_id_;
    const RecordStatus status = Store(Encode(mark));
    recording_ = status != RecordStatus::kOk;
    return status;
}

RecordStatus TrackRecorder::SavePoint(const PointTime& time, const Position& position) {
    if (!recording_) {
        return RecordStatus::kNotStarted;
    }
    if (saved_ == 255) {
        return RecordStatus::kFull;
    }
    if (const RecordStatus status = StoreWaiting(); status != RecordStatus::kOk) {
        return status;
    }
    SavedPoint point;
    point.walk = walk_;
    point.number = static_cast<std::uint8_t>(saved_ + 1U);
    point.time = time.seconds;
    point.clock_was_set = time.clock_was_set;
    point.position = position;
    const RecordStatus status = Store(Encode(point));
    if (status == RecordStatus::kOk) {
        saved_ = point.number;
    }
    return status;
}

RecordStatus TrackRecorder::Add(const PointTime& time, const TrackPoint& point, std::uint32_t steps,
                                const std::uint16_t* heading) {
    if (!recording_) {
        return RecordStatus::kNotStarted;
    }
    if (part_.count > 0 && !BelongsToPart(time, point)) {
        if (const RecordStatus status = StorePart(); status != RecordStatus::kOk) {
            return status;
        }
    }
    if (part_.count == 0) {
        part_.walk = walk_;
        part_.time = time.seconds;
        part_.clock_was_set = time.clock_was_set;
        part_.is_estimated = point.is_estimated;
    }
    part_.points[part_.count] = point;
    ++part_.count;
    // A point too far from the others starts a slot of its own.
    SlotBytes slot;
    if (!Encode(part_, slot)) {
        --part_.count;
        if (const RecordStatus status = StorePart(); status != RecordStatus::kOk) {
            return status;
        }
        return Add(time, point, steps, heading);
    }
    part_.radius = std::max(part_.radius, point.radius);
    Gather(steps, heading);
    return part_.count == kPointsPerSlot ? StoreWaiting() : RecordStatus::kOk;
}

RecordStatus TrackRecorder::AddHeard(const PointTime& time, const HeardMessage& message) {
    if (!recording_) {
        return RecordStatus::kNotStarted;
    }
    const bool belongs = heard_.count < HeardPair::kMost &&
                         time.clock_was_set == heard_.clock_was_set && time.seconds >= heard_.time &&
                         time.seconds - heard_.time <= HeardPair::kMostBetween;
    if (heard_.count > 0 && !belongs) {
        if (const RecordStatus status = StoreHeard(); status != RecordStatus::kOk) {
            return status;
        }
    }
    if (heard_.count == 0) {
        heard_.walk = walk_;
        heard_.time = time.seconds;
        heard_.clock_was_set = time.clock_was_set;
    }
    heard_.between = time.seconds - heard_.time;
    heard_.messages[heard_.count] = message;
    ++heard_.count;
    return heard_.count == HeardPair::kMost ? StoreHeard() : RecordStatus::kOk;
}

RecordStatus TrackRecorder::Erase() {
    if (recording_) {
        return RecordStatus::kRefused;
    }
    return EraseAnyway();
}

RecordStatus TrackRecorder::EraseAnyway() {
    recording_ = false;
    saved_ = 0;
    part_ = {};
    heard_ = {};
    return Translate(log_.EraseAll());
}

void TrackRecorder::NumberAfter(std::uint16_t walk) {
    walk_ = std::max(walk_, walk);
}

// The time of a point follows from its place, so there can be no gap, and the clock can't change.
// A slot says once for all of its points whether they are estimates.
bool TrackRecorder::BelongsToPart(const PointTime& time, const TrackPoint& point) const {
    return part_.count < kPointsPerSlot && point.is_estimated == part_.is_estimated && time.clock_was_set == part_.clock_was_set &&
           time.seconds == part_.time + part_.count * kSecondsPerPoint;
}

void TrackRecorder::Gather(std::uint32_t steps, const std::uint16_t* heading) {
    part_.steps = static_cast<std::uint8_t>(std::min<std::uint32_t>(part_.steps + steps, 255U));
    if (heading == nullptr) {
        return;
    }
    if (!part_.has_heading) {
        heading_north_ = 0.0F;
        heading_east_ = 0.0F;
        part_.has_heading = true;
    }
    const float angle = static_cast<float>(*heading) * kRadiansPerHundredth;
    heading_north_ += std::cos(angle);
    heading_east_ += std::sin(angle);
    const float average = std::atan2(heading_east_, heading_north_) / kRadiansPerHundredth;
    part_.heading = static_cast<std::uint16_t>(
        std::lround(average < 0.0F ? average + 36000.0F : average) % 36000);
}

RecordStatus TrackRecorder::StoreWaiting() {
    const RecordStatus status = StorePart();
    return status == RecordStatus::kOk ? StoreHeard() : status;
}

RecordStatus TrackRecorder::StoreHeard() {
    if (heard_.count == 0) {
        return RecordStatus::kOk;
    }
    const RecordStatus status = Store(Encode(heard_));
    if (status == RecordStatus::kOk) {
        heard_ = {};
    }
    return status;
}

RecordStatus TrackRecorder::StorePart() {
    if (part_.count == 0) {
        return RecordStatus::kOk;
    }
    SlotBytes slot;
    if (!Encode(part_, slot)) {
        return RecordStatus::kStorageError;
    }
    const RecordStatus status = Store(slot);
    if (status == RecordStatus::kOk) {
        part_ = {};
    }
    return status;
}

// After a failed write the slot may hold nothing, a part or everything. Only a new scan can tell,
// so it looks before it tries once more.
RecordStatus TrackRecorder::Store(SlotBytes slot) {
    LogStatus status = log_.Append(slot);
    if (status == LogStatus::kOk || status == LogStatus::kFull) {
        return Translate(status);
    }
    Tail tail(nullptr);
    status = log_.Mount({}, &tail);
    if (status == LogStatus::kOk && !SameData(tail.last, slot)) {
        status = log_.Append(slot);
    }
    return Translate(status);
}

}  // namespace team_tracker
