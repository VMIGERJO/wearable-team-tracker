// The device side of the demo: the real tracker, on simulated hardware.
//
// The page starts one WebAssembly instance for each time the power comes on, and throws it away
// when the power fails. Everything in memory is then gone, as on a real board; only the flash,
// which lives outside this module, is left.
#include <optional>

#include "board.hpp"
#include "team_tracker/parts.hpp"
#include "team_tracker/tracker.hpp"

using namespace team_tracker;

#define FROM_BOARD(name) __attribute__((import_module("board"), import_name(#name)))
#define TO_PAGE(name) __attribute__((export_name(#name), used))

extern "C" {
FROM_BOARD(flash_size) std::uint32_t flash_size();
FROM_BOARD(flash_read) bool flash_read(std::uint32_t offset, std::uint8_t* data, std::uint32_t size);
FROM_BOARD(flash_write)
bool flash_write(std::uint32_t offset, const std::uint8_t* data, std::uint32_t size);
FROM_BOARD(flash_erase) bool flash_erase(std::uint32_t offset);
FROM_BOARD(sha256) bool sha256(const std::uint8_t* data, std::uint32_t size, std::uint8_t* out);
// Returns the number of satellites, or 0 without a position.
FROM_BOARD(gps_read) std::uint32_t gps_read(std::int32_t* latitude, std::int32_t* longitude);
FROM_BOARD(motion_read) std::uint32_t motion_read(Acceleration* samples, std::uint32_t max);
FROM_BOARD(compass_read) std::uint32_t compass_read();
FROM_BOARD(uptime) std::uint32_t uptime();
// Seconds since 1970, or 0 when the clock is not set.
FROM_BOARD(unix_time) std::uint32_t unix_time();
FROM_BOARD(on_mark)
void on_mark(std::uint32_t slot, std::uint32_t is_start, std::uint32_t walk, std::uint32_t time);
FROM_BOARD(on_part)
void on_part(std::uint32_t slot, std::uint32_t time, std::uint32_t clock_was_set,
             std::uint32_t count, std::uint32_t steps, std::int32_t heading);
// The points of the part that was passed just before.
FROM_BOARD(on_point)
void on_point(std::uint32_t has_position, std::int32_t latitude, std::int32_t longitude);
}

namespace {

constexpr std::uint64_t kDeviceId = 0x7A000001;  // invented
static_assert(FunctionsOf(board::kParts).record_track);

class Flash : public device_kit::FlashDevice {
public:
    std::size_t Size() const override { return flash_size(); }
    bool Read(std::size_t offset, std::uint8_t* data, std::size_t size) override {
        return flash_read(offset, data, size);
    }
    bool Write(std::size_t offset, const std::uint8_t* data, std::size_t size) override {
        return flash_write(offset, data, size);
    }
    bool EraseSector(std::size_t offset) override { return flash_erase(offset); }
};

class Gps : public PositionSource {
public:
    bool Read(Fix& fix) override {
        fix.satellites = static_cast<std::uint8_t>(
            gps_read(&fix.position.latitude, &fix.position.longitude));
        return fix.satellites > 0;
    }
};

class Motion : public MotionSensor {
public:
    std::size_t Read(Acceleration* samples, std::size_t max) override {
        return motion_read(samples, max);
    }
};

class MagneticCompass : public Compass {
public:
    bool Read(std::uint16_t& heading) override {
        heading = static_cast<std::uint16_t>(compass_read());
        return true;
    }
};

class ChipClock : public Clock {
public:
    std::uint32_t Uptime() override { return uptime(); }
    bool Now(std::uint32_t& seconds) override {
        seconds = unix_time();
        return seconds != 0;
    }
};

bool Hash(const std::uint8_t* data, std::size_t size, device_kit::Digest& out) {
    return sha256(data, size, out.data());
}

Flash flash;
Gps gps;
Motion motion;
MagneticCompass compass;
ChipClock chip_clock;
std::optional<Tracker> tracker;
std::optional<device_kit::HashLog::Cursor> cursor;

void Report(const TrackPart& part, std::uint32_t slot) {
    on_part(slot, part.time, part.clock_was_set, part.count, part.steps,
            part.has_heading ? part.heading : -1);
    for (std::size_t i = 0; i < part.count; ++i) {
        const TrackPoint& point = part.points[i];
        on_point(point.has_position, point.position.latitude, point.position.longitude);
    }
}

}  // namespace

extern "C" {

TO_PAGE(boot) int boot() {
    TrackerDevices devices{chip_clock, flash};
    devices.gps = &gps;
    devices.motion = board::kParts.motion_sensor ? &motion : nullptr;
    devices.compass = board::kParts.compass ? &compass : nullptr;
    tracker.emplace(devices, Hash, kDeviceId);
    const RecordStatus status = tracker->Boot();
    cursor = tracker->Recorder().Log().Begin();
    return static_cast<int>(status);
}
TO_PAGE(second) int second() { return static_cast<int>(tracker->Second()); }

// Reads what was stored since the last call back from the flash. The first time that is everything.
TO_PAGE(read_new) int read_new() {
    while (true) {
        device_kit::SlotBytes slot;
        device_kit::Digest previous;
        bool found = false;
        const auto status = tracker->Recorder().Log().ReadNext(*cursor, slot, previous, found);
        if (status != device_kit::LogStatus::kOk) {
            return static_cast<int>(status);
        }
        if (!found) {
            return 0;
        }
        const std::uint32_t number = cursor->next_slot - 1;
        if (KindOf(slot) == SlotKind::kMark) {
            const WalkMark mark = DecodeMark(slot);
            on_mark(number, mark.is_start, mark.walk, mark.time);
        } else {
            Report(DecodePart(slot), number);
        }
    }
}
// The points that are only in memory so far.
TO_PAGE(show_waiting) void show_waiting() { Report(tracker->Recorder().Waiting(), 0); }

TO_PAGE(has_position) int has_position() { return tracker->Here().has_position; }
TO_PAGE(latitude) std::int32_t latitude() { return tracker->Here().position.latitude; }
TO_PAGE(longitude) std::int32_t longitude() { return tracker->Here().position.longitude; }
TO_PAGE(satellites) std::uint32_t satellites() { return tracker->Satellites(); }
TO_PAGE(steps) std::uint32_t steps() { return tracker->Steps(); }
TO_PAGE(heading) std::uint32_t heading() { return tracker->Heading(); }
TO_PAGE(refused) std::uint32_t refused() { return tracker->RefusedPositions(); }
TO_PAGE(damaged_count) std::uint32_t damaged_count() {
    return tracker->Recorder().Log().Summary().damaged_slots;
}
TO_PAGE(capacity) std::uint32_t capacity() { return tracker->Recorder().Log().CapacitySlots(); }
TO_PAGE(free_slots) std::uint32_t free_slots() { return tracker->Recorder().Log().FreeSlots(); }

}  // extern "C"
