// Messages over a serial line that can be cut at any byte (TT-13).
#include "team_tracker/frame.hpp"

#include <gtest/gtest.h>

#include <random>

#include "team_tracker/crc32.hpp"
#include "usb_computer.hpp"

using namespace team_tracker;

namespace {

Bytes Sent(const Bytes& message) {
    SimulatedCable cable;
    EXPECT_TRUE(SendFrame(cable, message.data(), message.size()));
    return {cable.to_computer.begin(), cable.to_computer.end()};
}

std::vector<Bytes> Receive(FrameReader& reader, const Bytes& bytes) {
    std::vector<Bytes> messages;
    for (const std::uint8_t byte : bytes) {
        if (reader.Add(byte)) {
            messages.emplace_back(reader.Message(), reader.Message() + reader.Size());
        }
    }
    return messages;
}

TEST(Crc32, TT13_IsTheUsualOne) {
    const std::string text = "123456789";
    const Bytes bytes(text.begin(), text.end());
    EXPECT_EQ(Crc32(bytes.data(), bytes.size()), 0xCBF43926U);
    EXPECT_EQ(Crc32(bytes.data() + 4, 5, Crc32(bytes.data(), 4)), 0xCBF43926U);
}

// The routes app and the Python tool check the same bytes.
TEST(Frame, TT13_LooksAsDescribed) {
    EXPECT_EQ(Sent({1, 7}), (Bytes{0, 7, 1, 7, 0x1D, 0xB6, 0xA6, 0xC6, 0}));
}

TEST(Frame, TT13_EveryLengthArrives) {
    std::mt19937 random(13);
    FrameReader reader;
    for (std::size_t size = 1; size <= kMostMessage; ++size) {
        for (const unsigned zeros : {0U, 1U, 5U, 1000000U}) {  // none, all, some and hardly any
            Bytes message(size);
            for (auto& byte : message) {
                const auto value = static_cast<std::uint8_t>(random() % 255 + 1);
                byte = zeros != 0 && random() % zeros == 0 ? std::uint8_t{0} : value;
            }
            const Bytes frame = Sent(message);
            ASSERT_EQ(frame, PackFrame(message)) << size;
            const auto received = Receive(reader, frame);
            ASSERT_EQ(received.size(), 1U) << size;
            ASSERT_EQ(received[0], message) << size;
        }
    }
    const Bytes too_long(kMostMessage + 1);
    SimulatedCable cable;
    EXPECT_FALSE(SendFrame(cable, too_long.data(), too_long.size()));
}

TEST(Frame, TT13_TheNextMessageArrivesAfterACut) {
    const Bytes first{1, 2, 0, 4, 5, 6};
    const Bytes second{9, 0, 0, 1};
    const Bytes frame = Sent(first);
    for (std::size_t size = 0; size < frame.size(); ++size) {
        FrameReader reader;
        Bytes bytes(frame.begin(), frame.begin() + static_cast<std::ptrdiff_t>(size));
        const Bytes next = Sent(second);
        bytes.insert(bytes.end(), next.begin(), next.end());
        const auto received = Receive(reader, bytes);
        // Without its last zero the first one is complete too: the next frame starts with a zero.
        ASSERT_EQ(received.size(), size + 1 == frame.size() ? 2U : 1U) << size;
        ASSERT_EQ(received.back(), second);
    }
}

TEST(Frame, TT13_DamageIsNoticed) {
    std::mt19937 random(14);
    Bytes message(200);
    for (auto& byte : message) {
        byte = static_cast<std::uint8_t>(random() % 4);
    }
    const Bytes frame = Sent(message);
    for (std::size_t at = 0; at < frame.size(); ++at) {
        for (unsigned bit = 0; bit < 8; ++bit) {
            FrameReader reader;
            Bytes damaged = frame;
            damaged[at] = static_cast<std::uint8_t>(damaged[at] ^ 1U << bit);
            for (const Bytes& received : Receive(reader, damaged)) {
                ASSERT_EQ(received, message) << at;  // only the first zero does not matter
            }
        }
    }
}

TEST(Frame, TT13_NoiseDoesNoHarm) {
    std::mt19937 random(15);
    FrameReader reader;
    for (int i = 0; i < 300000; ++i) {
        // Few zeros give frames that are far too long.
        const bool zero = random() % (i < 100000 ? 5 : 3000) == 0;
        reader.Add(zero ? std::uint8_t{0} : static_cast<std::uint8_t>(random()));
    }
    reader.Add(0);
    EXPECT_EQ(Receive(reader, Sent({4, 2})), std::vector<Bytes>{(Bytes{4, 2})});
}

}  // namespace
