#pragma once

#include <optional>

#include "team_tracker/drivers/axp2101.hpp"
#include "team_tracker/drivers/bus.hpp"
#include "team_tracker/drivers/l76k.hpp"
#include "team_tracker/drivers/lora_radio.hpp"
#include "team_tracker/drivers/qmc63xx.hpp"
#include "team_tracker/drivers/qmi8658.hpp"
#include "team_tracker/drivers/sh1106.hpp"
#include "team_tracker/wearable.hpp"

// The chips of the LilyGO T-Beam Supreme, and which of them belong together. The wires come from
// outside: the real ones in firmware/, and simulated ones in emulator/ and in the tests.
class Supreme {
public:
    // The pins of the radio. It powers its clock with 1.8 V.
    static constexpr team_tracker::RadioWiring kRadio{10, 1, 5, 4, Voltage1V8};
    // How long it waits for the first sentence of the GPS receiver.
    static constexpr std::uint32_t kGpsStartsWithin = 2000;  // milliseconds
    static constexpr std::uint32_t kStep = 50;

    struct Wires {
        team_tracker::I2cBus& power;    // the power chip
        team_tracker::I2cBus& sensors;  // the screen and the magnetic sensor
        team_tracker::SpiChip& motion;
        team_tracker::SerialPort& gps;
        RadioLibHal& radio;
        device_kit::FlashDevice& flash;
        team_tracker::UsbLink& usb;
        team_tracker::InputPin& sos;  // low while the button is down
        device_kit::Clock& clock;
        team_tracker::Delay& delay;
    };

    explicit Supreme(const Wires& wires);

    // Starts everything, and tells the logic what did not answer (TT-16).
    void Begin(device_kit::Sha256 sha256, const device_kit::Aes256Gcm& cipher, std::uint64_t id);
    // Every 50 milliseconds.
    void Step();
    // The board calls this from the interrupt of the pulse.
    void OnPulse(std::uint64_t at) { gps_.OnPulse(at); }

    team_tracker::Wearable& Device() { return *device_; }
    const team_tracker::LoraRadio& Radio() const { return radio_; }
    const team_tracker::Qmi8658& Motion() const { return motion_; }

private:
    struct Found {
        bool power = false;
        bool magnetic = false;
        bool motion = false;
        bool gps = false;
        team_tracker::Sh1106* screen = nullptr;
        bool All() const { return power && magnetic && motion && gps && screen != nullptr; }
    };
    Found Start(bool restart);

    class TwoButtons : public team_tracker::Buttons {
    public:
        explicit TwoButtons(Supreme& board) : board_(board) {}
        bool IsDown(team_tracker::Button button) override {
            return button == team_tracker::Button::kSos ? !board_.wires_.sos.IsHigh()
                                                        : board_.select_is_down_;
        }

    private:
        Supreme& board_;
    };

    Wires wires_;
    team_tracker::Axp2101 power_;
    team_tracker::Qmc63xx magnetic_;
    team_tracker::Qmi8658 motion_;
    team_tracker::L76k gps_;
    team_tracker::LoraRadio radio_;
    team_tracker::Sh1106 screen_;
    team_tracker::Sh1106 other_screen_;
    TwoButtons buttons_{*this};
    bool has_power_chip_ = false;
    bool has_motion_ = false;
    bool select_is_down_ = false;
    std::optional<team_tracker::Wearable> device_;
};
