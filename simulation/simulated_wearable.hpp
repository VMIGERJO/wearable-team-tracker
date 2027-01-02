#pragma once

#include <memory>
#include <optional>

#include "simulated_flash.hpp"
#include "simulated_screen.hpp"
#include "simulated_team.hpp"
#include "simulated_walk.hpp"
#include "team_tracker/wearable.hpp"

// The complete device on simulated hardware, as radio 0 of a simulated team. What `broken` lists did
// not answer at power-on.
class SimulatedWearable {
public:
    struct Broken {
        bool gps = false;
        bool motion = false;
        bool magnetic = false;
    };

    // Adds its radio to the net. Make it before the members.
    SimulatedWearable(SimulatedTeam& team, const team_tracker::Parts& parts, int width, int height,
                      bool is_paper, device_kit::Sha256 sha256, const device_kit::Aes256Gcm& cipher,
                      std::uint32_t seed = 1);

    void PowerOn();
    void PowerOff() { device_.reset(); }
    team_tracker::Wearable& Device() { return *device_; }

    // Presses and lets go, while time goes on.
    void Press(team_tracker::Button button, double seconds);
    void Next() { Press(team_tracker::Button::kSelect, 0.2); }
    void Hold() { Press(team_tracker::Button::kSelect, 1); }
    void Close();  // the start page

    SimulatedWalk walk;
    SimulatedFlash flash;
    SimulatedScreen screen;
    SimulatedMagnetic magnetic{walk};
    NetRadio radio;
    Broken broken;
    bool select_down = false;
    bool sos_down = false;
    bool has_one_button = false;
    std::uint16_t millivolts = 3912;

private:
    class Parts;
    void Tick();

    SimulatedTeam& team_;
    team_tracker::Parts parts_;
    device_kit::Sha256 sha256_;
    device_kit::Aes256Gcm cipher_;
    std::uint64_t power_on_ = 0;
    std::shared_ptr<Parts> hardware_;
    std::unique_ptr<team_tracker::Wearable> device_;
};
