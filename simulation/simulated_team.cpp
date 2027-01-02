#include "simulated_team.hpp"

#include "team_tracker/magnetic_north.hpp"

using namespace team_tracker;

std::vector<std::uint8_t> SetupMessage(std::uint8_t own, const device_kit::RadioKey& key,
                                       const std::vector<std::string>& names) {
    std::vector<std::uint8_t> bytes{own};
    bytes.insert(bytes.end(), key.begin(), key.end());
    bytes.push_back(static_cast<std::uint8_t>(names.size()));
    for (const std::string& name : names) {
        bytes.push_back(static_cast<std::uint8_t>(name.size()));
        bytes.insert(bytes.end(), name.begin(), name.end());
    }
    return bytes;
}

std::uint64_t SimulatedMember::Crystal::At(std::uint64_t moment) const {
    const auto passed = static_cast<double>(moment - member_.power_on_);
    return static_cast<std::uint64_t>(passed * (1 + member_.crystal_error));
}

// At the last whole second. The walk and the net start together.
bool SimulatedMember::GpsPulse::Read(Pulse& pulse) {
    const std::uint64_t second = member_.net_.Now() / SimulatedTeam::kSecond;
    const std::uint64_t moment = second * SimulatedTeam::kSecond;
    if (!member_.walk.HasFix() || moment < member_.power_on_) {
        return false;
    }
    pulse.at = member_.crystal_.At(moment);
    pulse.unix_seconds = SimulatedClock::kStartOfWalk + static_cast<std::uint32_t>(second);
    return true;
}

SimulatedMember::SimulatedMember(SimulatedNet& net, std::size_t number, std::uint32_t seed,
                                 const Parts& parts, device_kit::Sha256 sha256,
                                 const device_kit::Aes256Gcm& cipher)
    : walk(seed),
      radio(net, number),
      keys(2 * device_kit::kSectorSize, seed + 1),
      memory(2 * device_kit::kSectorSize, seed + 2),
      setup(2 * device_kit::kSectorSize, seed + 3),
      net_(net),
      radio_number_(number),
      parts_(parts),
      sha256_(sha256),
      cipher_(cipher),
      device_id_(0x7A000001 + number),
      magnetic_north_(MagneticNorth(kMapCorner, SimulatedClock::kStartOfWalk)) {}

bool SimulatedMember::SwitchOn() {
    team_.reset();
    keys.RestorePower();
    memory.RestorePower();
    setup.RestorePower();
    walk.RestartGps();
    walk.Samples().clear();
    jumps_ = {};
    steps_ = {};
    reckoning_ = {};
    power_on_ = net_.Now();
    TeamDevices devices{crystal_, radio, keys, memory, setup};
    devices.pulse = parts_.gps ? &pulse_ : nullptr;
    devices.buttons = parts_.sos_button ? &buttons_ : nullptr;
    devices.heard = heard;
    team_ = std::make_unique<team_tracker::Team>(devices, sha256_, cipher_, device_id_);
    return team_->Boot();
}

void SimulatedMember::Second() {
    walk.AdvanceSecond();
    net_.Move(radio_number_, walk.TruePlace());
    if (!team_) {
        return;
    }
    TrackPoint here;
    if (!parts_.gps) {
        // A board without GPS stays where it is, and was told where that is.
        here.has_position = true;
        here.position = ToPosition(walk.TruePlace());
    } else if (walk.HasFix()) {
        const Position position = ToPosition(walk.GpsPlace());
        if (jumps_.Accept(position, static_cast<std::uint32_t>(crystal_.NowMicros() /
                                                               SimulatedTeam::kSecond))) {
            here.has_position = true;
            here.position = position;
        }
    }
    const std::uint32_t steps_before = steps_.Steps();
    if (parts_.motion_sensor) {
        for (const Acceleration& sample : walk.Samples()) {
            steps_.Add(&sample, 1);
        }
    }
    walk.Samples().clear();
    if (FunctionsOf(parts_).continue_without_gps) {
        const float direction = static_cast<float>(walk.CompassDirection()) + magnetic_north_;
        reckoning_.Walk(steps_.Steps() - steps_before, steps_.Cadence(), &direction);
        reckoning_.Gps(here.has_position ? &here.position : nullptr);
        if (!here.has_position && reckoning_.Get(here.position, here.radius)) {
            here.has_position = true;
            here.is_estimated = true;
        }
    }
    team_->Here(here, steps_.Steps());
}

void SimulatedMember::Poll() {
    if (team_) {
        team_->Poll();
    }
}

void SimulatedTeam::Tick() {
    net.Advance(kTick);
    const bool is_second = net.Now() % kSecond == 0;
    for (const auto& member : members) {
        if (is_second) {
            member->Second();
        }
        member->Poll();
    }
    if (on_tick) {
        on_tick();
    }
}

void SimulatedTeam::Advance(double seconds) {
    for (auto ticks = static_cast<std::uint64_t>(seconds * kSecond) / kTick; ticks > 0; --ticks) {
        Tick();
    }
}
