// The device side of the demo: the real tracker, on simulated hardware.
//
// The page starts one WebAssembly instance for each time the power comes on, and throws it away
// when the power fails. Everything in memory is then gone, as on a real board; only the flash,
// which lives outside this module, is left.
#include <algorithm>
#include <array>
#include <optional>

#include "board.hpp"
#include "crypto.hpp"
#include "team_tracker/exchange.hpp"
#include "team_tracker/guide.hpp"
#include "team_tracker/pages.hpp"
#include "team_tracker/parts.hpp"
#include "team_tracker/team.hpp"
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
FROM_BOARD(usb_send) void usb_send(const std::uint8_t* data, std::uint32_t size);
// A flash of its own, so that the demo cuts the power while the track is being written.
FROM_BOARD(team_flash_read)
bool team_flash_read(std::uint32_t offset, std::uint8_t* data, std::uint32_t size);
FROM_BOARD(team_flash_write)
bool team_flash_write(std::uint32_t offset, const std::uint8_t* data, std::uint32_t size);
FROM_BOARD(team_flash_erase) bool team_flash_erase(std::uint32_t offset);
FROM_BOARD(radio_send) void radio_send(const std::uint8_t* data, std::uint32_t size);
// Returns the size of a message that arrived, or 0.
FROM_BOARD(radio_receive) std::uint32_t radio_receive(std::uint8_t* data);
// The device code chose another setting.
FROM_BOARD(radio_use)
void radio_use(std::uint32_t frequency, std::int32_t power, std::uint32_t spreading_factor);
FROM_BOARD(sos_down) bool sos_down();
FROM_BOARD(select_down) bool select_down();
// Microseconds since power-on.
FROM_BOARD(micros) double micros();
// The moment of the last whole second of GPS time. Returns that second, or 0 without GPS.
FROM_BOARD(pulse_read) std::uint32_t pulse_read(double* at);
// Returns the number of satellites, or 0 without a position.
FROM_BOARD(gps_read) std::uint32_t gps_read(std::int32_t* latitude, std::int32_t* longitude);
FROM_BOARD(motion_read) std::uint32_t motion_read(Acceleration* samples, std::uint32_t max);
FROM_BOARD(compass_read) std::uint32_t compass_read();
FROM_BOARD(uptime) std::uint32_t uptime();
// Seconds since 1970, or 0 when the clock is not set.
FROM_BOARD(unix_time) std::uint32_t unix_time();
FROM_BOARD(on_mark)
void on_mark(std::uint32_t slot, std::uint32_t is_start, std::uint32_t walk, std::uint32_t time);
// `heading` is negative without a compass, and `radius` when the points come from GPS.
FROM_BOARD(on_part)
void on_part(std::uint32_t slot, std::uint32_t time, std::uint32_t clock_was_set,
             std::uint32_t count, std::uint32_t steps, std::int32_t heading, std::int32_t radius);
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
static_assert(FunctionsOf(board::kParts).exchange_over_usb);
static_assert(FunctionsOf(board::kParts).recognise_activity);
static_assert(board::kParts.screen);
// The end of the flash holds what is not the track.
constexpr std::size_t kNumberBytes = 2 * device_kit::kSectorSize;
constexpr std::size_t kRouteBytes = 18 * device_kit::kSectorSize;

// One part of the flash chip.
class Flash : public device_kit::FlashDevice {
public:
    void Place(std::size_t start, std::size_t size) {
        start_ = start;
        size_ = size;
    }
    std::size_t Size() const override { return size_; }
    bool Read(std::size_t offset, std::uint8_t* data, std::size_t size) override {
        return flash_read(start_ + offset, data, size);
    }
    bool Write(std::size_t offset, const std::uint8_t* data, std::size_t size) override {
        return flash_write(start_ + offset, data, size);
    }
    bool EraseSector(std::size_t offset) override { return flash_erase(start_ + offset); }

private:
    std::size_t start_ = 0;
    std::size_t size_ = 0;
};

