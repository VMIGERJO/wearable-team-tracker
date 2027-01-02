#include "simulated_supreme.hpp"

#include <cstdlib>

using namespace team_tracker;

SimulatedSupreme::SimulatedSupreme(Ask ask, device_kit::Clock& clock, Delay& delay,
                                   device_kit::FlashDevice& flash)
    : BenchBoard(std::move(ask), clock, delay, Supreme::kRadio),
      magnetic_(false, clock),
      program_({power_bus_, sensor_bus_, motion_, gps_, radio_, flash, cable_, sos_, clock, delay_}) {
    power_bus_.chips[0x34] = &power_;
    sensor_bus_.chips[0x1C] = &magnetic_;
    sensor_bus_.chips[0x3C] = &screen_;
    magnetic_.field = [this] { return field_; };
    magnetic_.has_power = [this] { return power_.Gives(0); };
    screen_.has_power = [this] { return power_.Gives(0); };
    gps_.has_power = [this] { return power_.Gives(3); };
    on_pulse = [this](std::uint64_t at) { program_.OnPulse(at); };
}

void SimulatedSupreme::Break(const std::string& part) {
    if (part == "motion") {
        motion_.is_there = false;
    } else if (part == "magnet") {
        sensor_bus_.chips.erase(0x1C);
    } else if (part == "magnet-stuck") {
        const int before = power_.restarts;
        magnetic_.has_power = [this, before] { return power_.Gives(0) && power_.restarts > before; };
    } else if (part == "screen-at-3d") {
        // Some of these boards have a magnetic sensor at the usual address of the screen.
        sensor_bus_.chips = {{0x3C, &magnetic_}, {0x3D, &screen_}};
    } else if (part == "screen") {
        sensor_bus_.chips.erase(0x3C);
    } else if (part == "power") {
        power_bus_.chips.clear();
    } else {
        BenchBoard::Break(part);
    }
}

bool SimulatedSupreme::Apply(const std::vector<std::string>& words) {
    const auto number = [&words](std::size_t i) {
        return static_cast<std::int16_t>(std::strtol(words.at(i).c_str(), nullptr, 10));
    };
    const bool was_down = select_is_down_;
    if (words[0] == "move") {
        if (power_.Gives(1)) {
            motion_.Move({number(1), number(2), number(3)});
        }
    } else if (words[0] == "field") {
        field_ = {number(1), number(2), number(3)};
    } else if (words[0] == "battery") {
        power_.SetBattery(static_cast<std::uint16_t>(number(1)));
    } else if (!BenchBoard::Apply(words)) {
        return false;
    }
    sos_.is_high = !sos_is_down_;
    if (select_is_down_ != was_down) {
        power_.Press(select_is_down_);
    }
    return true;
}

bool SimulatedSupreme::HasNewPicture() {
    const bool is_new = screen_.bytes_received != shown_bytes_;
    shown_bytes_ = screen_.bytes_received;
    return is_new;
}
