#include "team_tracker/drivers/ssd1681.hpp"

#include <algorithm>

namespace team_tracker {
namespace {

enum Commands : std::uint8_t {
    kRows = 0x01,
    kSleep = 0x10,
    kDirection = 0x11,
    kRestart = 0x12,
    kThermometer = 0x18,
    kDraw = 0x20,
    kHowToDraw = 0x22,
    kDots = 0x24,
    kBorder = 0x3C,
    kColumnsFromTo = 0x44,
    kRowsFromTo = 0x45,
    kColumn = 0x4E,
    kRow = 0x4F,
};

}  // namespace

bool Ssd1681::Command(std::uint8_t command, const std::uint8_t* data, std::size_t size) {
    wires_.data.Set(false);
    bool is_sent = wires_.chip.Exchange(&command, nullptr, 1);
    if (size > 0) {
        wires_.data.Set(true);
        is_sent = is_sent && wires_.chip.Exchange(data, nullptr, size);
    }
    return is_sent;
}

// Out of sleep, which only the reset wire can do.
bool Ssd1681::Wake() {
    wires_.reset.Set(false);
    delay_.WaitMs(10);
    wires_.reset.Set(true);
    delay_.WaitMs(10);
    const auto is_ready = [this] {
        for (int i = 0; i < 20 && wires_.busy.IsHigh(); ++i) {
            delay_.WaitMs(5);
        }
        return !wires_.busy.IsHigh();
    };
    if (!is_ready() || !Command(kRestart) || !is_ready()) {
        return false;
    }
    constexpr std::uint8_t kLastRow = kHeight - 1;
    return Command(kRows, std::array<std::uint8_t, 3>{kLastRow, 0, 0}) &&
           Command(kDirection, std::array<std::uint8_t, 1>{0x01}) &&  // right, and then up
           Command(kColumnsFromTo, std::array<std::uint8_t, 2>{0, kLine - 1}) &&
           Command(kRowsFromTo, std::array<std::uint8_t, 4>{kLastRow, 0, 0, 0}) &&
           Command(kBorder, std::array<std::uint8_t, 1>{0x05}) &&
           Command(kThermometer, std::array<std::uint8_t, 1>{0x80}) &&  // its own one
           Command(kColumn, std::array<std::uint8_t, 1>{0}) &&
           Command(kRow, std::array<std::uint8_t, 2>{kLastRow, 0});
}

bool Ssd1681::Begin() {
    if (!Wake()) {
        return false;
    }
    // A chip that is not there leaves the wire low all the time.
    return Refresh() && wires_.busy.IsHigh();
}

void Ssd1681::SetDot(int x, int y, bool ink) {
    std::uint8_t& eight = dots_[static_cast<std::size_t>(y) * kLine + static_cast<std::size_t>(x / 8)];
    const auto bit = static_cast<std::uint8_t>(0x80U >> static_cast<unsigned>(x % 8));
    eight = static_cast<std::uint8_t>(ink ? eight | bit : eight & ~bit);
}

bool Ssd1681::Refresh() {
    if (!Wake()) {
        return false;
    }
    wires_.data.Set(false);
    const std::uint8_t command = kDots;
    if (!wires_.chip.Exchange(&command, nullptr, 1)) {
        return false;
    }
    wires_.data.Set(true);
    for (std::size_t from = 0; from < dots_.size(); from += kLine) {
        std::array<std::uint8_t, kLine> line{};
        for (std::size_t i = 0; i < kLine; ++i) {
            line[i] = static_cast<std::uint8_t>(~dots_[from + i]);  // for the chip, 1 is white
        }
        if (!wires_.chip.Exchange(line.data(), nullptr, line.size())) {
            return false;
        }
    }
    is_drawing_ = Command(kHowToDraw, std::array<std::uint8_t, 1>{0xF7}) && Command(kDraw);
    began_ = clock_.NowMicros();
    return is_drawing_;
}

bool Ssd1681::IsBusy() {
    if (!is_drawing_) {
        return false;
    }
    if (wires_.busy.IsHigh() && clock_.NowMicros() - began_ < kLongest) {
        return true;
    }
    is_drawing_ = false;
    if (!wires_.busy.IsHigh()) {
        Command(kSleep, std::array<std::uint8_t, 1>{0x01});
    }
    return false;
}

}  // namespace team_tracker
