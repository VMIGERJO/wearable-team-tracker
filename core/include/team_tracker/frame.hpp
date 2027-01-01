#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

#include "team_tracker/devices.hpp"

namespace team_tracker {

// A serial line is a stream of bytes without beginnings or ends. Each message is therefore packed in
// a frame: the message, its CRC-32 (lowest byte first), and a zero after it. COBS (consistent
// overhead byte stuffing) takes the zeros out of the message itself, for one extra byte in every
// 254. After a pulled cable the receiver is in step again at the next zero.
inline constexpr std::size_t kMostMessage = 1100;
inline constexpr std::size_t kCrcSize = 4;
inline constexpr std::size_t kMostFrame = kMostMessage + kCrcSize + 6;  // without the zeros

// Collects received bytes into messages.
class FrameReader {
public:
    // Returns true when this byte completes a message. Frames that are damaged or too long are
    // dropped without a word, as is the text that a chip prints when it starts.
    bool Add(std::uint8_t byte);
    const std::uint8_t* Message() const { return buffer_.data(); }
    std::size_t Size() const { return size_; }

private:
    bool Unpack();

    std::array<std::uint8_t, kMostFrame> buffer_{};
    std::size_t count_ = 0;
    std::size_t size_ = 0;
};

// Sends a message of at most kMostMessage bytes. It starts with a zero too, which ends whatever was
// cut off before it. Returns false when nobody listens.
bool SendFrame(UsbLink& link, const std::uint8_t* message, std::size_t size);

}  // namespace team_tracker
