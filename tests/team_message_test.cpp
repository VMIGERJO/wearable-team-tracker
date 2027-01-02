// What goes through the air, and what is refused (TT-02).
#include "team_tracker/team_message.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstdlib>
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

// TT-06

TEST(TeamMessage, TT06_CarriesTheTwoPositionsBeforeThisOne) {
    TeamMessage message = Example();
    message.sequence = 250;
    const auto [latitude, longitude] = message.position;
    message.earlier[0] = {true, {latitude - 6'400, longitude + 9'960}, 51};
    message.earlier[1] = {true, {latitude - 204'700, longitude + 204'700}, 508, true};
    TeamMessage read;
    ASSERT_TRUE(Decode(Encode(message), read));
    EXPECT_EQ(read.sequence, 250);
    for (std::size_t i = 0; i < 2; ++i) {
        ASSERT_TRUE(read.earlier[i].is_known);
        const Position& sent = message.earlier[i].position;
        EXPECT_LE(std::abs(read.earlier[i].position.latitude - sent.latitude), 50);
        EXPECT_LE(std::abs(read.earlier[i].position.longitude - sent.longitude), 50);
        EXPECT_NEAR(read.earlier[i].older, message.earlier[i].older, 2);
        EXPECT_EQ(read.earlier[i].is_estimated, i == 1);
    }
}

TEST(TeamMessage, TT06_AnEarlierPositionThatDoesNotFitIsLeftOut) {
    TeamMessage read;
    for (const int wrong : {0, 1, 2, 3}) {
        TeamMessage message = Example();
        message.earlier[0] = {true, message.position, 10};
        message.earlier[0].position.latitude += wrong == 0 ? 204'800 : 0;
        message.earlier[0].position.longitude -= wrong == 1 ? 204'800 : 0;
        message.earlier[0].older = wrong == 2 ? 512 : 10;
        message.earlier[0].is_known = wrong != 3;
        ASSERT_TRUE(Decode(Encode(message), read));
        EXPECT_FALSE(read.earlier[0].is_known) << wrong;
    }
}

// TT-10

TEST(TeamMessage, TT10_AnEstimateHasItsRadiusInThePlaceOfTheAge) {
    TeamMessage message = Example();
    message.is_estimated = true;
    for (const std::uint16_t radius : std::array<std::uint16_t, 4>{0, 137, 0x7FFE, 0xFFFF}) {
        message.radius = radius;
        TeamMessage read;
        ASSERT_TRUE(Decode(Encode(message), read));
        EXPECT_TRUE(read.has_position);
        EXPECT_TRUE(read.is_estimated);
        EXPECT_EQ(read.radius, std::min(radius, TeamMessage::kMostRadius));
        EXPECT_EQ(read.age, 0);
        EXPECT_EQ(read.position, message.position);
    }
}

TEST(TeamMessage, TT10_AnOldPositionIsNeverTakenForAnEstimate) {
    TeamMessage message = Example();
    for (const std::uint16_t age :
         std::array<std::uint16_t, 5>{0, 4711, 0x7FFF, 0x8000, 0xFFFF}) {
        message.age = age;
        TeamMessage read;
        ASSERT_TRUE(Decode(Encode(message), read));
        EXPECT_TRUE(read.has_position);
        EXPECT_FALSE(read.is_estimated);
        EXPECT_EQ(read.age, std::min(age, TeamMessage::kMostAge));
    }
}

// TT-05

TEST(TeamMessage, TT05_CarriesTheChoiceAndTheRound) {
    TeamMessage message = Example();
    message.agreed = {201, kFarSetting};
    message.misses_some = true;
    message.round = 23;
    TeamMessage read;
    ASSERT_TRUE(Decode(Encode(message), read));
    EXPECT_EQ(read.agreed, message.agreed);
    EXPECT_TRUE(read.misses_some);
    EXPECT_EQ(read.round, 23);
    message.round = 24;
    EXPECT_FALSE(Decode(Encode(message), read));
    message.round = 0;
    message.agreed.setting = kRouteSetting;
    EXPECT_FALSE(Decode(Encode(message), read));
}

// TT-07

RoutePiece ExamplePiece() {
    RoutePiece piece;
    piece.to = 3;
    piece.index = 8;
    piece.size = 1000;
    piece.crc = 0x12345678;
    for (std::size_t i = 0; i < piece.bytes.size(); ++i) {
        piece.bytes[i] = static_cast<std::uint8_t>(i);
    }
    return piece;
}

TEST_F(Sealed, TT07_APieceIsSealedLikeAPosition) {
    Message sealed;
    ASSERT_TRUE(sender.seal->Seal(1, ExamplePiece(), sealed));
    EXPECT_EQ(sealed.size, kPieceMessageSize);
    EXPECT_TRUE(TeamSeal::IsPiece(sealed));
    EXPECT_FALSE(TeamSeal::IsPiece(Seal()));
    RoutePiece read;
    Message changed = sealed;
    changed.bytes[100] ^= 1U;
    EXPECT_EQ(receiver.seal->Open(2, changed, from, read), Result::kNotOurs);
    ASSERT_EQ(receiver.seal->Open(2, sealed, from, read), Result::kOk);
    EXPECT_EQ(from, 1);
    EXPECT_EQ(read.to, 3);
    EXPECT_EQ(read.index, 8);
    EXPECT_EQ(read.size, 1000);
    EXPECT_EQ(read.crc, 0x12345678U);
    EXPECT_EQ(read.bytes, ExamplePiece().bytes);
    EXPECT_EQ(receiver.seal->Open(2, sealed, from, read), Result::kRepeated);
}

TEST(RoutePiece, TT07_ImpossibleValuesAreRefused) {
    RoutePiece read;
    EXPECT_TRUE(Decode(Encode(ExamplePiece()), read));
    RoutePiece piece = ExamplePiece();
    piece.to = 10;
    EXPECT_FALSE(Decode(Encode(piece), read));
    piece = ExamplePiece();
    piece.size = 0;
    EXPECT_FALSE(Decode(Encode(piece), read));
    piece.size = kMostShared + 1;
    EXPECT_FALSE(Decode(Encode(piece), read));
    piece = ExamplePiece();
    piece.index = 7 + 6;  // seven pieces and six spare ones
    EXPECT_FALSE(Decode(Encode(piece), read));
}

// The numbers in docs/team.md.
TEST(TeamMessage, TT03_TakesAThirdOfASecond) {
    EXPECT_EQ(kTeamMessageSize, 50U);
    EXPECT_EQ(device_kit::AirtimeMicros(kRadioSettings[kUsualSetting].lora, kTeamMessageSize),
              328'704U);
    EXPECT_EQ(device_kit::AirtimeMicros(kRadioSettings[kFarSetting].lora, kTeamMessageSize),
              616'448U);
    EXPECT_EQ(device_kit::AirtimeMicros(kRadioSettings[kRouteSetting].lora, kPieceMessageSize),
              307'456U);
}

}  // namespace