// The page puts what comes over the cable in `received`.
class Usb : public UsbLink {
public:
    std::size_t Read(std::uint8_t* data, std::size_t max) override {
        const std::size_t count = std::min(max, size - at_);
        std::copy_n(received.data() + at_, count, data);
        at_ += count;
        if (at_ == size) {
            at_ = size = 0;
        }
        return count;
    }
    bool Write(const std::uint8_t* data, std::size_t count) override {
        usb_send(data, static_cast<std::uint32_t>(count));
        return true;
    }

    std::array<std::uint8_t, 2048> received{};
    std::size_t size = 0;

private:
    std::size_t at_ = 0;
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

// Two sectors of the flash for the team.
class TeamFlash : public device_kit::FlashDevice {
public:
    explicit TeamFlash(std::uint32_t part) : start_(part * Size()) {}
    std::size_t Size() const override { return 2 * device_kit::kSectorSize; }
    bool Read(std::size_t offset, std::uint8_t* data, std::size_t size) override {
        return team_flash_read(start_ + offset, data, size);
    }
    bool Write(std::size_t offset, const std::uint8_t* data, std::size_t size) override {
        return team_flash_write(start_ + offset, data, size);
    }
    bool EraseSector(std::size_t offset) override { return team_flash_erase(start_ + offset); }

private:
    std::uint32_t start_;
};

class LoraRadio : public TeamRadio {
public:
    bool Send(const device_kit::Message& message) override {
        radio_send(message.bytes.data(), message.size);
        return true;
    }
    bool Receive(device_kit::Message& message, std::uint32_t) override {
        message.size = radio_receive(message.bytes.data());
        return message.size > 0;
    }
    bool Use(const RadioSetting& setting) override {
        radio_use(setting.frequency_hz, setting.power_dbm, setting.lora.spreading_factor);
        return true;
    }
    bool ReadSignal(Signal&) override { return false; }
};

class TwoButtons : public Buttons {
public:
    bool IsDown(Button button) override {
        return button == Button::kSos ? sos_down() : select_down();
    }
};

// The dots of the T-Beam Supreme. The page reads `shown`, eight dots in a byte.
class Oled : public Screen {
public:
    static constexpr int kWidth = 128;
    static constexpr int kHeight = 64;
    int Width() const override { return kWidth; }
    int Height() const override { return kHeight; }
    void SetDot(int x, int y, bool ink) override {
        if (x < 0 || x >= kWidth || y < 0 || y >= kHeight) {
            return;
        }
        std::uint8_t& eight = next_[static_cast<std::size_t>((y * kWidth + x) / 8)];
        const auto bit = static_cast<std::uint8_t>(1U << static_cast<unsigned>(x % 8));
        eight = static_cast<std::uint8_t>(ink ? eight | bit : eight & ~bit);
    }
    bool Refresh() override {
        shown = next_;
        return true;
    }
    bool IsBusy() override { return false; }
    bool IsPaper() const override { return false; }
    void Switch(bool on) override { is_on = on; }

