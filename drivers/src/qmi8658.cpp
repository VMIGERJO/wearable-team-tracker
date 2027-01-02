#include "team_tracker/drivers/qmi8658.hpp"

#include <algorithm>

namespace team_tracker {
namespace {

enum Registers : std::uint8_t {
    kWhoAmI = 0x00,
    kControl1 = 0x02,
    kControl2 = 0x03,
    kControl5 = 0x06,
    kControl7 = 0x08,
    kControl9 = 0x0A,
    kFifoMode = 0x14,
    kFifoCount = 0x15,  // and the status behind it
    kFifoData = 0x17,
    kAnswer = 0x2D,
    kResetDone = 0x4D,
    kReset = 0x60,
};
constexpr std::uint8_t kRead = 0x80;
constexpr std::uint8_t kChip = 0x05;
constexpr std::uint8_t kNextByItself = 1U << 6U;  // one register after the other
constexpr std::uint8_t k16g125Hz = 3U << 4U | 6U;
constexpr std::uint8_t kFilter = 3U << 1U | 1U;  // 13% of the rate
constexpr std::uint8_t kKeep128Newest = 3U << 2U | 2U;
constexpr std::uint8_t kEmptyFifo = 0x04;
constexpr std::uint8_t kAskFifo = 0x05;
constexpr std::uint8_t kOverflow = 1U << 5U;
constexpr std::uint8_t kDone = 1U << 7U;
constexpr int kTries = 20;
constexpr std::size_t kSampleBytes = 6;

}  // namespace

bool Qmi8658::ReadRegisters(std::uint8_t from, std::uint8_t* data, std::size_t size) {
    std::array<std::uint8_t, 1 + 16 * kSampleBytes> out{};
    std::array<std::uint8_t, out.size()> in{};
    out[0] = from | kRead;
    if (size >= out.size() || !chip_.Exchange(out.data(), in.data(), size + 1)) {
        return false;
    }
    std::copy_n(in.begin() + 1, size, data);
    return true;
}

bool Qmi8658::Write(std::uint8_t to, std::uint8_t value) {
    const std::array<std::uint8_t, 2> bytes{to, value};
    return chip_.Exchange(bytes.data(), nullptr, bytes.size());
}

// The chip says when it has carried out a command, and wants to hear that this was seen.
bool Qmi8658::Ask(std::uint8_t command) {
    const auto wait_for = [this](std::uint8_t wanted) {
        for (int i = 0; i < kTries; ++i) {
            std::uint8_t answer = 0;
            if (!ReadRegisters(kAnswer, &answer, 1)) {
                return false;
            }
            if ((answer & kDone) == wanted) {
                return true;
            }
            delay_.WaitMs(1);
        }
        return false;
    };
    return Write(kControl9, command) && wait_for(kDone) && Write(kControl9, 0) && wait_for(0);
}

bool Qmi8658::Begin() {
    std::uint8_t done = 0;
    std::uint8_t chip = 0;
    Write(kReset, 0xB0);
    delay_.WaitMs(20);
    return ReadRegisters(kResetDone, &done, 1) && done == 0x80 && Write(kControl1, kNextByItself) &&
           ReadRegisters(kWhoAmI, &chip, 1) && chip == kChip && Write(kControl2, k16g125Hz) &&
           Write(kControl5, kFilter) && Ask(kEmptyFifo) && Write(kFifoMode, kKeep128Newest) &&
           Write(kControl7, 1);
}

void Qmi8658::Poll() {
    std::array<std::uint8_t, 2> count{};
    if (!ReadRegisters(kFifoCount, count.data(), count.size())) {
        return;
    }
    // Counted in pairs of bytes.
    const std::size_t bytes = 2 * (std::size_t{count[1] & 3U} << 8U | count[0]);
    std::size_t samples = std::min(bytes / kSampleBytes, kMostInChip);
    if (samples == 0) {
        return;
    }
    overflows_ += (count[1] & kOverflow) != 0 ? 1U : 0U;
    if (Ask(kAskFifo)) {
        while (samples > 0) {
            const std::size_t part = std::min<std::size_t>(samples, 16);
            std::array<std::uint8_t, 16 * kSampleBytes> data{};
            if (!ReadRegisters(kFifoData, data.data(), part * kSampleBytes)) {
                break;
            }
            for (std::size_t i = 0; i < part; ++i) {
                std::int16_t raw[3]{};
                for (std::size_t axis = 0; axis < 3; ++axis) {
                    const std::size_t at = i * kSampleBytes + 2 * axis;
                    raw[axis] = static_cast<std::int16_t>(data[at] | data[at + 1] << 8U);
                }
                Take(raw);
            }
            samples -= part;
        }
    }
    // Back from reading to measuring.
    Write(kFifoMode, kKeep128Newest);
}

// Two and a half samples of the chip for each one that goes out. So each of them counts as two halves.
void Qmi8658::Take(const std::int16_t (&raw)[3]) {
    constexpr int kHalves = 5;
    for (int half = 0; half < 2; ++half) {
        for (std::size_t axis = 0; axis < 3; ++axis) {
            sums_[axis] += raw[axis];
        }
        ++halves_;
        if (halves_ < kHalves) {
            continue;
        }
        std::int32_t average[3]{};
        for (std::size_t axis = 0; axis < 3; ++axis) {
            // 32,768 steps are 16 g, and the result is in thousandths.
            average[axis] = std::clamp<std::int32_t>(sums_[axis] * 125 / (kHalves * 256), -32767, 32767);
            sums_[axis] = 0;
        }
        halves_ = 0;
        kept_[(first_ + count_) % kKept] = Turned<Acceleration>(mounting_, average);
        if (count_ < kKept) {
            ++count_;
        } else {
            first_ = (first_ + 1) % kKept;
            ++overflows_;
        }
    }
}

std::size_t Qmi8658::Read(Acceleration* samples, std::size_t max) {
    const std::size_t taken = std::min(max, count_);
    for (std::size_t i = 0; i < taken; ++i) {
        samples[i] = kept_[(first_ + i) % kKept];
    }
    first_ = (first_ + taken) % kKept;
    count_ -= taken;
    return taken;
}

}  // namespace team_tracker
