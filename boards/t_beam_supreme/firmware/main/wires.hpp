#pragma once

// The wires of the T-Beam Supreme, through the drivers of ESP-IDF. The pin numbers come from the
// maker's schematic and example programs.

#include <array>

#include "driver/gpio.h"
#include "driver/i2c_master.h"
#include "driver/spi_master.h"
#include "driver/uart.h"
#include <RadioLib.h>
#include "hal/ESP-IDF/EspHal.h"
#include "team_tracker/drivers/bus.hpp"

class ChipI2c : public team_tracker::I2cBus {
public:
    ChipI2c(i2c_port_num_t port, gpio_num_t data, gpio_num_t clock);
    bool Write(std::uint8_t address, const std::uint8_t* data, std::size_t size) override;
    bool Read(std::uint8_t address, std::uint8_t from, std::uint8_t* data,
              std::size_t size) override;

private:
    i2c_master_dev_handle_t To(std::uint8_t address);

    struct Chip {
        std::uint8_t address = 0;
        i2c_master_dev_handle_t handle = nullptr;
    };
    i2c_master_bus_handle_t bus_ = nullptr;
    std::array<Chip, 6> chips_{};
};

// The motion sensor shares its wires with the memory card, which is not used.
class MotionSpi : public team_tracker::SpiChip {
public:
    MotionSpi();
    bool Exchange(const std::uint8_t* out, std::uint8_t* in, std::size_t size) override;

private:
    spi_device_handle_t device_ = nullptr;
};

class RadioSpi : public EspHal {
public:
    RadioSpi();
    // RadioLib calls this while it waits for the chip, which takes microseconds.
    void yield() override;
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
    std::uint32_t taken_ = 0;
};

class UsbPort : public team_tracker::UsbLink {
public:
    UsbPort();
    std::size_t Read(std::uint8_t* data, std::size_t max) override;
    bool Write(const std::uint8_t* data, std::size_t size) override;
};

class ButtonPin : public team_tracker::InputPin {
public:
    explicit ButtonPin(gpio_num_t pin);
    bool IsHigh() override { return gpio_get_level(pin_) != 0; }

private:
    gpio_num_t pin_;
};
