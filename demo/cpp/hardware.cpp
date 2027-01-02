// The simulated hardware of the demo: the same walk, flash, radio and teammates as in the tests.
#include <algorithm>
#include <array>
#include <optional>

#include "crypto.hpp"
#include "simulated_flash.hpp"
#include "simulated_team.hpp"
#include "simulated_walk.hpp"

#define TO_PAGE(name) __attribute__((export_name(#name), used))

namespace {

std::optional<SimulatedFlash> flash;
std::optional<SimulatedWalk> walk;
std::optional<SimulatedGps> gps;
std::optional<SimulatedMotion> motion;
std::optional<SimulatedCompass> compass;
std::optional<SimulatedClock> device_clock;
team_tracker::Fix fix;
// The visitor has radio 0, and the teammates the others.
std::optional<SimulatedFlash> team_flash;
std::optional<SimulatedTeam> team;
std::uint64_t power_on_at = 0;
bool is_sos_down = false;
bool is_select_down = false;
constexpr std::size_t kTeammates = 7;
// Metres on the usual setting. Weak signals also differ from one message to the next.
constexpr double kRange = 3000;
constexpr double kWeakRange = 450;
constexpr double kWeakFading = 6;  // decibels
// The page copies flash data and motion samples through here.
alignas(4) std::array<std::uint8_t, 512> transfer{};

enum WriteResult { kFailed = 0, kDone = 1, kPowerCut = 2 };

template <typename Operation>
int Attempt(Operation operation) {
    try {
        return operation() ? kDone : kFailed;
    } catch (const PowerCut&) {
        return kPowerCut;
    }
}

}  // namespace

