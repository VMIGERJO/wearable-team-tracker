#include "team_tracker/drivers/axp2101.hpp"

#include <array>

namespace team_tracker {
namespace {

constexpr std::uint8_t kAddress = 0x34;
constexpr std::uint8_t kStatus = 0x00;
constexpr std::uint8_t kHasBattery = 1U << 3U;
constexpr std::uint8_t kChip = 0x03;
constexpr std::uint8_t kChipId = 0x4A;
constexpr std::uint8_t kMeasure = 0x30;
constexpr std::uint8_t kBatteryVolts = 0x34;
constexpr std::uint8_t kNotesOn = 0x41;  // the second of three registers, with the button
constexpr std::uint8_t kNotes = 0x49;
constexpr std::uint8_t kCameUp = 1U << 0U;
constexpr std::uint8_t kWentDown = 1U << 1U;
constexpr std::uint8_t kChargeCurrent = 0x62;
constexpr std::uint8_t k500Milliampere = 11;
constexpr std::uint8_t kChargeVoltage = 0x64;
constexpr std::uint8_t k4Volt2 = 3;
constexpr std::uint8_t kSwitches = 0x90;
constexpr std::uint8_t kVoltages = 0x92;  // one register for each rail
constexpr std::uint8_t k3Volt3 = (3300 - 500) / 100;
constexpr std::uint8_t kRails = 6;
constexpr std::uint8_t kAllRails = (1U << kRails) - 1U;

}  // namespace

bool Axp2101::Write(std::uint8_t from, std::uint8_t value) {
    const std::array<std::uint8_t, 2> bytes{from, value};
    return bus_.Write(kAddress, bytes.data(), bytes.size());
}

bool Axp2101::Change(std::uint8_t from, std::uint8_t mask, std::uint8_t value) {
    std::uint8_t now = 0;
    return bus_.Read(kAddress, from, &now, 1) &&
           Write(from, static_cast<std::uint8_t>((now & ~mask) | value));
}

bool Axp2101::Begin(std::uint8_t rails, bool restart) {
    std::uint8_t chip = 0;
    if (!bus_.Read(kAddress, kChip, &chip, 1) || chip != kChipId) {
        return false;
    }
    if (restart) {
        if (!Change(kSwitches, kAllRails, 0)) {
            return false;
        }
        delay_.WaitMs(250);
    }
    for (std::uint8_t rail = 0; rail < kRails; ++rail) {
        if ((rails & 1U << rail) != 0 &&
            !Write(static_cast<std::uint8_t>(kVoltages + rail), k3Volt3)) {
            return false;
        }
    }
    const bool is_on = Change(kSwitches, kAllRails, rails);
    delay_.WaitMs(50);  // until the chips behind them have started
    return is_on && Change(kMeasure, 1, 1) && Change(kChargeCurrent, 0x1F, k500Milliampere) &&
           Change(kChargeVoltage, 0x07, k4Volt2) &&
           Change(kNotesOn, kCameUp | kWentDown, kCameUp | kWentDown) &&
           Write(kNotes, kCameUp | kWentDown);
}

bool Axp2101::ReadMillivolts(std::uint16_t& millivolts) {
    std::uint8_t status = 0;
    std::array<std::uint8_t, 2> volts{};
    if (!bus_.Read(kAddress, kStatus, &status, 1) || (status & kHasBattery) == 0 ||
        !bus_.Read(kAddress, kBatteryVolts, volts.data(), volts.size())) {
        return false;
    }
    millivolts = static_cast<std::uint16_t>((volts[0] & 0x1FU) << 8U | volts[1]);
    return true;
}

bool Axp2101::IsButtonDown() {
    std::uint8_t notes = 0;
    if (!bus_.Read(kAddress, kNotes, &notes, 1)) {
        is_down_ = false;  // without the chip, nobody can let go of it
        return false;
    }
    notes &= kCameUp | kWentDown;
    if (notes == 0) {
        return is_down_;
    }
    Write(kNotes, notes);
    const bool was_down = is_down_;
    // Both since the last call: down and up again, or up and down again.
    is_down_ = notes == kWentDown || (notes == (kCameUp | kWentDown) && was_down);
    return is_down_ || (notes & kWentDown) != 0;
}

}  // namespace team_tracker
