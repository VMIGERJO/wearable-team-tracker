#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

#include "device_kit/flash_device.hpp"

namespace team_tracker {

// A piece of a flash chip that behaves as a chip of its own.
class FlashPart : public device_kit::FlashDevice {
public:
    FlashPart(device_kit::FlashDevice& whole, std::size_t start, std::size_t size)
        : whole_(whole), start_(start), size_(size) {}

    std::size_t Size() const override { return size_; }
    bool Read(std::size_t offset, std::uint8_t* data, std::size_t size) override {
        return Fits(offset, size) && whole_.Read(start_ + offset, data, size);
    }
    bool Write(std::size_t offset, const std::uint8_t* data, std::size_t size) override {
        return Fits(offset, size) && whole_.Write(start_ + offset, data, size);
    }
    bool EraseSector(std::size_t offset) override {
        return Fits(offset, device_kit::kSectorSize) && whole_.EraseSector(start_ + offset);
    }

private:
    bool Fits(std::size_t offset, std::size_t size) const {
        return offset <= size_ && size <= size_ - offset;
    }

    device_kit::FlashDevice& whole_;
    std::size_t start_;
    std::size_t size_;
};

// What each piece of the flash is for. The track gets all that the others leave.
struct Storage {
    static constexpr std::size_t kPair = 2 * device_kit::kSectorSize;
    static constexpr std::size_t kRoute = 18 * device_kit::kSectorSize;
    static constexpr std::size_t kOthers = kRoute + 5 * kPair;

    // `whole` has to be larger than kOthers. 12 hours of track and messages take 608 kB more.
    explicit Storage(device_kit::FlashDevice& whole)
        : numbers(whole, 0, kPair),
          keys(whole, kPair, kPair),
          memory(whole, 2 * kPair, kPair),
          setup(whole, 3 * kPair, kPair),
          compass(whole, 4 * kPair, kPair),
          route(whole, 5 * kPair, kRoute),
          track(whole, kOthers, whole.Size() - kOthers) {}

    FlashPart numbers;
    FlashPart keys;
    FlashPart memory;
    FlashPart setup;
    FlashPart compass;
    FlashPart route;
    FlashPart track;
};

}  // namespace team_tracker
