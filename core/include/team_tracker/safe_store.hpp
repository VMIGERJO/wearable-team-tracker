#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

#include "device_kit/flash_device.hpp"

namespace team_tracker {

// Keeps one piece of data in flash, and replaces it without ever being without (TT-13). The flash is
// used as two halves. New data goes to the half that is not in use, and counts only once its header
// is written, which happens last. A power cut before that leaves the old data as it was.
//
// Each half starts with a header of 32 bytes: a marker, a number that is one higher with each
// replacement, the size, the CRC-32 of the data and the CRC-32 of the header itself.
class SafeStore {
public:
    enum class Status { kOk, kTooLong, kFlashError, kDamaged };

    // `flash` must outlive the store, and have at least two sectors.
    explicit SafeStore(device_kit::FlashDevice& flash) : flash_(flash) {}

    std::size_t MostBytes() const { return flash_.Size() / 2 - kHeaderSize; }

    // Finds the newest data that is whole. Call after every start, before anything else.
    Status Mount();

    bool HasData() const { return current_.size > 0; }
    std::size_t Size() const { return current_.size; }
    std::uint32_t Crc() const { return current_.crc; }
    // Returns how many bytes were read: fewer at the end, and 0 after it or after an error.
    std::size_t Read(std::size_t offset, std::uint8_t* data, std::size_t most);

    // Replaces the data in three steps. Starts with empty flash, which takes the longest.
    Status Begin(std::size_t size, std::uint32_t crc);
    // The next bytes, in parts of any size.
    Status Add(const std::uint8_t* data, std::size_t size);
    // Compares what is in flash with the size and CRC of Begin. Afterwards ReadNew works.
    Status Check();
    // Makes the new data count. Only after Check returned kOk.
    Status Commit();
    std::size_t ReadNew(std::size_t offset, std::uint8_t* data, std::size_t most);

    bool IsReceiving() const { return new_.size > 0; }
    bool IsNew(std::size_t size, std::uint32_t crc) const {
        return new_.size == size && new_.crc == crc;
    }
    std::size_t Received() const { return received_; }
    bool IsNewComplete() const { return IsReceiving() && received_ == new_.size; }
    void Abandon();

private:
    static constexpr std::size_t kHeaderSize = 32;
    // Encrypted flash of some chips is written in blocks of 32 bytes.
    static constexpr std::size_t kBlock = 32;

    struct Half {
        std::size_t size = 0;  // 0 when there is no data
        std::uint32_t crc = 0;
        std::uint32_t number = 0;
    };

    std::size_t StartOf(std::size_t half) const { return half * (flash_.Size() / 2); }
    bool ReadHeader(std::size_t half, Half& found);
    bool IsWhole(std::size_t half, const Half& header, bool& whole);
    std::size_t ReadFrom(std::size_t half, std::size_t size, std::size_t offset, std::uint8_t* data,
                         std::size_t most);
    Status WriteBlock();

    device_kit::FlashDevice& flash_;
    std::size_t in_use_ = 1;  // so that the first data goes to half 0
    Half current_;
    Half new_;
    std::size_t received_ = 0;
    std::array<std::uint8_t, kBlock> block_{};
};

}  // namespace team_tracker
