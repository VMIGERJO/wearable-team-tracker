#include "simulated_echo_lite.hpp"

#include <cstdlib>

using namespace team_tracker;

SimulatedEchoLite::SimulatedEchoLite(Ask ask, device_kit::Clock& clock, Delay& delay,
                                     device_kit::FlashDevice& flash)
    : BenchBoard(std::move(ask), clock, delay, EchoLite::kRadio),
      paper_(clock),
      program_({{paper_, paper_.DataPin(), paper_.ResetPin(), paper_.BusyPin()},
                gps_, radio_, flash, cable_, button_, battery_, clock, delay_}) {
    on_pulse = [this](std::uint64_t at) { program_.OnPulse(at); };
}

void SimulatedEchoLite::Break(const std::string& part) {
    if (part == "screen") {
        paper_.is_there = false;
    } else {
        BenchBoard::Break(part);
    }
}

bool SimulatedEchoLite::Apply(const std::vector<std::string>& words) {
    if (words[0] == "battery") {
        battery_.now = static_cast<std::uint16_t>(std::strtol(words.at(1).c_str(), nullptr, 10));
    } else if (words[0] != "move" && words[0] != "field" && !BenchBoard::Apply(words)) {
        // This board has no sensor for the two that are left out.
        return false;
    }
    button_.is_high = !sos_is_down_ && !select_is_down_;
    return true;
}

bool SimulatedEchoLite::HasNewPicture() {
    const bool is_new = paper_.pictures != shown_;
    shown_ = paper_.pictures;
    return is_new;
}