    std::array<std::uint8_t, kWidth * kHeight / 8> shown{};
    bool is_on = false;

private:
    std::array<std::uint8_t, kWidth * kHeight / 8> next_{};
};

class MicroClock : public device_kit::Clock {
public:
    std::uint64_t NowMicros() override { return static_cast<std::uint64_t>(micros()); }
};

class GpsPulse : public SecondPulse {
public:
    bool Read(Pulse& pulse) override {
        double at = 0;
        pulse.unix_seconds = pulse_read(&at);
        pulse.at = static_cast<std::uint64_t>(at);
        return pulse.unix_seconds != 0;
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

Flash flash;
Flash number_flash;
Flash route_flash;
Usb usb;
Gps gps;
Motion motion;
MagneticCompass compass;
ChipClock chip_clock;
std::optional<Tracker> tracker;
std::optional<device_kit::HashLog::Cursor> cursor;
Guide guide;
Guidance shown;
SafeStore routes(route_flash);
std::optional<Exchange> exchange;
TeamFlash key_flash(0);
TeamFlash memory_flash(1);
TeamFlash setup_flash(2);
LoraRadio radio;
TwoButtons buttons;
Oled screen;
MicroClock micro_clock;
GpsPulse pulse;
std::optional<Team> team;
std::optional<Pages> pages;
RecordStatus stored = RecordStatus::kOk;
TeamRow row;
std::array<TrailPoint, Team::kTrailPoints> trail;

void Report(const TrackPart& part, std::uint32_t slot) {
    on_part(slot, part.time, part.clock_was_set, part.count, part.steps,
            part.has_heading ? part.heading : -1,
            part.is_estimated ? static_cast<std::int32_t>(part.radius) : -1);
    for (std::size_t i = 0; i < part.count; ++i) {
        const TrackPoint& point = part.points[i];
        on_point(point.has_position, point.position.latitude, point.position.longitude);
    }
}

}  // namespace

extern "C" {

TO_PAGE(boot) int boot() {
    const std::size_t track_bytes = flash_size() - kNumberBytes - kRouteBytes;
    flash.Place(0, track_bytes);
    number_flash.Place(track_bytes, kNumberBytes);
    route_flash.Place(track_bytes + kNumberBytes, kRouteBytes);
    TrackerDevices devices{chip_clock, flash};
    devices.numbers = &number_flash;
    devices.gps = &gps;
    devices.motion = board::kParts.motion_sensor ? &motion : nullptr;
    devices.compass = board::kParts.compass ? &compass : nullptr;
    tracker.emplace(devices, Hash, kDeviceId);
    const RecordStatus status = tracker->Boot();
    cursor = tracker->Recorder().Log().Begin();
    TeamDevices for_team{micro_clock, radio, key_flash, memory_flash, setup_flash};
    for_team.pulse = board::kParts.gps ? &pulse : nullptr;
    for_team.buttons = board::kParts.sos_button ? &buttons : nullptr;
    team.emplace(for_team, Hash, kCipher, kDeviceId);
    const bool has_team_memory = team->Boot();
    exchange.emplace(usb, *tracker, guide, routes, kDeviceId, &*team);
    exchange->Boot();
    // The simulated parts always answer.
    const auto found = [](bool is_on_board) {
        return is_on_board ? PartState::kWorks : PartState::kNotOnBoard;
    };
    PagesDevices for_pages{screen, micro_clock};
    for_pages.buttons = &buttons;
    pages.emplace(for_pages, FunctionsOf(board::kParts),
                  FoundParts{found(board::kParts.gps), found(board::kParts.motion_sensor),
                             found(board::kParts.compass)},
                  *tracker, guide, *team, *exchange, routes);
    pages->Boot();
    return status != RecordStatus::kOk ? static_cast<int>(status) : has_team_memory ? 0 : 99;
}
TO_PAGE(second) int second() {
    const RecordStatus status = tracker->Second();
    guide.Update(tracker->Here(), chip_clock.Uptime());
    team->Here(tracker->Here(), tracker->Steps());
    exchange->Poll(chip_clock.Uptime());
    stored = status;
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
        } else if (KindOf(slot) == SlotKind::kPart) {
            Report(DecodePart(slot), number);
        }
    }
}
// The points that are only in memory so far.
TO_PAGE(show_waiting) void show_waiting() { Report(tracker->Recorder().Waiting(), 0); }

TO_PAGE(save_point) int save_point() { return static_cast<int>(tracker->SavePoint()); }

TO_PAGE(is_recording) int is_recording() { return tracker->Recorder().IsRecording(); }

TO_PAGE(usb_address) std::uint8_t* usb_address() { return usb.received.data(); }
TO_PAGE(usb_room) std::uint32_t usb_room() { return usb.received.size(); }
// Takes this many bytes from the cable, and answers through usb_send.
TO_PAGE(usb_receive) void usb_receive(std::uint32_t size) {
    usb.size = size;
    const std::size_t used = tracker->UsedSlots();
    exchange->Poll(chip_clock.Uptime());
    if (tracker->UsedSlots() < used) {
        cursor = tracker->Recorder().Log().Begin();  // the walks were erased
    }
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
    const std::uint16_t heading = tracker->TrueHeading();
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

// Call this 20 times a second.
TO_PAGE(team_poll) void team_poll() {
    team->Poll();
    pages->Poll(stored);
}
TO_PAGE(screen_address) const std::uint8_t* screen_address() { return screen.shown.data(); }
TO_PAGE(screen_is_on) int screen_is_on() { return screen.is_on; }
TO_PAGE(team_count) std::uint32_t team_count() { return team->Count(); }
TO_PAGE(team_sos) std::uint32_t team_sos() { return static_cast<std::uint32_t>(team->Sos()); }
TO_PAGE(team_confirmed_by) std::uint32_t team_confirmed_by() { return team->ConfirmedBy(); }
TO_PAGE(team_sent) std::uint32_t team_sent() { return team->Sent(); }
// The radio setting of this moment, and the one after the next common rounds.
TO_PAGE(team_setting) std::uint32_t team_setting() { return team->Setting(); }
TO_PAGE(team_next_setting) std::uint32_t team_next_setting() { return team->NextSetting(); }
// Sends the stored route to everyone in the team.
TO_PAGE(share_route) int share_route() { return team->ShareRoute(routes, kEveryone); }
TO_PAGE(is_sharing) int is_sharing() { return team->Sharing().IsSending(); }
TO_PAGE(shared_pieces) std::uint32_t shared_pieces() { return team->Sharing().Sent(); }
TO_PAGE(pieces_to_share) std::uint32_t pieces_to_share() { return team->Sharing().Count(); }
TO_PAGE(pieces_needed) std::uint32_t pieces_needed() { return team->Sharing().Needed(); }
TO_PAGE(team_repeated) std::uint32_t team_repeated() {
    return team->Refused(TeamSeal::Result::kRepeated);
}
// Call this before the functions below it. Returns 1 when it was heard, and 2 more when it has a
// position, and 4 more when the distance is known.
TO_PAGE(team_read) std::uint32_t team_read(std::uint32_t number) {
    row = team->Row(static_cast<std::uint8_t>(number));
    return (row.was_heard ? 1U : 0U) | (row.has_position ? 2U : 0U) | (row.has_distance ? 4U : 0U);
}
TO_PAGE(row_name) const char* row_name() { return row.name; }
TO_PAGE(row_latitude) std::int32_t row_latitude() { return row.position.latitude; }
TO_PAGE(row_longitude) std::int32_t row_longitude() { return row.position.longitude; }
TO_PAGE(row_age) std::uint32_t row_age() { return row.age; }
TO_PAGE(row_distance) float row_distance() { return row.distance; }
TO_PAGE(row_direction) float row_direction() { return row.direction; }
// In metres, or -1 when the position came from GPS.
TO_PAGE(row_radius) std::int32_t row_radius() { return row.is_estimated ? row.radius : -1; }
TO_PAGE(row_sos) std::uint32_t row_sos() { return static_cast<std::uint32_t>(row.sos); }

TO_PAGE(row_direct) std::uint32_t row_direct() { return row.direct; }
TO_PAGE(row_repaired) std::uint32_t row_repaired() { return row.repaired; }
TO_PAGE(row_missing) std::uint32_t row_missing() { return row.missing; }
// Where a teammate was before. Call this before the functions below it.
TO_PAGE(trail_read) std::uint32_t trail_read(std::uint32_t number) {
    return team->Trail(static_cast<std::uint8_t>(number), trail);
}
TO_PAGE(trail_latitude) std::int32_t trail_latitude(std::uint32_t i) {
    return trail[i].position.latitude;
}
TO_PAGE(trail_longitude) std::int32_t trail_longitude(std::uint32_t i) {
    return trail[i].position.longitude;
}
TO_PAGE(trail_repaired) int trail_repaired(std::uint32_t i) { return trail[i].is_repaired; }

TO_PAGE(has_position) int has_position() { return tracker->Here().has_position; }
TO_PAGE(latitude) std::int32_t latitude() { return tracker->Here().position.latitude; }
TO_PAGE(longitude) std::int32_t longitude() { return tracker->Here().position.longitude; }
// Of the circle around an estimate in metres, or -1 when the position comes from GPS.
TO_PAGE(radius) float radius() {
    return tracker->Here().is_estimated ? tracker->Here().radius : -1.0F;
}
TO_PAGE(step_length) float step_length() { return tracker->StepLength(); }
// The place in Activity of activity.hpp.
TO_PAGE(activity) std::uint32_t activity() {
    return static_cast<std::uint32_t>(tracker->Activity());
}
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
