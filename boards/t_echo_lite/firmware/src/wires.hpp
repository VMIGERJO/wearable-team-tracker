#pragma once

// The wires of the T-Echo Lite, through the drivers of Zephyr. A pin is numbered from 0 to 31 on port
// 0, and from 32 on port 1. The numbers come from the maker's example programs.

#include <RadioLib.h>
#include <zephyr/drivers/adc.h>
#include <zephyr/drivers/gpio.h>
#include <zephyr/drivers/spi.h>

#include "device_kit/flash_device.hpp"
#include "device_kit/hash.hpp"
#include "device_kit/radio.hpp"
#include "team_tracker/drivers/bus.hpp"

class ChipClock : public device_kit::Clock {
public:
    std::uint64_t NowMicros() override;
};

class ChipDelay : public team_tracker::Delay {
public:
    void WaitMs(std::uint32_t milliseconds) override;
};

class Output : public team_tracker::OutputPin {
public:
    Output(std::uint8_t pin, bool high);
    void Set(bool high) override;

private:
    std::uint8_t pin_;
};

class Input : public team_tracker::InputPin {
public:
    explicit Input(std::uint8_t pin, bool pulls_up = false);
    bool IsHigh() override;

private:
    std::uint8_t pin_;
};

class PaperSpi : public team_tracker::SpiChip {
public:
    bool Exchange(const std::uint8_t* out, std::uint8_t* in, std::size_t size) override;

private:
    Output select_{22, true};
};

class RadioSpi : public RadioLibHal {
public:
    RadioSpi();
    void pinMode(std::uint32_t pin, std::uint32_t mode) override;
    void digitalWrite(std::uint32_t pin, std::uint32_t value) override;
    std::uint32_t digitalRead(std::uint32_t pin) override;
    void attachInterrupt(std::uint32_t, void (*)(), std::uint32_t) override {}
    void detachInterrupt(std::uint32_t) override {}
    void delay(RadioLibTime_t milliseconds) override;
    void delayMicroseconds(RadioLibTime_t microseconds) override;
    RadioLibTime_t millis() override;
    RadioLibTime_t micros() override;
    long pulseIn(std::uint32_t, std::uint32_t, RadioLibTime_t) override { return 0; }
    std::int16_t spiBegin() override { return RADIOLIB_ERR_NONE; }
    void spiBeginTransaction() override {}
    std::int16_t spiTransfer(std::uint8_t* out, std::size_t size, std::uint8_t* in) override;
    void spiEndTransaction() override {}
    std::int16_t spiEnd() override { return RADIOLIB_ERR_NONE; }
};

// The pulse of GPS comes in on a pin of its own.
class GpsPort : public team_tracker::SerialPort {
public:
    GpsPort();
    std::size_t Read(std::uint8_t* data, std::size_t max) override;
    void Write(const std::uint8_t* data, std::size_t size) override;
    // The newest pulse. Returns false when it is the same one as last time.
    bool TakePulse(std::uint64_t& at);

private:
    Output power_{43, true};
    Output wake_{45, true};
    std::uint32_t taken_ = 0;
};

class UsbPort : public team_tracker::UsbLink {
public:
    UsbPort();
    std::size_t Read(std::uint8_t* data, std::size_t max) override;
    bool Write(const std::uint8_t* data, std::size_t size) override;
};

class Cell : public team_tracker::Battery {
public:
    Cell();
    bool ReadMillivolts(std::uint16_t& millivolts) override;

private:
    Output enable_{31, false};
    bool is_ready_ = false;
};

// The flash chip next to the processor.
class WalksFlash : public device_kit::FlashDevice {
public:
    std::size_t Size() const override;
    bool Read(std::size_t offset, std::uint8_t* data, std::size_t size) override;
    bool Write(std::size_t offset, const std::uint8_t* data, std::size_t size) override;
    bool EraseSector(std::size_t offset) override;
};

bool ChipSha256(const std::uint8_t* data, std::size_t size, device_kit::Digest& out);

// The number that Nordic gave this chip.
std::uint64_t ChipNumber();
