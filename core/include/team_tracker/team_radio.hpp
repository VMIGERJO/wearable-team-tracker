#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

#include "device_kit/lora.hpp"
#include "device_kit/radio.hpp"

namespace team_tracker {

// The European rules give each band its own share of the time. See docs/team.md.
enum class Band : std::uint8_t {
    kUsual,   // 868.0 to 868.6 MHz: 1%, at most 25 mW
    kStrong,  // 869.40 to 869.65 MHz: 10%, at most 500 mW
};
inline constexpr std::size_t kBands = 2;
inline constexpr std::array<std::uint32_t, kBands> kPermille{10, 100};

struct RadioSetting {
    std::uint32_t frequency_hz;
    Band band;
    std::int8_t power_dbm;
    device_kit::LoraSettings lora;
};

// From the least to the most reach. One step of the spreading factor gives about 2.6 dB.
inline constexpr std::uint8_t kUsualSetting = 0;
inline constexpr std::uint8_t kStrongSetting = 1;
inline constexpr std::uint8_t kFarSetting = 2;
inline constexpr std::uint8_t kSettings = 3;
// Not one that a team can choose. Everyone listens to it in the last second of each round.
inline constexpr std::uint8_t kRouteSetting = 3;

inline constexpr std::array<RadioSetting, kSettings + 1> kRadioSettings{{
    {868'300'000, Band::kUsual, 14, {9}},
    {869'525'000, Band::kStrong, 22, {9}},
    // A message of a higher factor than 10 takes longer than a turn.
    {869'525'000, Band::kStrong, 22, {10}},
    {869'525'000, Band::kStrong, 22, {7}},
}};

// How well a message arrived.
struct Signal {
    std::int16_t strength_dbm = 0;
    std::int8_t to_noise = 0;  // in quarters of a decibel. LoRa still works well below zero
};

// A radio that can change its settings.
class TeamRadio : public device_kit::Radio {
public:
    // For all messages from now on, in both directions. Returns false if the chip failed.
    virtual bool Use(const RadioSetting& setting) = 0;
    // Of the message that Receive gave last. Returns false if the chip can't tell.
    virtual bool ReadSignal(Signal& signal) = 0;
};

}  // namespace team_tracker
