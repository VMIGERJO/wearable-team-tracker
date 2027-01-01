#include "team_tracker/frame.hpp"

#include "team_tracker/crc32.hpp"

namespace team_tracker {

bool FrameReader::Add(std::uint8_t byte) {
    if (byte != 0) {
        if (count_ < buffer_.size()) {
            buffer_[count_] = byte;
        }
        ++count_;
        return false;
    }
    const bool complete = count_ > 0 && count_ <= buffer_.size() && Unpack();
    count_ = 0;
    return complete;
}

// In place, because a message is never longer than its frame. Each block starts with the distance to
// the next zero. 255 means 254 bytes without one.
bool FrameReader::Unpack() {
    std::size_t out = 0;
    for (std::size_t in = 0; in < count_;) {
        const std::size_t code = buffer_[in];
        if (in + code > count_) {
            return false;
        }
        for (std::size_t i = 1; i < code; ++i) {
            buffer_[out++] = buffer_[in + i];
        }
        in += code;
        if (code < 255 && in < count_) {
            buffer_[out++] = 0;
        }
    }
    if (out <= kCrcSize) {
        return false;
    }
    size_ = out - kCrcSize;
    std::uint32_t crc = 0;
    for (std::size_t i = kCrcSize; i > 0; --i) {
        crc = crc << 8U | buffer_[size_ + i - 1];
    }
    return crc == Crc32(buffer_.data(), size_);
}

bool SendFrame(UsbLink& link, const std::uint8_t* message, std::size_t size) {
    if (size > kMostMessage) {
        return false;
    }
    std::array<std::uint8_t, kMostFrame + 2> frame{};
    const std::uint32_t crc = Crc32(message, size);
    std::size_t out = 1;  // after the first zero
    std::size_t code_at = out++;
    std::uint8_t code = 1;
    for (std::size_t i = 0; i < size + kCrcSize; ++i) {
        const std::uint8_t byte =
            i < size ? message[i] : static_cast<std::uint8_t>(crc >> (8U * (i - size)));
        if (byte != 0) {
            frame[out++] = byte;
            ++code;
        }
        if (byte == 0 || (code == 255 && i + 1 < size + kCrcSize)) {
            frame[code_at] = code;
            code_at = out++;
            code = 1;
        }
    }
    frame[code_at] = code;
    frame[out++] = 0;
    return link.Write(frame.data(), out);
}

}  // namespace team_tracker
