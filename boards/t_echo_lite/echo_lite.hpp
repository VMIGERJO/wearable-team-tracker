#pragma once

#include <optional>

#include "team_tracker/drivers/bus.hpp"
#include "team_tracker/drivers/l76k.hpp"
#include "team_tracker/drivers/lora_radio.hpp"
#include "team_tracker/drivers/ssd1681.hpp"
#include "team_tracker/wearable.hpp"

// The chips of the LilyGO T-Echo Lite. The wires come from outside: the real ones in firmware/, and
// simulated ones in the tests.
class EchoLite {
public:
    // The pins of the radio, from 32 on for port 1. It powers its clock with 3.0 V, and the processor
    // connects the antenna.
    static constexpr team_tracker::RadioWiring kRadio{11, 40, 7, 14, Voltage3V0, 33, 27};
    static constexpr std::uint32_t kGpsStartsWithin = 2000;  // milliseconds
    static constexpr std::uint32_t kStep = 50;

    struct Wires {
        team_tracker::Ssd1681::Wires paper;
        team_tracker::SerialPort& gps;
        RadioLibHal& radio;
        device_kit::FlashDevice& flash;
        team_tracker::UsbLink& usb;
        team_tracker::InputPin& button;  // low while it is down
        team_tracker::Battery& battery;
        device_kit::Clock& clock;
        team_tracker::Delay& delay;
    };

    explicit EchoLite(const Wires& wires);

    // Starts everything, and tells the logic what did not answer (TT-16).
    void Begin(device_kit::Sha256 sha256, const device_kit::Aes256Gcm& cipher, std::uint64_t id);
    // Every 50 milliseconds.
    void Step();
    // The board calls this from the interrupt of the pulse.
    void OnPulse(std::uint64_t at) { gps_.OnPulse(at); }

    team_tracker::Wearable& Device() { return *device_; }

private:
    // The same one for both.
    class OneButton : public team_tracker::Buttons {
    public:
        explicit OneButton(team_tracker::InputPin& pin) : pin_(pin) {}
        bool IsDown(team_tracker::Button) override { return !pin_.IsHigh(); }

    private:
        team_tracker::InputPin& pin_;
    };

    Wires wires_;
    team_tracker::Ssd1681 screen_;
    team_tracker::L76k gps_;
    team_tracker::LoraRadio radio_;
    OneButton button_;
    std::optional<team_tracker::Wearable> device_;
};
