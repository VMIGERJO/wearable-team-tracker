// The signal strength of every message goes into the walk (TT-18).
#include <gtest/gtest.h>

#include <cmath>
#include <memory>
#include <optional>

#include "board.hpp"
#include "sha256_host.hpp"
#include "simulated_flash.hpp"
#include "team_of.hpp"
#include "team_tracker/crc32.hpp"
#include "team_tracker/track.hpp"
#include "team_tracker/tracker.hpp"
#include "test_support.hpp"

using device_kit::kSectorSize;

namespace {

constexpr std::uint32_t kTime = 1800000000;

HeardMessage Example() {
    HeardMessage message;
    message.sender = 9;
    message.setting = 2;
    message.power_dbm = 22;
    message.has_signal = true;
    message.signal = {-121, -45};
    message.missed = 3;
    message.has_position = true;
    message.is_estimated = true;
    message.position = {515123400, 30765400};
    return message;
}

void ExpectSame(const HeardMessage& a, const HeardMessage& b) {
    EXPECT_EQ(a.sender, b.sender);
    EXPECT_EQ(a.setting, b.setting);
    EXPECT_EQ(a.power_dbm, b.power_dbm);
    EXPECT_EQ(a.has_signal, b.has_signal);
    EXPECT_EQ(a.signal.strength_dbm, b.signal.strength_dbm);
    EXPECT_EQ(a.signal.to_noise, b.signal.to_noise);
    EXPECT_EQ(a.missed, b.missed);
    ASSERT_EQ(a.has_position, b.has_position);
    EXPECT_EQ(a.is_estimated, b.is_estimated);
    EXPECT_NEAR(a.position.latitude, b.position.latitude, 50);  // half a metre
    EXPECT_NEAR(a.position.longitude, b.position.longitude, 50);
}

TEST(Heard, TT18_TwoMessagesComeBackAsTheyWere) {
    HeardPair pair;
    pair.walk = 513;
    pair.time = kTime;
    pair.clock_was_set = true;
    pair.count = 2;
    pair.between = 255;
    pair.messages[0] = Example();
    HeardMessage& other = pair.messages[1];
    other.sender = 1;
    other.power_dbm = 14;
    other.missed = HeardMessage::kNotKnown;
    const device_kit::SlotBytes slot = Encode(pair);
    ASSERT_EQ(KindOf(slot), SlotKind::kHeard);
    EXPECT_TRUE(IsKnownSlot(slot));
    const HeardPair back = DecodeHeard(slot);
    EXPECT_EQ(back.walk, 513);
    EXPECT_EQ(back.time, kTime);
    EXPECT_TRUE(back.clock_was_set);
    EXPECT_EQ(back.between, 255U);
    ASSERT_EQ(back.count, 2U);
    ExpectSame(back.messages[0], Example());
    ExpectSame(back.messages[1], other);
}

TEST(Heard, TT18_EveryCornerOfTheWorldAndOfTheNumbersFits) {
    for (const Position& place : {Position{900000000, 1800000000}, Position{-900000000, -1800000000},
                                  Position{-338000049, 1512000051}, Position{0, 0}}) {
        for (const int to_noise : {-128, -1, 0, 127}) {
            HeardPair pair;
            pair.count = 1;
            pair.messages[0] = Example();
            pair.messages[0].position = place;
            pair.messages[0].power_dbm = 31;
            pair.messages[0].signal = {-255, static_cast<std::int8_t>(to_noise)};
            const HeardPair back = DecodeHeard(Encode(pair));
            ASSERT_EQ(back.count, 1U);
            ExpectSame(back.messages[0], pair.messages[0]);
        }
    }
}

TEST(Heard, TT18_ASlotWithAnImpossibleNumberOfMessagesIsNotRead) {
    HeardPair pair;
    EXPECT_EQ(KindOf(Encode(pair)), SlotKind::kUnknown);
    pair.count = 1;
    device_kit::SlotBytes slot = Encode(pair);
    slot[2] = 3;
    EXPECT_EQ(KindOf(slot), SlotKind::kUnknown);
}

class HeardInWalk : public ::testing::Test {
protected:
    void SetUp() override {
        ASSERT_EQ(recorder.Mount(), RecordStatus::kOk);
        ASSERT_EQ(recorder.Start({kTime, true}), RecordStatus::kOk);
    }
    RecordStatus Hear(std::uint32_t time, std::uint8_t sender, bool is_set = true) {
        HeardMessage message = Example();
        message.sender = sender;
        return recorder.AddHeard({time, is_set}, message);
    }
    void Points(std::uint32_t from, std::uint32_t count) {
        for (std::uint32_t i = 0; i < count; ++i) {
            ASSERT_EQ(recorder.Add({from + 2 * i, true}, {}, 0, nullptr), RecordStatus::kOk);
        }
    }
    std::unique_ptr<Collector> Stored() {
        auto stored = std::make_unique<Collector>();
        TrackRecorder after(flash, HostSha256, 1);
        EXPECT_EQ(after.Mount(stored.get()), RecordStatus::kOk);
        return stored;
    }

