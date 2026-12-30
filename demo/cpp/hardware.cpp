// The simulated hardware of the demo: the same walk and flash as in the tests.
#include <algorithm>
#include <array>
#include <optional>

#include "simulated_flash.hpp"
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
}

TO_PAGE(advance_second) void advance_second() { walk->AdvanceSecond(); }
TO_PAGE(set_standing) void set_standing(int standing) { walk->SetStanding(standing != 0); }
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
