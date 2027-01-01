// What goes through the air, and what is refused (TT-02).
#include "team_tracker/team_message.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <memory>
#include <set>

#include "device_kit/lora.hpp"
#include "device_kit/psa_aes_gcm.hpp"
#include "sha256_host.hpp"
#include "simulated_flash.hpp"
#include "team_tracker/team.hpp"

using namespace team_tracker;
using device_kit::kSectorSize;
using device_kit::Message;
using device_kit::RadioKey;
using Result = TeamSeal::Result;

namespace {

RadioKey KeyOf(std::uint8_t number) {
    RadioKey key;
    key.fill(number);
    return key;
}

TeamMessage Example() {
    TeamMessage message;
    message.has_position = true;
    message.position = {515012345, -30098765};
    message.age = 4711;
    message.time = TimeLevel::kGps;
    message.sos = SosState::kCalling;
    message.sos_id = 0xABC;
    message.confirms = 9;
    message.confirms_id = 0x5A5;
    return message;
}

// One device: its flash, and the seal that is gone when the power is.
struct Side {
    explicit Side(std::uint64_t device_id) : id(device_id) { Restart(); }
    void Restart() {
        seal.reset();
        keys = std::make_unique<device_kit::RadioKeys>(key_flash, HostSha256);
        memory = std::make_unique<TeamMemory>(memory_flash);
        EXPECT_TRUE(keys->Load());
        EXPECT_TRUE(memory->Load(1));
        seal = std::make_unique<TeamSeal>(*keys, *memory, device_kit::PsaAes256Gcm(), id);
        seal->Start();
    }
    void UseKey(std::uint8_t number) {
        EXPECT_TRUE(keys->Change(KeyOf(number), false));
        EXPECT_TRUE(seal->Start());
    }
    std::uint64_t id;
    SimulatedFlash key_flash{2 * kSectorSize, 1};
    SimulatedFlash memory_flash{2 * kSectorSize, 2};
    std::unique_ptr<device_kit::RadioKeys> keys;
    std::unique_ptr<TeamMemory> memory;
    std::unique_ptr<TeamSeal> seal;
};

class Sealed : public ::testing::Test {
protected:
    void SetUp() override {
        sender.UseKey(7);
        receiver.UseKey(7);
    }
    Message Seal(std::uint8_t own = 1) {
        Message message;
        EXPECT_TRUE(sender.seal->Seal(own, Example(), message));
        return message;
    }
    Result Open(const Message& message, std::uint8_t own = 2) {
        return receiver.seal->Open(own, message, from, opened);
    }
    Side sender{0xA1B2C3};
    Side receiver{0xD4E5F6};
    std::uint8_t from = 0;
    TeamMessage opened;
};

TEST_F(Sealed, TT02_ComesOutAsItWentIn) {
    const Message message = Seal();
    ASSERT_EQ(Open(message), Result::kOk);
    EXPECT_EQ(from, 1);
    EXPECT_TRUE(opened.has_position);
    EXPECT_EQ(opened.position, Example().position);
    EXPECT_EQ(opened.age, 4711);
    EXPECT_EQ(opened.time, TimeLevel::kGps);
    EXPECT_EQ(opened.sos, SosState::kCalling);
    EXPECT_EQ(opened.sos_id, 0xABC);
    EXPECT_EQ(opened.confirms, 9);
    EXPECT_EQ(opened.confirms_id, 0x5A5);
}

TEST_F(Sealed, TT02_EveryChangedBitIsNoticed) {
    const Message message = Seal();
    for (std::size_t bit = 0; bit < 8 * message.size; ++bit) {
        Message changed = message;
        changed.bytes[bit / 8] = static_cast<std::uint8_t>(changed.bytes[bit / 8] ^ 1U << bit % 8);
        ASSERT_EQ(Open(changed), Result::kNotOurs) << "bit " << bit;
    }
    for (std::size_t size = 0; size <= message.bytes.size(); ++size) {
        Message changed = message;
        changed.size = size;
        ASSERT_EQ(Open(changed), size == message.size ? Result::kOk : Result::kNotOurs);
    }
}

TEST_F(Sealed, TT02_AMessageIsAcceptedOnce) {
    const Message first = Seal();
    const Message second = Seal();
    ASSERT_EQ(Open(second), Result::kOk);
    EXPECT_EQ(Open(second), Result::kRepeated);
    EXPECT_EQ(Open(first), Result::kRepeated) << "older than one that was heard";
    receiver.Restart();
    EXPECT_EQ(Open(second), Result::kRepeated) << "also after the receiver was off";
    EXPECT_EQ(Open(Seal()), Result::kOk);
}

TEST_F(Sealed, TT02_NumbersGoOnAfterARestartOfTheSender) {
    std::set<std::vector<std::uint8_t>> heads;
    for (int restart = 0; restart < 50; ++restart) {
        for (int i = 0; i < 10; ++i) {
            const Message message = Seal();
            heads.insert({message.bytes.begin(), message.bytes.begin() + kTeamHeadSize});
            ASSERT_EQ(Open(message), Result::kOk);
        }
        sender.Restart();
    }
    EXPECT_EQ(heads.size(), 500U) << "a number was used twice with one key";
}

// Otherwise both would encrypt with the same numbers, which breaks the encryption.
TEST_F(Sealed, TT02_TwoDevicesWithTheSameTeamNumberUseOtherNumbers) {
    Message theirs;
    ASSERT_TRUE(receiver.seal->Seal(1, Example(), theirs));
    const Message ours = Seal();
    EXPECT_FALSE(std::equal(ours.bytes.begin(), ours.bytes.begin() + kTeamHeadSize,
                            theirs.bytes.begin()));
    EXPECT_EQ(Open(ours, 1), Result::kSameNumber);
    EXPECT_EQ(Open(theirs, 1), Result::kRepeated) << "its own message, sent back";
}

TEST_F(Sealed, TT02_AnotherKeyMeansAnotherTeam) {
    receiver.UseKey(8);
    EXPECT_EQ(Open(Seal()), Result::kNotOurs);
}

TEST_F(Sealed, TT02_WithoutAKeyNothingIsSent) {
    Side fresh(5);
    Message message;
    EXPECT_FALSE(fresh.seal->Seal(1, Example(), message));
}

// Needs no real encryption, which would take long for this many.
TEST_F(Sealed, TT02_NumbersGoOnAfter65536Messages) {
    device_kit::Aes256Gcm none{};
    none.seal = [](const RadioKey&, const device_kit::Nonce&, const std::uint8_t*, std::size_t,
                   const std::uint8_t*, std::size_t, std::uint8_t*) { return true; };
    TeamSeal seal(*sender.keys, *sender.memory, none, 1);
    ASSERT_TRUE(seal.Start());
    std::set<std::uint32_t> counters;
    Message message;
    for (int i = 0; i < 70'000; ++i) {
        ASSERT_TRUE(seal.Seal(1, Example(), message));
        counters.insert(static_cast<std::uint32_t>(message.bytes[6]) |
                        static_cast<std::uint32_t>(message.bytes[7]) << 8U |
                        static_cast<std::uint32_t>(message.bytes[8]) << 16U);
    }
    EXPECT_EQ(counters.size(), 70'000U);
}

// Two bytes for the session. After that many starts there are no messages until a new key.
TEST_F(Sealed, TT02_StopsBeforeASessionIsUsedTwice) {
    ASSERT_TRUE(sender.keys->Store({0xFFFE, 0}));
    EXPECT_TRUE(sender.seal->Start());
    EXPECT_FALSE(sender.seal->Start());
    Message message;
    EXPECT_FALSE(sender.seal->Seal(1, Example(), message));
}

TEST_F(Sealed, TT02_NothingReadableGoesThroughTheAir) {
    const Message message = Seal();
    const TeamPlain plain = Encode(Example());
    EXPECT_EQ(std::search(message.bytes.begin(), message.bytes.begin() + message.size,
                          plain.begin(), plain.begin() + 4),
              message.bytes.begin() + message.size);
}

TEST(TeamMessage, TT01_NoPositionStaysNoPosition) {
    TeamMessage message = Example();
    message.has_position = false;
    message.confirms = 0;
    TeamMessage read;
    ASSERT_TRUE(Decode(Encode(message), read));
    EXPECT_FALSE(read.has_position);
    EXPECT_EQ(read.sos, SosState::kCalling);
    EXPECT_EQ(read.confirms, 0);
}

TEST(TeamMessage, TT01_ImpossibleValuesAreRefused) {
    TeamMessage message = Example();
    TeamMessage read;
    message.position.latitude = 900'000'001;
    EXPECT_FALSE(Decode(Encode(message), read));
    message = Example();
    message.position.longitude = -1'800'000'001;
    EXPECT_FALSE(Decode(Encode(message), read));
    message = Example();
    message.confirms = 10;
    EXPECT_FALSE(Decode(Encode(message), read));
    TeamPlain bytes = Encode(Example());
    bytes[11] |= 0x30;  // a time level that does not exist
    EXPECT_FALSE(Decode(bytes, read));
}

// The numbers in docs/team.md.
TEST(TeamMessage, TT03_TakesAQuarterOfASecond) {
    EXPECT_EQ(kTeamMessageSize, 39U);
    EXPECT_EQ(device_kit::AirtimeMicros(kTeamRadio, kTeamMessageSize), 267'264U);
}

}  // namespace
