#pragma once

#include <RadioLib.h>

#include "device_kit/radio.hpp"
#include "team_tracker/drivers/bus.hpp"
#include "team_tracker/team_radio.hpp"

namespace team_tracker {

// How the SX1262 is connected on a board. The numbers of the pins mean something only to the
// RadioLibHal of that board.
struct RadioWiring {
    std::uint32_t select;
    std::uint32_t interrupt;  // DIO1
    std::uint32_t reset;
    std::uint32_t busy;
    // With which the radio chip powers its precise clock.
    RadioLibTCXOVoltage_t clock_voltage;
    // Some modules want two wires from the processor that connect the antenna to the sender or to the
    // receiver. Otherwise the chip does it by itself, and both are RADIOLIB_NC.
    std::uint32_t receive_switch = RADIOLIB_NC;
    std::uint32_t send_switch = RADIOLIB_NC;
};

// The SX1262 through RadioLib. It listens all the time, and nothing here waits: a message takes up
// to 0.3 seconds on the air, and the buttons must go on.
class LoraRadio : public TeamRadio {
public:
    LoraRadio(RadioLibHal& hal, const RadioWiring& wiring, device_kit::Clock& clock);

    // Returns false when the chip is not there.
    bool Begin() { return Prepare(); }

    // Returns when the message is on its way. Until it is out, nothing else can be sent.
    bool Send(const device_kit::Message& message) override;
    // Does not wait, whatever `timeout_ms` says.
    bool Receive(device_kit::Message& message, std::uint32_t timeout_ms) override;
    // Returns false while a message is being sent. Call it again then.
    bool Use(const RadioSetting& setting) override;
    bool ReadSignal(Signal& signal) override;

    // How often it had to start the chip again.
    std::uint32_t Failures() const { return failures_; }

private:
    bool Prepare();
    bool Answers();
    bool Keep(std::int16_t status);
    void FinishSending();

    device_kit::Clock& clock_;
    RadioWiring wiring_;
    Module module_;
    SX1262 chip_;
    RadioSetting setting_ = kRadioSettings[kUsualSetting];
    bool is_ready_ = false;
    std::uint64_t tried_at_ = 0;
    bool has_tried_ = false;
    bool is_sending_ = false;
    std::uint64_t sent_at_ = 0;
    std::uint32_t airtime_ = 0;
    bool has_signal_ = false;
    Signal signal_;
    std::uint32_t failures_ = 0;
};

}  // namespace team_tracker
