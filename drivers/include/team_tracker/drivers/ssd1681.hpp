#pragma once

#include <array>

#include "device_kit/radio.hpp"
#include "team_tracker/drivers/bus.hpp"

namespace team_tracker {

// The SSD1681 behind an e-paper screen of 176 by 192 dots (GDEM0122T61). This glass can only draw a
// whole picture, which takes about two seconds and flashes. In between the chip sleeps, and the
// picture stays.
class Ssd1681 : public Screen {
public:
    struct Wires {
        SpiChip& chip;
        OutputPin& data;   // high for dots and settings, low for a command
        OutputPin& reset;  // low resets
        InputPin& busy;    // high while it draws
    };
    // Longer than this is not drawing. The chip or a wire is broken.
    static constexpr std::uint64_t kLongest = 10'000'000;

    Ssd1681(const Wires& wires, Delay& delay, device_kit::Clock& clock)
        : wires_(wires), delay_(delay), clock_(clock) {}

    // Returns false when the chip does not react.
    bool Begin();

    int Width() const override { return kWidth; }
    int Height() const override { return kHeight; }
    void SetDot(int x, int y, bool ink) override;
    bool Refresh() override;
    bool IsBusy() override;
    bool IsPaper() const override { return true; }
    void Switch(bool) override {}

private:
    static constexpr int kWidth = 176;
    static constexpr int kHeight = 192;
    static constexpr std::size_t kLine = kWidth / 8;

    bool Wake();
    bool Command(std::uint8_t command, const std::uint8_t* data = nullptr, std::size_t size = 0);
    template <std::size_t Size>
    bool Command(std::uint8_t command, const std::array<std::uint8_t, Size>& data) {
        return Command(command, data.data(), Size);
    }

    Wires wires_;
    Delay& delay_;
    device_kit::Clock& clock_;
    bool is_drawing_ = false;
    std::uint64_t began_ = 0;
    std::array<std::uint8_t, kLine * kHeight> dots_{};  // 1 is ink
};

}  // namespace team_tracker
