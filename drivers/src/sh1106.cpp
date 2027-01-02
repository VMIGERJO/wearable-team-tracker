#include "team_tracker/drivers/sh1106.hpp"

#include <algorithm>

namespace team_tracker {
namespace {

constexpr std::uint8_t kCommands = 0x00;  // what the bytes after this one are
constexpr std::uint8_t kDots = 0x40;
constexpr std::uint8_t kOff = 0xAE;
constexpr std::uint8_t kOn = 0xAF;
// The chip drives 132 columns, and the glass has the middle 128.
constexpr std::uint8_t kFirstColumn = 2;

}  // namespace

bool Sh1106::Command(const std::uint8_t* commands, std::size_t size) {
    std::array<std::uint8_t, 32> bytes{kCommands};
    if (size >= bytes.size()) {
        return false;
    }
    std::copy_n(commands, size, bytes.begin() + 1);
    return bus_.Write(address_, bytes.data(), size + 1);
}

bool Sh1106::Begin() {
    constexpr std::uint8_t kStart[] = {
        kOff,
        0xD5, 0x80,  // speed of the picture
        0xA8, 0x3F,  // 64 rows
        0xD3, 0x00,  // the first row at the top
        0x40,
        0xAD, 0x8B,  // makes its own high voltage
        0xA1, 0xC8,  // turned by half a circle, as the glass sits on the board
        0xDA, 0x12,  // how the rows are wired
        0x81, 0x80,  // brightness
        0xD9, 0x1F,
        0xDB, 0x40,
        0xA4, 0xA6,  // shows the memory, and a 1 is light
        0x32,        // 8 V for the dots
        kOn,
    };
    knows_shown_ = false;
    dots_ = {};
    return Command(kStart, sizeof kStart) && Refresh();
}

void Sh1106::SetDot(int x, int y, bool ink) {
    std::uint8_t& eight = dots_[static_cast<std::size_t>(y / 8)][static_cast<std::size_t>(x)];
    const auto bit = static_cast<std::uint8_t>(1U << static_cast<unsigned>(y % 8));
    eight = static_cast<std::uint8_t>(ink ? eight | bit : eight & ~bit);
}

bool Sh1106::Refresh() {
    for (std::size_t page = 0; page < kPages; ++page) {
        if (knows_shown_ && dots_[page] == shown_[page]) {
            continue;
        }
        const std::array<std::uint8_t, 3> place{static_cast<std::uint8_t>(0xB0U | page),
                                                kFirstColumn & 0xFU, 0x10U | kFirstColumn >> 4U};
        std::array<std::uint8_t, kWidth + 1> bytes{kDots};
        std::copy(dots_[page].begin(), dots_[page].end(), bytes.begin() + 1);
        if (!Command(place.data(), place.size()) ||
            !bus_.Write(address_, bytes.data(), bytes.size())) {
            knows_shown_ = false;
            return false;
        }
        shown_[page] = dots_[page];
    }
    knows_shown_ = true;
    return true;
}

void Sh1106::Switch(bool on) {
    const std::uint8_t command = on ? kOn : kOff;
    Command(&command, 1);
}

}  // namespace team_tracker
