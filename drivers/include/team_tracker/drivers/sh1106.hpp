#pragma once

#include <array>

#include "team_tracker/drivers/bus.hpp"

namespace team_tracker {

// The SH1106 behind an OLED screen of 128 by 64 dots. Dots are kept here, and Refresh sends only the
// rows of letters in which something changed, which takes 3 ms for each at 400 kHz.
class Sh1106 : public Screen {
public:
    Sh1106(I2cBus& bus, std::uint8_t address) : bus_(bus), address_(address) {}

    bool Begin();

    int Width() const override { return kWidth; }
    int Height() const override { return kHeight; }
    void SetDot(int x, int y, bool ink) override;
    bool Refresh() override;
    bool IsBusy() override { return false; }
    bool IsPaper() const override { return false; }
    void Switch(bool on) override;

private:
    static constexpr int kWidth = 128;
    static constexpr int kHeight = 64;
    static constexpr std::size_t kPages = 8;
    using Page = std::array<std::uint8_t, kWidth>;

    bool Command(const std::uint8_t* commands, std::size_t size);

    I2cBus& bus_;
    std::uint8_t address_;
    std::array<Page, kPages> dots_{};
    std::array<Page, kPages> shown_{};
    bool knows_shown_ = false;  // after power-on the chip shows noise
};

}  // namespace team_tracker
