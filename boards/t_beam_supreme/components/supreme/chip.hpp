#pragma once

// What both programs for this board need from the ESP32-S3: its clock, flash and hash.

#include "device_kit/flash_device.hpp"
#include "device_kit/hash.hpp"
#include "device_kit/radio.hpp"
#include "esp_partition.h"
#include "team_tracker/drivers/bus.hpp"

class ChipClock : public device_kit::Clock {
public:
    std::uint64_t NowMicros() override;
};

// Lets other tasks work meanwhile.
class ChipDelay : public team_tracker::Delay {
public:
    void WaitMs(std::uint32_t milliseconds) override;
};

// The part of the flash that partitions.csv sets apart for the walks, the routes and the team.
class DataPartition : public device_kit::FlashDevice {
public:
    DataPartition();
    std::size_t Size() const override { return partition_->size; }
    bool Read(std::size_t offset, std::uint8_t* data, std::size_t size) override;
    bool Write(std::size_t offset, const std::uint8_t* data, std::size_t size) override;
    bool EraseSector(std::size_t offset) override;

private:
    const esp_partition_t* partition_;
};

bool ChipSha256(const std::uint8_t* data, std::size_t size, device_kit::Digest& out);

// The number that Espressif gave this chip.
std::uint64_t ChipNumber();