extern "C" {

TO_PAGE(create) void create(std::uint32_t sectors, std::uint32_t seed) {
    flash.emplace(sectors * device_kit::kSectorSize, seed);
    walk.emplace(seed);
    gps.emplace(*walk);
    motion.emplace(*walk);
    compass.emplace(*walk);
    device_clock.emplace(*walk);
    team_flash.emplace(6 * device_kit::kSectorSize, seed + 1);
    team.emplace(seed);
    power_on_at = 0;
    team->net.AddRadio();
}
// The message for the first member is in the transfer buffer. The others get the same one with their
// own number. Returns false if one of them does not accept it.
TO_PAGE(create_team) int create_team(std::uint32_t size, std::uint32_t seed) {
    constexpr team_tracker::Parts kFull{true, true, true, true, true, true};
    for (std::uint32_t i = 1; i <= kTeammates; ++i) {
        team->members.push_back(std::make_unique<SimulatedMember>(
            team->net, team->net.AddRadio(), seed + 10 * i, kFull, Hash, kCipher));
        SimulatedMember& member = *team->members.back();
        member.walk.StartAt(300.0 * i);
        member.walk.SetSpeed(1.0 + 0.1 * (i % 4));
        member.walk.SetStanding(i == kTeammates);
        member.crystal_error = (i % 2 == 0 ? 1 : -1) * 15e-6;
        transfer[0] = static_cast<std::uint8_t>(i + 1);
        if (!member.SwitchOn() || member.Team().SetUp(transfer.data(), size) !=
                                      team_tracker::Team::SetupStatus::kOk) {
            return 0;
        }
    }
    return 1;
}
// A twentieth of a second for the radio and the teammates.
TO_PAGE(tick) void tick() { team->Tick(); }
TO_PAGE(radio_send) void radio_send(std::uint32_t size) {
    device_kit::Message message;
    message.size = std::min<std::size_t>(size, message.bytes.size());
    std::copy_n(transfer.begin(), message.size, message.bytes.begin());
    team->net.Send(0, message);
}
TO_PAGE(radio_receive) std::uint32_t radio_receive() {
    device_kit::Message message;
    if (!team->net.Receive(0, message)) {
        return 0;
    }
    std::copy_n(message.bytes.begin(), message.size, transfer.begin());
    return message.size;
}
TO_PAGE(radio_use)
void radio_use(std::uint32_t frequency, std::int32_t power, std::uint32_t spreading_factor) {
    for (const team_tracker::RadioSetting& setting : team_tracker::kRadioSettings) {
        if (setting.frequency_hz == frequency && setting.power_dbm == power &&
            setting.lora.spreading_factor == spreading_factor) {
            team->net.Use(0, setting);
        }
    }
}
// As if there are hills and houses between everyone.
TO_PAGE(weaken_signals) void weaken_signals(int weak) {
    team->net.SetRange(weak != 0 ? kWeakRange : kRange);
    team->net.SetFading(weak != 0 ? kWeakFading : 0);
}
// How many teammates have the whole route that the visitor sent.
TO_PAGE(mates_with_route) std::uint32_t mates_with_route() {
    return static_cast<std::uint32_t>(
        std::count_if(team->members.begin(), team->members.end(), [](const auto& member) {
            return member->IsOn() && member->Team().Offered().IsComplete();
        }));
}
// Each teammate removes the route, before another try.
TO_PAGE(forget_routes) void forget_routes() {
    for (const auto& member : team->members) {
        member->Team().ForgetOffer();
    }
}
TO_PAGE(block_radio) void block_radio(int blocked) { team->net.Block(0, blocked != 0); }
// Someone who recorded a message of a teammate sends it again. Takes one that is a while old.
TO_PAGE(repeat_message) int repeat_message() {
    for (const auto& one : team->net.Transmissions()) {
        if (one.from == 1) {
            team->net.Intrude(one.message);
            return 1;
        }
    }
    return 0;
}
// The airtime that the visitor's radio used in one band in the last hour, in seconds.
TO_PAGE(airtime_used) double airtime_used(std::uint32_t band) {
    constexpr std::uint64_t kHour = 3'600'000'000;
    std::uint64_t sum = 0;
    for (const auto& one : team->net.Transmissions()) {
        const bool counts = one.from == 0 && one.end + kHour > team->net.Now() &&
                            static_cast<std::uint32_t>(one.setting.band) == band;
        sum += counts ? one.end - one.start : 0;
    }
    return static_cast<double>(sum) / 1e6;
}
TO_PAGE(press_sos) void press_sos(int down) { is_sos_down = down != 0; }
TO_PAGE(sos_down) int sos_down() { return is_sos_down; }
TO_PAGE(press_select) void press_select(int down) { is_select_down = down != 0; }
TO_PAGE(select_down) int select_down() { return is_select_down; }
// The teammate with this number holds the button.
TO_PAGE(call_of) void call_of(std::uint32_t number, int is_calling) {
    team_tracker::Team& mate = team->members.at(number - 2)->Team();
    is_calling != 0 ? mate.Call() : mate.EndCall();
}
TO_PAGE(micros) double micros() { return static_cast<double>(team->net.Now() - power_on_at); }
TO_PAGE(pulse_second) std::uint32_t pulse_second() {
    const std::uint64_t second = team->net.Now() / SimulatedTeam::kSecond;
    return walk->HasFix() && second * SimulatedTeam::kSecond >= power_on_at
               ? SimulatedClock::kStartOfWalk + static_cast<std::uint32_t>(second)
               : 0;
}
TO_PAGE(pulse_at) double pulse_at() {
    const std::uint64_t now = team->net.Now();
    return static_cast<double>(now - now % SimulatedTeam::kSecond - power_on_at);
}
TO_PAGE(team_flash_read) int team_flash_read(std::uint32_t offset, std::uint32_t size) {
    return size <= transfer.size() && team_flash->Read(offset, transfer.data(), size);
}
TO_PAGE(team_flash_write) int team_flash_write(std::uint32_t offset, std::uint32_t size) {
    return size <= transfer.size() && team_flash->Write(offset, transfer.data(), size);
}
TO_PAGE(team_flash_erase) int team_flash_erase(std::uint32_t offset) {
    return team_flash->EraseSector(offset);
}

TO_PAGE(transfer_address) std::uint8_t* transfer_address() { return transfer.data(); }

TO_PAGE(flash_size) std::uint32_t flash_size() { return flash->Size(); }
TO_PAGE(flash_read) int flash_read(std::uint32_t offset, std::uint32_t size) {
    return size <= transfer.size() && flash->Read(offset, transfer.data(), size);
}
TO_PAGE(flash_write) int flash_write(std::uint32_t offset, std::uint32_t size) {
    return Attempt([=] {
        return size <= transfer.size() && flash->Write(offset, transfer.data(), size);
    });
}
TO_PAGE(flash_erase) int flash_erase(std::uint32_t offset) {
    return Attempt([=] { return flash->EraseSector(offset); });
}
TO_PAGE(illegal_writes) std::uint32_t illegal_writes() { return flash->IllegalWrites(); }
TO_PAGE(cut_power_after) void cut_power_after(std::uint32_t steps) { flash->CutPowerAfter(steps); }
TO_PAGE(power_on) void power_on() {
    flash->RestorePower();
    walk->RestartGps();
    walk->Samples().clear();
    device_clock->PowerOn();
    power_on_at = team->net.Now();
    // A radio without power keeps nothing.
    device_kit::Message lost;
    team->net.Receive(0, lost);
}

TO_PAGE(advance_second) void advance_second() {
    walk->AdvanceSecond();
    team->net.Move(0, walk->TruePlace());
}
TO_PAGE(set_standing) void set_standing(int standing) { walk->SetStanding(standing != 0); }
TO_PAGE(set_lying) void set_lying(int lying) { walk->SetLying(lying != 0); }
TO_PAGE(set_running) void set_running(int running) {
    walk->SetSpeed(running != 0 ? SimulatedWalk::kRunningSpeed : SimulatedWalk::kUsualSpeed);
}
TO_PAGE(steer) void steer(double degrees) { walk->Steer(degrees); }
TO_PAGE(back_to_path) void back_to_path() { walk->BackToPath(); }
TO_PAGE(on_path) int on_path() { return walk->OnPath(); }
TO_PAGE(block_gps) void block_gps(int blocked) { walk->BlockGps(blocked != 0); }
TO_PAGE(jump_gps) void jump_gps(std::uint32_t seconds) { walk->JumpGps(seconds); }

// What the parts of the device measure.
TO_PAGE(gps_read) std::uint32_t gps_read() { return gps->Read(fix) ? fix.satellites : 0; }
TO_PAGE(gps_latitude) std::int32_t gps_latitude() { return fix.position.latitude; }
TO_PAGE(gps_longitude) std::int32_t gps_longitude() { return fix.position.longitude; }
TO_PAGE(motion_read) std::uint32_t motion_read(std::uint32_t max) {
    std::array<team_tracker::Acceleration, 80> samples;
    const std::size_t count =
        motion->Read(samples.data(), std::min<std::size_t>(max, samples.size()));
    static_assert(sizeof samples <= sizeof transfer);
    std::copy_n(reinterpret_cast<const std::uint8_t*>(samples.data()),
                count * sizeof(team_tracker::Acceleration), transfer.begin());
    return count;
}
TO_PAGE(compass_read) std::uint32_t compass_read() {
    std::uint16_t heading = 0;
    compass->Read(heading);
    return heading;
}
TO_PAGE(uptime) std::uint32_t uptime() { return device_clock->Uptime(); }
TO_PAGE(unix_time) std::uint32_t unix_time() {
    std::uint32_t seconds = 0;
    device_clock->Now(seconds);
    return seconds;
}

// What really happens, in metres on the map. The device never sees this.
TO_PAGE(true_east) double true_east() { return walk->TruePlace().east; }
TO_PAGE(true_north) double true_north() { return walk->TruePlace().north; }
TO_PAGE(true_direction) double true_direction() { return walk->TrueDirection(); }
TO_PAGE(true_steps) std::uint32_t true_steps() { return walk->TrueSteps(); }

// The invented map.
TO_PAGE(path_length) double path_length() { return walk->Way().Length(); }
TO_PAGE(path_east) double path_east(double distance) { return walk->Way().At(distance).east; }
TO_PAGE(path_north) double path_north(double distance) { return walk->Way().At(distance).north; }
TO_PAGE(wood_count) std::uint32_t wood_count() { return kWoods.size(); }
TO_PAGE(wood_east) double wood_east(std::uint32_t wood) { return kWoods.at(wood).middle.east; }
TO_PAGE(wood_north) double wood_north(std::uint32_t wood) { return kWoods.at(wood).middle.north; }
TO_PAGE(wood_radius) double wood_radius(std::uint32_t wood) { return kWoods.at(wood).radius; }
// Where a position of the device is on that map.
TO_PAGE(east_of) double east_of(std::int32_t latitude, std::int32_t longitude) {
    return ToPlace({latitude, longitude}).east;
}
TO_PAGE(north_of) double north_of(std::int32_t latitude, std::int32_t longitude) {
    return ToPlace({latitude, longitude}).north;
}

}  // extern "C"
