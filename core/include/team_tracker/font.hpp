#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

namespace team_tracker {

inline constexpr int kLetterWidth = 5;
inline constexpr int kLetterHeight = 7;
inline constexpr char kFirstLetter = ' ';
inline constexpr std::size_t kLetters = 95;

// Five columns from left to right, with the top dot in the lowest bit.
using Letter = std::array<std::uint8_t, kLetterWidth>;
extern const std::array<Letter, kLetters> kFont;

}  // namespace team_tracker