    SimulatedFlash flash{4 * kSectorSize, 1};
    TrackRecorder recorder{flash, HostSha256, 1};
};

TEST_F(HeardInWalk, TT18_OneMessageWaitsForTheNextOrForTheTrack) {
    ASSERT_EQ(Hear(kTime + 1, 2), RecordStatus::kOk);
    EXPECT_EQ(Stored()->heard.size(), 0U);
    ASSERT_EQ(Hear(kTime + 4, 3), RecordStatus::kOk);
    ASSERT_EQ(Hear(kTime + 5, 4), RecordStatus::kOk);
    ASSERT_NO_FATAL_FAILURE(Points(kTime, 5));
    const auto stored = Stored();
    ASSERT_EQ(stored->heard.size(), 2U);
    EXPECT_EQ(stored->heard[0].count, 2U);
    EXPECT_EQ(stored->heard[0].time, kTime + 1);
    EXPECT_EQ(stored->heard[0].between, 3U);
    EXPECT_EQ(stored->heard[1].count, 1U);
    EXPECT_EQ(stored->heard[1].messages[0].sender, 4);
    EXPECT_EQ(stored->parts.size(), 1U);
}

TEST_F(HeardInWalk, TT18_TheEndOfTheWalkComesAfterTheLastMessage) {
    ASSERT_EQ(Hear(kTime + 1, 2), RecordStatus::kOk);
    ASSERT_EQ(recorder.Stop({kTime + 2, true}), RecordStatus::kOk);
    EXPECT_EQ(Hear(kTime + 3, 3), RecordStatus::kNotStarted);
    const auto stored = Stored();
    ASSERT_EQ(stored->heard.size(), 1U);
    EXPECT_FALSE(stored->marks.back().is_start);
}

TEST_F(HeardInWalk, TT18_AClockThatWasJustSetStartsANewSlot) {
    ASSERT_EQ(Hear(20, 2, false), RecordStatus::kOk);
    ASSERT_EQ(Hear(kTime, 3, true), RecordStatus::kOk);
    ASSERT_EQ(recorder.Stop({kTime + 2, true}), RecordStatus::kOk);
    const auto stored = Stored();
    ASSERT_EQ(stored->heard.size(), 2U);
    EXPECT_FALSE(stored->heard[0].clock_was_set);
    EXPECT_EQ(stored->heard[0].time, 20U);
    EXPECT_TRUE(stored->heard[1].clock_was_set);
}

TEST_F(HeardInWalk, TT18_AFailedWriteIsTriedAgainWithoutADouble) {
    ASSERT_EQ(Hear(kTime + 1, 2), RecordStatus::kOk);
    flash.CorruptNextWrite();
    EXPECT_EQ(Hear(kTime + 2, 3), RecordStatus::kOk);
    EXPECT_EQ(Stored()->heard.size(), 1U);
}

// The tracker of member 1 gets what its team hears.
class HeardByTeam : public TeamOf {
protected:
    void SetUp() override {
        if (!FunctionsOf(board::kParts).record_track) {
            GTEST_SKIP() << board::kName << " records no track";
        }
    }
    void Record() {
        SimulatedMember& own = Member(1);
        gps.emplace(own.walk);
        clock.emplace(own.walk);
        TrackerDevices devices{*clock, flash};
        devices.gps = &*gps;
        tracker.emplace(devices, HostSha256, 1);
        ASSERT_EQ(tracker->Boot(), RecordStatus::kOk);
        own.heard = &*tracker;
        ASSERT_TRUE(own.SwitchOn());
        team->on_tick = [this] {
            if (team->net.Now() % kSecond == 0) {
                ASSERT_EQ(tracker->Second(), RecordStatus::kOk);
            }
        };
    }
    std::vector<HeardMessage> Stored(Collector& stored) {
        EXPECT_EQ(tracker->EndWalk(), RecordStatus::kOk);
        EXPECT_EQ(tracker->Recorder().Log().ForEach(stored), device_kit::LogStatus::kOk);
        std::vector<HeardMessage> all;
        for (const HeardPair& pair : stored.heard) {
            all.insert(all.end(), pair.messages.begin(),
                       pair.messages.begin() + static_cast<std::ptrdiff_t>(pair.count));
        }
        return all;
    }

