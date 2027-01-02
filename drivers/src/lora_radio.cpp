#include "team_tracker/drivers/lora_radio.hpp"

#include <algorithm>
#include <array>
#include <cmath>

namespace team_tracker {
namespace {

// A chip that failed is tried again after this, and not at every call.
constexpr std::uint64_t kRest = 2'000'000;
// For starting to send, and for the chip's own clock that runs a little differently.
constexpr std::uint64_t kSlack = 50'000;

}  // namespace

LoraRadio::LoraRadio(RadioLibHal& hal, const RadioWiring& wiring, device_kit::Clock& clock)
    : clock_(clock),
      wiring_(wiring),
      module_(&hal, wiring.select, wiring.interrupt, wiring.reset, wiring.busy),
      chip_(&module_) {
    chip_.tcxoVoltage = wiring.clock_voltage;
}

bool LoraRadio::Keep(std::int16_t status) {
    if (status != RADIOLIB_ERR_NONE) {
        is_ready_ = false;
        ++failures_;
    }
    return status == RADIOLIB_ERR_NONE;
}

// RadioLib looks for a chip for ten seconds, and the buttons would be dead all that time. So this asks
// for the name of the chip first, which takes a few milliseconds.
bool LoraRadio::Answers() {
    RadioLibHal& hal = *module_.hal;
    module_.init();
    hal.pinMode(wiring_.busy, hal.GpioModeInput);
    hal.pinMode(wiring_.reset, hal.GpioModeOutput);
    hal.digitalWrite(wiring_.reset, hal.GpioLevelLow);
    hal.delay(1);
    hal.digitalWrite(wiring_.reset, hal.GpioLevelHigh);
    for (int i = 0; i < 20 && hal.digitalRead(wiring_.busy) != 0; ++i) {
        hal.delay(1);
    }
    std::array<std::uint8_t, 4 + 6> out{RADIOLIB_SX126X_CMD_READ_REGISTER,
                                        RADIOLIB_SX126X_REG_VERSION_STRING >> 8U,
                                        RADIOLIB_SX126X_REG_VERSION_STRING & 0xFFU};
    std::array<std::uint8_t, out.size()> in{};
    hal.spiBeginTransaction();
    hal.digitalWrite(wiring_.select, hal.GpioLevelLow);
    hal.spiTransfer(out.data(), out.size(), in.data());
    hal.digitalWrite(wiring_.select, hal.GpioLevelHigh);
    hal.spiEndTransaction();
    constexpr char kName[] = "SX1261";  // the SX1262 calls itself that too
    return std::equal(in.begin() + 4, in.end(), kName);
}

bool LoraRadio::Prepare() {
    const std::uint64_t now = clock_.NowMicros();
    if (is_ready_ || (has_tried_ && now - tried_at_ < kRest)) {
        return is_ready_;
    }
    has_tried_ = true;
    tried_at_ = now;
    is_sending_ = false;
    ConfigLoRa_t config;
    config.frequency = setting_.frequency_hz;
    config.bandwidth = setting_.lora.bandwidth_hz;
    config.spreadingFactor = setting_.lora.spreading_factor;
    config.codingRate = setting_.lora.coding_rate;
    config.preambleLength = setting_.lora.preamble_symbols;
    config.power = setting_.power_dbm;
    is_ready_ = true;
    if (!Answers()) {
        return Keep(RADIOLIB_ERR_CHIP_NOT_FOUND);
    }
    if (!Keep(chip_.begin(config))) {
        return false;
    }
    if (wiring_.send_switch != RADIOLIB_NC) {
        chip_.setRfSwitchPins(wiring_.receive_switch, wiring_.send_switch);
    }
    return Keep(chip_.startReceive());
}

bool LoraRadio::Use(const RadioSetting& setting) {
    FinishSending();
    if (is_sending_) {
        return false;
    }
    setting_ = setting;
    if (!is_ready_) {
        return Prepare();
    }
    return Keep(chip_.standby()) &&
           Keep(chip_.setFrequency(setting.frequency_hz)) &&
           Keep(chip_.setSpreadingFactor(setting.lora.spreading_factor)) &&
           Keep(chip_.setOutputPower(setting.power_dbm)) && Keep(chip_.startReceive());
}

bool LoraRadio::Send(const device_kit::Message& message) {
    FinishSending();
    if (is_sending_ || !Prepare()) {
        return false;
    }
    if (!Keep(chip_.startTransmit(message.bytes.data(), message.size))) {
        return false;
    }
    is_sending_ = true;
    sent_at_ = clock_.NowMicros();
    airtime_ = device_kit::AirtimeMicros(setting_.lora, message.size);
    return true;
}

void LoraRadio::FinishSending() {
    if (!is_sending_) {
        return;
    }
    if (module_.hal->digitalRead(wiring_.interrupt) != 0) {
        is_sending_ = false;
        if (Keep(chip_.finishTransmit())) {
            Keep(chip_.startReceive());
        }
    } else if (clock_.NowMicros() - sent_at_ > airtime_ + kSlack) {
        is_sending_ = false;
        Keep(RADIOLIB_ERR_TX_TIMEOUT);
    }
}

bool LoraRadio::Receive(device_kit::Message& message, std::uint32_t) {
    FinishSending();
    if (is_sending_ || !Prepare() || module_.hal->digitalRead(wiring_.interrupt) == 0) {
        return false;
    }
    const std::size_t size = chip_.getPacketLength();
    const std::int16_t status = chip_.readData(message.bytes.data(), message.bytes.size());
    has_signal_ = status == RADIOLIB_ERR_NONE;
    if (has_signal_) {
        message.size = std::min(size, message.bytes.size());
        signal_.strength_dbm = static_cast<std::int16_t>(std::lround(chip_.getRSSI()));
        signal_.to_noise = static_cast<std::int8_t>(
            std::lround(std::clamp(chip_.getSNR() * 4.0F, -128.0F, 127.0F)));
    }
    // A damaged message is normal. Anything else is a problem with the chip.
    if (status == RADIOLIB_ERR_NONE || status == RADIOLIB_ERR_CRC_MISMATCH ||
        status == RADIOLIB_ERR_LORA_HEADER_DAMAGED) {
        Keep(chip_.startReceive());
    } else {
        Keep(status);
    }
    return has_signal_ && message.size > 0;
}

bool LoraRadio::ReadSignal(Signal& signal) {
    signal = signal_;
    return has_signal_;
}

}  // namespace team_tracker
