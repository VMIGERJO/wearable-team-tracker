// The device side of the demo: the real tracker, on simulated hardware.
//
// The page starts one WebAssembly instance for each time the power comes on, and throws it away
// when the power fails. Everything in memory is then gone, as on a real board; only the flash,
// which lives outside this module, is left.
#include <array>
#include <optional>

#include "board.hpp"
#include "team_tracker/guide.hpp"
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
FROM_BOARD(on_saved)
void on_saved(std::uint32_t slot, std::int32_t latitude, std::int32_t longitude);
// The points of the part that was passed just before.
FROM_BOARD(on_point)
void on_point(std::uint32_t has_position, std::int32_t latitude, std::int32_t longitude);
}

namespace {

constexpr std::uint64_t kDeviceId = 0x7A000001;  // invented
static_assert(FunctionsOf(board::kParts).record_track);
static_assert(FunctionsOf(board::kParts).follow_route);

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
Guide guide;
Guidance shown;
// The page puts a route here. In milestone 3 it comes over USB.
std::array<char, 16384> route_text;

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
TO_PAGE(second) int second() {
    const RecordStatus status = tracker->Second();
    guide.Update(tracker->Here(), chip_clock.Uptime());
    return static_cast<int>(status);
}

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
        } else if (KindOf(slot) == SlotKind::kSaved) {
            const SavedPoint saved = DecodeSaved(slot);
            on_saved(number, saved.position.latitude, saved.position.longitude);
        } else {
            Report(DecodePart(slot), number);
        }
    }
}
// The points that are only in memory so far.
TO_PAGE(show_waiting) void show_waiting() { Report(tracker->Recorder().Waiting(), 0); }

TO_PAGE(save_point) int save_point() { return static_cast<int>(tracker->SavePoint()); }

TO_PAGE(route_address) char* route_address() { return route_text.data(); }
TO_PAGE(route_room) std::uint32_t route_room() { return route_text.size(); }
TO_PAGE(load_route) int load_route(std::uint32_t size) {
    return static_cast<int>(guide.Load(route_text.data(), size));
}
TO_PAGE(follow_route) int follow_route() { return guide.FollowRoute(); }
// Target 0 is the start of the walk, and 1 the first saved point.
TO_PAGE(go_back) int go_back(std::uint32_t target, int straight) {
    return guide.GoBack(tracker->Recorder(), static_cast<std::uint8_t>(target), straight != 0);
}
TO_PAGE(guide_mode) std::uint32_t guide_mode() { return static_cast<std::uint32_t>(guide.Mode()); }
// Call this before the functions below it. Returns 0 when there is nothing to show.
TO_PAGE(guide_read) int guide_read() { return guide.Get(shown); }
TO_PAGE(guide_next) std::uint32_t guide_next() { return static_cast<std::uint32_t>(shown.next); }
TO_PAGE(guide_to_next) float guide_to_next() { return shown.to_next; }
TO_PAGE(guide_to_end) float guide_to_end() { return shown.to_end; }
TO_PAGE(guide_off) float guide_off() { return shown.off; }
TO_PAGE(guide_is_off) int guide_is_off() { return shown.is_off; }
TO_PAGE(guide_is_finished) int guide_is_finished() { return shown.is_finished; }
TO_PAGE(guide_arrow) float guide_arrow() {
    const std::uint16_t heading = tracker->Heading();
    float degrees = 0.0F;
    guide.Arrow(tracker->HasHeading() ? &heading : nullptr, degrees);
    return degrees;
}
// The route or way back that it follows, in metres from the origin.
TO_PAGE(line_count) std::uint32_t line_count() { return guide.Followed().line.Count(); }
TO_PAGE(line_latitude) std::int32_t line_latitude() { return guide.Followed().line.Origin().latitude; }
TO_PAGE(line_longitude) std::int32_t line_longitude() {
    return guide.Followed().line.Origin().longitude;
}
TO_PAGE(line_east) float line_east(std::uint32_t i) { return guide.Followed().line.Point(i).east; }
TO_PAGE(line_north) float line_north(std::uint32_t i) { return guide.Followed().line.Point(i).north; }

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
