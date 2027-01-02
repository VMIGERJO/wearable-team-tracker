#pragma once

#include <array>

#include "team_tracker/drivers/bus.hpp"

namespace team_tracker {

// The QMI8658 motion sensor. It measures up to 16 g, because the steps of a runner go beyond 8 g and
// would be cut off. It can't give 50 samples a second, so it runs at 125, which its own filter keeps
// below 17 Hz, and five of those make two.
class Qmi8658 : public MotionSensor {
public:
    Qmi8658(SpiChip& chip, Delay& delay, const Mounting& mounting)
        : chip_(chip), delay_(delay), mounting_(mounting) {}

    bool Begin();
    // Takes the samples out of the chip, which keeps one second of them. Call at least three times a
    // second.
    void Poll();
    std::size_t Read(Acceleration* samples, std::size_t max) override;

    // Samples that were lost because nobody called in time.
    std::uint32_t Overflows() const { return overflows_; }

private:
    static constexpr std::size_t kKept = 4 * kSamplesPerSecond;
    static constexpr std::size_t kMostInChip = 128;

    bool ReadRegisters(std::uint8_t from, std::uint8_t* data, std::size_t size);
    bool Write(std::uint8_t to, std::uint8_t value);
    bool Ask(std::uint8_t command);
    void Take(const std::int16_t (&raw)[3]);

    SpiChip& chip_;
    Delay& delay_;
    Mounting mounting_;
    std::array<Acceleration, kKept> kept_{};
    std::size_t first_ = 0;
    std::size_t count_ = 0;
    std::int32_t sums_[3]{};
    int halves_ = 0;  // of a sample of the chip that are in the sums
    std::uint32_t overflows_ = 0;
};

}  // namespace team_tracker
