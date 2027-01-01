#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

#include "device_kit/radio_keys.hpp"
#include "team_tracker/safe_store.hpp"
#include "team_tracker/team_memory.hpp"

namespace team_tracker {

inline constexpr std::size_t kMostNameBytes = 12;
// Ends with a zero.
using Name = std::array<char, kMostNameBytes + 1>;

// Who is in the team. All devices of a team get the same names in the same order, and the same key.
struct TeamSetup {
    std::uint8_t own = 0;    // the number of this device, from 1
    std::uint8_t count = 0;  // 0 without a team
    std::array<Name, kMostMembers> names{};
};

inline constexpr std::size_t kMostSetupBytes =
    2 + sizeof(device_kit::RadioKey) + kMostMembers * (1 + kMostNameBytes);

// Reads what comes over USB: the own number, the key, how many names, and for each its size and
// its text in UTF-8. Returns false when something is wrong with it.
bool ReadSetup(const std::uint8_t* data, std::size_t size, TeamSetup& setup,
               device_kit::RadioKey& key);

// Stores the names with the id of the key that they belong to. The key itself is in RadioKeys.
bool StoreSetup(SafeStore& store, const TeamSetup& setup, std::uint32_t key_id);
// Returns false when there are none, or when they belong to another key.
bool LoadSetup(SafeStore& store, std::uint32_t key_id, TeamSetup& setup);

}  // namespace team_tracker
