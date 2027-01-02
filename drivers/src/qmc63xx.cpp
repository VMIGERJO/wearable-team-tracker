#include "team_tracker/drivers/qmc63xx.hpp"

#include <algorithm>
#include <array>

namespace team_tracker {
namespace {

enum Registers : std::uint8_t { kChip = 0x00, kField = 0x01, kStatus = 0x09, kControl1 = 0x0A, kControl2 = 0x0B };
constexpr std::uint8_t kQmc6310 = 0x80;
constexpr std::uint8_t kQmc6309 = 0x90;
constexpr std::uint8_t kReady = 1U << 0U;
constexpr std::uint8_t kTooStrong = 1U << 1U;

// The screen of this board answers at 0x3C or 0x3D, and one of the sensors at 0x3C too. So the
// address alone says nothing, and the number in register 0 decides.
constexpr std::array<std::uint8_t, 3> kAddresses{0x1C, 0x7C, 0x3C};

}  // namespace

bool Qmc63xx::Begin() {
    return std::any_of(kAddresses.begin(), kAddresses.end(),
                       [this](std::uint8_t address) { return BeginAt(address); });
}

bool Qmc63xx::BeginAt(std::uint8_t address) {
    std::uint8_t chip = 0;
    if (!bus_.Read(address, kChip, &chip, 1) || (chip != kQmc6310 && chip != kQmc6309)) {
        return false;
    }
    const auto write = [&](std::uint8_t to, std::uint8_t value) {
        const std::array<std::uint8_t, 2> bytes{to, value};
        return bus_.Write(address, bytes.data(), bytes.size());
    };
    if (!write(kControl2, 0x80)) {  // starts afresh
        return false;
    }
    delay_.WaitMs(5);
    // Both: up to 8 gauss, ten times a second, with the most averaging.
    bool is_set = write(kControl2, 0x00);
    if (chip == kQmc6310) {
        steps_per_gauss_ = 3750;
        is_set = is_set && write(kControl2, 2U << 2U) && write(kControl1, 1U);
    } else {
        steps_per_gauss_ = 4000;
        is_set = is_set && write(kControl2, 1U << 4U | 2U << 2U) && write(kControl1, 1U);
    }
    address_ = is_set ? address : std::uint8_t{0};
    return is_set;
}

bool Qmc63xx::Read(Magnetic& field) {
    std::uint8_t status = 0;
    std::array<std::uint8_t, 6> bytes{};
    if (address_ == 0 || !bus_.Read(address_, kStatus, &status, 1) || (status & kReady) == 0 ||
        !bus_.Read(address_, kField, bytes.data(), bytes.size()) || (status & kTooStrong) != 0) {
        return false;
    }
    std::int32_t hundredths[3]{};
    for (std::size_t i = 0; i < 3; ++i) {
        const auto raw = static_cast<std::int16_t>(bytes[2 * i] | bytes[2 * i + 1] << 8U);
        hundredths[i] = std::clamp<std::int32_t>(raw * 10'000 / steps_per_gauss_, -32'767, 32'767);
    }
    field = Turned<Magnetic>(mounting_, hundredths);
    return true;
}

}  // namespace team_tracker
