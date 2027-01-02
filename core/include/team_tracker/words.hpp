#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

#include "team_tracker/route.hpp"

namespace team_tracker {

// A short text for the screen, built up in parts. What does not fit is left out.
class Words {
public:
    static constexpr std::size_t kMost = 95;

    Words() = default;
    Words(const char* text) { Add(text); }  // NOLINT: so that a plain text can be shown too

    Words& Add(const char* text);
    Words& Add(char letter);
    Words& Number(std::uint32_t number);
    // "85m", "1.2km" or "12km": at most 5 letters below 1,000 km.
    Words& Metres(float metres);
    // "45s", "3m", "2h" or "4d": at most 3 letters below 100 days.
    Words& Age(std::uint32_t seconds);
    // "N", "NE" and so on.
    Words& Direction(float degrees);
    // Adds spaces up to this length, or cuts what is longer.
    Words& To(std::size_t length);
    // Spaces in front of what comes after `from`, so that the text ends at `length`.
    Words& EndAt(std::size_t from, std::size_t length);

    const char* Text() const { return letters_.data(); }
    std::size_t Length() const { return length_; }

private:
    std::array<char, kMost + 1> letters_{};
    std::size_t length_ = 0;
};

const char* NameOf(Turn turn);

// The screen has only the letters without accents. "Zoë" becomes "Zoe", and a letter from another
// alphabet a question mark.
Words Plain(const char* utf8);

}  // namespace team_tracker