    SimulatedFlash flash{256 * kSectorSize, 5};
    std::optional<SimulatedGps> gps;
    std::optional<SimulatedClock> clock;
    std::optional<Tracker> tracker;
};

TEST_F(HeardByTeam, TT18_EveryMessageIsThereWithStrengthSettingPowerSenderAndPlace) {
    Create(4);
    ASSERT_NO_FATAL_FAILURE(Record());
    std::vector<std::pair<std::size_t, RadioSetting>> arrived;
    team->net.on_fate = [&](const auto& sent, std::size_t radio, SimulatedNet::Fate fate) {
        if (radio == 0 && fate == SimulatedNet::Fate::kHeard) {
            arrived.emplace_back(sent.from, sent.setting);
        }
    };
    team->Advance(900);
    Collector stored;
    const std::vector<HeardMessage> all = Stored(stored);
    ASSERT_GT(all.size(), 30U);
    ASSERT_EQ(all.size(), arrived.size());
    bool has_usual = false;
    bool has_far = false;
    for (std::size_t i = 0; i < all.size(); ++i) {
        const HeardMessage& message = all[i];
        EXPECT_EQ(message.sender, arrived[i].first + 1);
        const RadioSetting& setting = kRadioSettings[message.setting];
        EXPECT_EQ(setting.frequency_hz, arrived[i].second.frequency_hz);
        EXPECT_EQ(setting.lora.spreading_factor, arrived[i].second.lora.spreading_factor);
        EXPECT_EQ(message.power_dbm, arrived[i].second.power_dbm);
        has_usual = has_usual || message.setting == kUsualSetting;
        has_far = has_far || message.setting == kFarSetting;
        ASSERT_TRUE(message.has_signal);
        EXPECT_LT(message.signal.strength_dbm, -40);
        EXPECT_GT(message.signal.strength_dbm, -140);
        if (message.has_position) {
            const Place place = ToPlace(message.position);
            EXPECT_LT(std::hypot(place.east, place.north), 2000);
        }
    }
    EXPECT_TRUE(has_usual && has_far);
}

// With 35 dB for ten times as far, as the simulated net has it.
TEST_F(HeardByTeam, TT18_ASenderFurtherAwayIsWeaker) {
    Create(3);
    StandAll();
    ASSERT_NO_FATAL_FAILURE(Record());
    const auto distance = [&](std::size_t number) {
        const Place a = Member(1).walk.TruePlace();
        const Place b = Member(number).walk.TruePlace();
        return std::hypot(a.east - b.east, a.north - b.north);
    };
    team->Advance(600);
    Collector stored;
    std::array<double, 4> strength{};
    for (const HeardMessage& message : Stored(stored)) {
        if (message.setting == kFarSetting) {
            strength.at(message.sender) = message.signal.strength_dbm;
        }
    }
    ASSERT_LT(strength[2], 0);
    ASSERT_LT(strength[3], 0);
    EXPECT_NEAR(strength[2] - strength[3], 35 * std::log10(distance(3) / distance(2)), 1.5);
}

TEST_F(HeardByTeam, TT18_LostMessagesAreCounted) {
    Create(3);
    ASSERT_NO_FATAL_FAILURE(Record());
    team->Advance(300);
    team->net.SetLoss(0.4);
    std::array<std::size_t, 4> sent{};
    std::array<std::size_t, 4> lost{};
    team->net.on_fate = [&](const auto& one, std::size_t radio, SimulatedNet::Fate fate) {
        if (radio == 0) {
            ++sent.at(one.from + 1);
            lost.at(one.from + 1) += fate == SimulatedNet::Fate::kHeard ? 0U : 1U;
        }
    };
    team->Advance(3600);
    team->net.SetLoss(0);
    team->Advance(120);  // the last losses show in the message after them
    Collector stored;
    std::array<std::size_t, 4> missed{};
    std::size_t unknown = 0;
    for (const HeardMessage& message : Stored(stored)) {
        if (message.missed == HeardMessage::kNotKnown) {
            ++unknown;
        } else {
            missed.at(message.sender) += message.missed;
        }
    }
    EXPECT_EQ(unknown, 2U);  // the first of each
    EXPECT_GT(lost[2], 10U);
    EXPECT_EQ(missed[2], lost[2]);
    EXPECT_EQ(missed[3], lost[3]);
}

TEST_F(HeardByTeam, TT18_APieceOfARouteCountsTooAndHasNoPlace) {
    Create(2);
    ASSERT_NO_FATAL_FAILURE(Record());
    SimulatedFlash route_flash(18 * kSectorSize, 9);
    SafeStore route(route_flash);
    ASSERT_EQ(route.Mount(), SafeStore::Status::kOk);
    const std::string text = RouteFile("loop.json");
    ASSERT_FALSE(text.empty());
    const auto* bytes = reinterpret_cast<const std::uint8_t*>(text.data());
    ASSERT_EQ(route.Begin(text.size(), Crc32(bytes, text.size())), SafeStore::Status::kOk);
    ASSERT_EQ(route.Add(bytes, text.size()), SafeStore::Status::kOk);
    ASSERT_EQ(route.Check(), SafeStore::Status::kOk);
    ASSERT_EQ(route.Commit(), SafeStore::Status::kOk);
    team->Advance(60);
    ASSERT_TRUE(Device(2).ShareRoute(route, kEveryone));
    team->Advance(200);
    Collector stored;
    std::size_t pieces = 0;
    for (const HeardMessage& message : Stored(stored)) {
        if (message.setting == kRouteSetting) {
            ++pieces;
            EXPECT_FALSE(message.has_position);
            EXPECT_EQ(message.missed, HeardMessage::kNotKnown);
        }
    }
    EXPECT_GE(pieces, 5U);
}

// The track alone takes 277 kB (TT-14).
TEST_F(HeardByTeam, TT18_TwelveHoursWithEightTeammatesFitInAMegabyte) {
    Create(9);
    ASSERT_NO_FATAL_FAILURE(Record());
    team->Advance(3600);
    const double used = static_cast<double>(tracker->UsedSlots()) * 64 * 12;
    RecordProperty("bytes_in_twelve_hours", static_cast<int>(used));
    EXPECT_LT(used, 800e3);
    Collector stored;
    EXPECT_GT(Stored(stored).size(), 8U * 60U);
}

}  // namespace
