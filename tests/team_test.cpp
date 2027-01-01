// Eight simulated devices that share their positions and call for help (TT-01 to TT-04).
//
// Number 1 has the parts of the board under test. The others are the full version.
#include "team_tracker/team.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>

#include "board.hpp"
#include "device_kit/psa_aes_gcm.hpp"
#include "sha256_host.hpp"
#include "simulated_team.hpp"

using namespace team_tracker;

namespace {

constexpr std::uint64_t kSecond = SimulatedTeam::kSecond;
constexpr std::uint64_t kMinute = 60 * kSecond;
constexpr Parts kFull{true, true, true, true, true, true};
constexpr double kHour = 3600;

const std::vector<std::string> kNames{"Anna", "Bram", "Cleo",  "Daan", "Elif",
                                      "Finn", "Gita", "Hugo", "Iris"};

class TeamOf : public ::testing::Test {
protected:
    void Create(std::size_t count, std::uint32_t seed = 1) {
        names.assign(kNames.begin(), kNames.begin() + static_cast<std::ptrdiff_t>(count));
        for (std::size_t i = 0; i < key.size(); ++i) {
            key[i] = static_cast<std::uint8_t>(i * 7 + 3);
        }
        for (std::size_t i = 0; i < count; ++i) {
            team.members.push_back(std::make_unique<SimulatedMember>(
                team.net, team.net.AddRadio(), seed * 100 + static_cast<std::uint32_t>(i),
                i == 0 ? board::kParts : kFull, HostSha256, device_kit::PsaAes256Gcm()));
            SimulatedMember& member = *team.members.back();
            member.walk.StartAt(static_cast<double>(i) * 250);
            // Crystals in these boards are at most 10 to 20 millionths off.
            member.crystal_error = (i % 2 == 0 ? 1 : -1) * 20e-6;
            ASSERT_TRUE(member.SwitchOn());
            const auto setup = SetupMessage(static_cast<std::uint8_t>(i + 1), key, names);
            ASSERT_EQ(member.Team().SetUp(setup.data(), setup.size()), Team::SetupStatus::kOk);
        }
        if (!board::kParts.gps) {
            Stand(1);  // it has a fixed place
        }
    }
    SimulatedMember& Member(std::size_t number) { return *team.members.at(number - 1); }
    Team& Device(std::size_t number) { return Member(number).Team(); }
    void Stand(std::size_t number) { Member(number).walk.SetStanding(true); }
    void StandAll() {
        for (const auto& member : team.members) {
            member->walk.SetStanding(true);
        }
    }
    void HoldSos(std::size_t number, double seconds = 3.2) {
        Member(number).is_sos_down = true;
        team.Advance(seconds);
        Member(number).is_sos_down = false;
    }
    std::size_t SentBy(std::size_t number) {
        const auto& all = team.net.Transmissions();
        return static_cast<std::size_t>(std::count_if(
            all.begin(), all.end(), [&](const auto& one) { return one.from == number - 1; }));
    }
    const SimulatedNet::Transmission& LastOf(std::size_t number) {
        const auto& all = team.net.Transmissions();
        return *std::find_if(all.rbegin(), all.rend(),
                             [&](const auto& one) { return one.from == number - 1; });
    }
    // Returns the seconds until it is so, or more than `most`.
    double Until(const std::function<bool()>& is_so, double most) {
        double seconds = 0;
        while (!is_so() && seconds <= most) {
            team.Advance(0.05);
            seconds += 0.05;
        }
        return seconds;
    }
    std::size_t Collisions() {
        return team.net.Count(SimulatedNet::Fate::kCollided) +
               team.net.Count(SimulatedNet::Fate::kBusy);
    }

    SimulatedTeam team{1};
    std::vector<std::string> names;
    device_kit::RadioKey key;
};

// TT-01

TEST_F(TeamOf, TT01_EveryoneKnowsNameDistanceDirectionAndAgeOfTheOthers) {
    Create(8);
    team.Advance(300);
    for (std::uint8_t own = 1; own <= 8; ++own) {
        for (std::uint8_t other = 1; other <= 8; ++other) {
            if (own == other) {
                continue;
            }
            const TeamRow row = Device(own).Row(other);
            EXPECT_EQ(row.name, names[other - 1U]);
            ASSERT_TRUE(row.was_heard && row.has_position && row.has_distance);
            EXPECT_LE(row.age, other == 1 && !board::kParts.gps ? 290U : 61U);
            const Place a = Member(own).walk.TruePlace();
            const Place b = Member(other).walk.TruePlace();
            // They walked on since the message. The rest is the error of two GPS receivers.
            const double walked = row.age * 1.5 + 40;
            const double real = std::hypot(b.east - a.east, b.north - a.north);
            EXPECT_NEAR(row.distance, real, walked);
            const double radians = row.direction * 3.14159265 / 180;
            EXPECT_NEAR(a.east + row.distance * std::sin(radians), b.east, walked);
            EXPECT_NEAR(a.north + row.distance * std::cos(radians), b.north, walked);
        }
    }
}

TEST_F(TeamOf, TT01_ATeamHasRoomForEightTeammates) {
    Create(9);
    team.Advance(300);
    for (std::uint8_t other = 2; other <= 9; ++other) {
        EXPECT_TRUE(Device(1).Row(other).has_position);
    }
    EXPECT_FALSE(Device(1).Row(10).was_heard);
    EXPECT_EQ(Collisions(), 0U);
}

TEST_F(TeamOf, TT01_TheAgeGoesOnWhenATeammateIsOutOfReach) {
    Create(3);
    team.Advance(300);
    const TeamRow before = Device(1).Row(2);
    team.net.Block(1, true);
    team.Advance(600);
    const TeamRow after = Device(1).Row(2);
    EXPECT_EQ(after.position, before.position);
    EXPECT_NEAR(after.age, before.age + 600, 1);
    EXPECT_LE(Device(1).Row(3).age, 61U);
    team.net.Block(1, false);
    team.Advance(61);
    EXPECT_LE(Device(1).Row(2).age, 61U);
}

// The age is that of the position and not of the message.
TEST_F(TeamOf, TT01_ATeammateWithoutGpsSendsItsLastPositionWithItsAge) {
    Create(3);
    team.Advance(300);
    Member(2).walk.BlockGps(true);
    team.Advance(400);
    const TeamRow row = Device(1).Row(2);
    EXPECT_LE(row.heard_ago, 61U);
    EXPECT_NEAR(row.age, 400, 2);
}

TEST_F(TeamOf, TT01_WithoutAnOwnPositionThereIsNoDistance) {
    Create(3);
    team.Advance(300);
    Member(2).walk.BlockGps(true);
    team.Advance(10);
    const TeamRow row = Device(2).Row(3);
    EXPECT_TRUE(row.has_position);
    EXPECT_FALSE(row.has_distance);
}

TEST_F(TeamOf, TT01_TheTeamIsStillThereAfterARestart) {
    Create(3);
    team.Advance(100);
    Member(1).SwitchOff();
    team.Advance(30);
    ASSERT_TRUE(Member(1).SwitchOn());
    EXPECT_EQ(Device(1).Count(), 3);
    EXPECT_FALSE(Device(1).Row(2).was_heard);
    team.Advance(61);
    EXPECT_TRUE(Device(1).Row(2).has_position);
}

TEST_F(TeamOf, TT01_ANewTeamStartsWithoutTheOldPositions) {
    Create(2);
    team.Advance(200);
    ASSERT_TRUE(Device(1).Row(2).was_heard);
    key[0] ^= 0xFFU;
    const auto setup = SetupMessage(1, key, {"Xena", "Yara"});
    ASSERT_EQ(Device(1).SetUp(setup.data(), setup.size()), Team::SetupStatus::kOk);
    EXPECT_FALSE(Device(1).Row(2).was_heard);
}

TEST_F(TeamOf, TT01_TheFirstPositionGoesOutSoonAlsoFromSomeoneWhoIsStill) {
    Create(2);
    Stand(2);
    Member(2).walk.BlockGps(true);
    team.Advance(120);
    ASSERT_TRUE(Device(1).Row(2).was_heard);
    ASSERT_FALSE(Device(1).Row(2).has_position);
    Member(2).walk.BlockGps(false);
    team.Advance(60);
    EXPECT_TRUE(Device(1).Row(2).has_position);
}

// After 18 hours the two bytes for the age are full.
TEST_F(TeamOf, TT01_AVeryOldPositionDoesNotBecomeNew) {
    Create(2);
    StandAll();
    team.Advance(120);
    Member(2).walk.BlockGps(true);
    team.Advance(1);
    team.net.Advance(20 * 3600 * kSecond);
    team.Advance(11);
    EXPECT_LE(Device(1).Row(2).heard_ago, 11U);
    EXPECT_GE(Device(1).Row(2).age, TeamMessage::kMostAge);
}

// TT-02

// Someone in the setup of another device only. Their messages have no name here.
TEST_F(TeamOf, TT02_AMemberThatIsNotInTheListIsRefused) {
    Create(3);
    const auto setup = SetupMessage(1, key, {"Anna", "Bram"});
    ASSERT_EQ(Device(1).SetUp(setup.data(), setup.size()), Team::SetupStatus::kOk);
    team.Advance(120);
    EXPECT_GT(Device(1).Refused(TeamSeal::Result::kNotOurs), 0U);
    EXPECT_TRUE(Device(1).Row(2).was_heard);
    EXPECT_FALSE(Device(1).Row(3).was_heard);
}

TEST_F(TeamOf, TT02_ARecordedMessageIsRefusedAlsoAfterARestart) {
    Create(3);
    team.Advance(300);
    const device_kit::Message recorded = LastOf(2).message;
    const auto refused = [&] { return Device(3).Refused(TeamSeal::Result::kRepeated); };
    const TeamRow before = Device(3).Row(2);
    Member(2).SwitchOff();
    team.Advance(120);
    EXPECT_EQ(refused(), 0U);
    team.net.Intrude(recorded);
    team.Advance(0.05);
    EXPECT_EQ(refused(), 1U);
    EXPECT_GE(Device(3).Row(2).heard_ago, before.heard_ago + 119);
    Member(3).SwitchOff();
    ASSERT_TRUE(Member(3).SwitchOn());
    team.net.Intrude(recorded);
    team.Advance(0.05);
    EXPECT_EQ(refused(), 1U);
    EXPECT_FALSE(Device(3).Row(2).was_heard);
}

TEST_F(TeamOf, TT02_AChangedMessageChangesNothing) {
    Create(2);
    team.Advance(200);
    device_kit::Message message = team.net.Transmissions().back().message;
    message.bytes[12] ^= 1U;
    const std::uint32_t before = Device(1).Refused(TeamSeal::Result::kNotOurs);
    team.net.Intrude(message);
    team.Advance(0.05);
    EXPECT_EQ(Device(1).Refused(TeamSeal::Result::kNotOurs), before + 1);
}

// The power fails at any byte that is written to the three parts of the flash.
TEST_F(TeamOf, TT02_APowerCutDuringSetupLeavesATeamOrNone) {
    Create(2);
    const std::vector<std::string> others{"Xena", "Yara", "Zoe"};
    device_kit::RadioKey other_key = key;
    other_key[0] ^= 0xFFU;
    const auto setup = SetupMessage(3, other_key, others);
    for (const auto flash : {&SimulatedMember::keys, &SimulatedMember::memory,
                             &SimulatedMember::setup}) {
        for (std::size_t steps = 0; steps < 400; steps += 3) {
            SimulatedMember member(team.net, 1, static_cast<std::uint32_t>(steps), kFull,
                                   HostSha256, device_kit::PsaAes256Gcm());
            ASSERT_TRUE(member.SwitchOn());
            const auto first = SetupMessage(2, key, names);
            ASSERT_EQ(member.Team().SetUp(first.data(), first.size()), Team::SetupStatus::kOk);
            (member.*flash).CutPowerAfter(steps);
            try {
                member.Team().SetUp(setup.data(), setup.size());
            } catch (const PowerCut&) {
            }
            member.SwitchOff();
            ASSERT_TRUE(member.SwitchOn());
            const std::uint8_t count = member.Team().Count();
            ASSERT_TRUE(count == 0 || count == 2 || count == 3);
            if (count > 0) {
                ASSERT_EQ(member.Team().Own(), count == 2 ? 2 : 3);
                ASSERT_STREQ(member.Team().Row(1).name, count == 2 ? "Anna" : "Xena");
            }
            ASSERT_EQ(member.Team().SetUp(setup.data(), setup.size()), Team::SetupStatus::kOk);
            ASSERT_EQ(member.Team().Count(), 3);
        }
    }
}

// TT-03

TEST_F(TeamOf, TT03_MovingDevicesSendEveryMinuteAndStayWithinTheLimit) {
    Create(8);
    Stand(5);
    team.Advance(2.5 * kHour);
    const std::uint64_t end = team.net.Now();
    const std::uint64_t limit = 3600 * kSecond * device_kit::kDutyCyclePermille / 1000;
    for (std::size_t number = 1; number <= 8; ++number) {
        const bool is_still = number == 5 || (number == 1 && !board::kParts.gps);
        EXPECT_LE(team.net.LongestSilence(number - 1, 0, end), (is_still ? 5 : 1) * kMinute)
            << "number " << number;
        EXPECT_LE(team.net.BusiestHour(number - 1), limit);
        EXPECT_GT(Device(number).SavedAirtime(), 4 * Device(number).Airtime());
    }
    // Number 5 sends less than half as often.
    EXPECT_LT(2 * SentBy(5), SentBy(4));
    EXPECT_EQ(Collisions(), 0U);
}

TEST_F(TeamOf, TT03_WhoStartsToWalkSendsWithinAMinute) {
    Create(2);
    Stand(2);
    team.Advance(400);
    const std::size_t before = SentBy(2);
    Member(2).walk.SetStanding(false);
    EXPECT_LE(Until([&] { return SentBy(2) > before; }, 100), 60);
}

// Nothing is saved up after a start, so this is the hardest moment.
TEST_F(TeamOf, TT03_RestartingAllTheTimeStaysWithinTheLimitToo) {
    Create(2);
    for (int i = 0; i < 90; ++i) {
        team.Advance(45);
        Member(2).SwitchOff();
        ASSERT_TRUE(Member(2).SwitchOn());
    }
    EXPECT_GT(SentBy(2), 0U);
    EXPECT_LE(team.net.BusiestHour(1), 3600 * kSecond * device_kit::kDutyCyclePermille / 1000);
}

TEST_F(TeamOf, TT03_NoCollisionsForFourHoursAfterEveryoneLostGps) {
    Create(8);
    team.Advance(120);
    for (const auto& member : team.members) {
        member->walk.BlockGps(true);
    }
    team.Advance(4 * kHour);
    EXPECT_EQ(Collisions(), 0U);
}

// The one that still has GPS keeps the others in step, for as long as it is heard.
TEST_F(TeamOf, TT03_OneDeviceWithGpsKeepsTheTeamInStep) {
    Create(4);
    for (const auto& member : team.members) {
        member->crystal_error *= 10;
    }
    team.Advance(120);
    for (std::size_t number = 2; number <= 4; ++number) {
        Member(number).walk.BlockGps(true);
    }
    if (!board::kParts.gps) {
        Member(2).walk.BlockGps(false);
    }
    team.Advance(5 * kHour);
    EXPECT_EQ(Collisions(), 0U);
}

TEST_F(TeamOf, TT03_ADeviceThatNeverHadGpsFindsItsTurn) {
    Create(4);
    Member(3).walk.BlockGps(true);
    Member(3).SwitchOff();
    team.Advance(333.35);
    ASSERT_TRUE(Member(3).SwitchOn());
    EXPECT_EQ(Device(3).Time(), TimeLevel::kNone);
    team.Advance(200);
    EXPECT_EQ(Device(3).Time(), TimeLevel::kKept);
    const std::uint64_t phase = LastOf(3).start % SlotClock::kCycle;
    EXPECT_NEAR(static_cast<double>(phase),
                static_cast<double>(SlotClock::StartOf(3, Device(3).Airtime())), 110'000);
    const std::size_t before = Collisions();
    team.Advance(1800);
    EXPECT_EQ(Collisions(), before);
    EXPECT_TRUE(Device(2).Row(3).was_heard);
}

TEST_F(TeamOf, TT03_ARadioThatFailsIsTriedAgain) {
    Create(2);
    team.Advance(200);
    Member(2).radio.fail_sends = 2;
    const std::size_t before = SentBy(2);
    team.Advance(100);
    EXPECT_GT(SentBy(2), before);
    EXPECT_LE(Device(1).Row(2).heard_ago, 60U);
}

// The processor was busy and comes too late. Its message would reach into the next slot.
TEST_F(TeamOf, TT03_WhoIsTooLateWaitsForTheNextRound) {
    Create(3);
    team.Advance(600);
    Device(2).Call();
    Until([&] { return team.net.Now() % SlotClock::kCycle == 1'300'000; }, 11);
    const std::size_t before = SentBy(2);
    team.net.Advance(600'000);
    Member(2).Poll();
    EXPECT_EQ(SentBy(2), before);
    team.Advance(11);
    EXPECT_EQ(SentBy(2), before + 1);
}

// TT-04

// Someone who needs help often lies still.
TEST_F(TeamOf, TT04_AfterTheConfirmationThePositionStillGoesOutEveryMinute) {
    Create(2);
    Stand(2);
    team.Advance(600);
    HoldSos(2);
    team.Advance(600);
    ASSERT_EQ(Device(2).Sos(), SosState::kConfirmed);
    EXPECT_LE(team.net.LongestSilence(1, team.net.Now() - 600 * kSecond, team.net.Now()), kMinute);
}

TEST_F(TeamOf, TT04_EachCallThatArrivesIsConfirmedOnce) {
    Create(2);
    StandAll();
    team.Advance(600);
    HoldSos(2);
    ASSERT_LE(Until([&] { return Device(1).Row(2).sos == SosState::kCalling; }, 60), 11);
    team.net.Block(1, true);
    const std::size_t before = SentBy(1);
    team.Advance(100);
    EXPECT_LE(SentBy(1), before + 2) << "one answer, and perhaps its own position";
}

// The flash of number 2 fails, so after a restart it does not know that it called.
TEST_F(TeamOf, TT04_ACallIsNotForgottenWithoutAnEnd) {
    Create(2);
    team.Advance(600);
    HoldSos(2);
    team.Advance(30);
    Member(2).SwitchOff();
    Member(2).memory.EraseSector(0);
    Member(2).memory.EraseSector(device_kit::kSectorSize);
    ASSERT_TRUE(Member(2).SwitchOn());
    ASSERT_EQ(Device(2).Sos(), SosState::kNone);
    team.Advance(61);
    EXPECT_LE(Device(1).Row(2).heard_ago, 61U);
    EXPECT_EQ(Device(1).Row(2).sos, SosState::kConfirmed);
}

TEST_F(TeamOf, TT04_ACallArrivesAndStopsRepeatingOnceConfirmed) {
    Create(8);
    team.Advance(600);
    const std::size_t caller = board::kParts.sos_button ? 1 : 2;
    HoldSos(caller, 2.8);
    EXPECT_EQ(Device(caller).Sos(), SosState::kNone);
    team.Advance(1);
    HoldSos(caller);
    ASSERT_EQ(Device(caller).Sos(), SosState::kCalling);
    const auto number = static_cast<std::uint8_t>(caller);
    EXPECT_LE(Until([&] { return Device(8).Row(number).sos == SosState::kCalling; }, 60), 11);
    EXPECT_LE(Until([&] { return Device(caller).Sos() == SosState::kConfirmed; }, 60), 11);
    EXPECT_GT(Device(caller).ConfirmedBy(), 0);
    const std::size_t before = SentBy(caller);
    team.Advance(300);
    EXPECT_LE(SentBy(caller) - before, 7U) << "it still repeats the call";
    for (std::uint8_t other = 1; other <= 8; ++other) {
        if (other != number) {
            EXPECT_EQ(Device(other).Row(number).sos, SosState::kConfirmed);
        }
    }
}

TEST_F(TeamOf, TT04_ABoardWithOnlyARadioConfirmsACall) {
    Create(2);
    team.Advance(300);
    HoldSos(2);
    EXPECT_LE(Until([&] { return Device(2).Sos() == SosState::kConfirmed; }, 60), 21);
    EXPECT_EQ(Device(2).ConfirmedBy(), 1);
}

TEST_F(TeamOf, TT04_RepeatsForHoursUntilSomeoneIsInReach) {
    Create(3);
    team.Advance(900);
    team.net.Block(1, true);
    HoldSos(2);
    const std::size_t before = SentBy(2);
    team.Advance(50);
    EXPECT_GE(SentBy(2) - before, 5U) << "the airtime in reserve";
    team.Advance(2 * kHour);
    EXPECT_EQ(Device(2).Sos(), SosState::kCalling);
    const std::uint64_t now = team.net.Now();
    EXPECT_LE(team.net.LongestSilence(1, now - 1800 * kSecond, now), kMinute);
    EXPECT_LE(team.net.BusiestHour(1), 3600 * kSecond * device_kit::kDutyCyclePermille / 1000);
    team.net.Block(1, false);
    EXPECT_LE(Until([&] { return Device(2).Sos() == SosState::kConfirmed; }, 200), 70);
    EXPECT_EQ(Device(1).Row(2).sos, SosState::kCalling);
}

TEST_F(TeamOf, TT04_SurvivesLosingMostMessages) {
    Create(8);
    team.Advance(600);
    team.net.SetLoss(0.7);
    HoldSos(3);
    EXPECT_LE(Until([&] { return Device(3).Sos() == SosState::kConfirmed; }, 600), 180);
}

TEST_F(TeamOf, TT04_ACallSendsTheLastPositionWithItsAge) {
    Create(2);
    team.Advance(300);
    Member(2).walk.BlockGps(true);
    team.Advance(200);
    HoldSos(2);
    team.Advance(12);
    const TeamRow row = Device(1).Row(2);
    EXPECT_NE(row.sos, SosState::kNone);
    ASSERT_TRUE(row.has_position);
    EXPECT_NEAR(row.age, 212, 5);
}

TEST_F(TeamOf, TT04_ASecondHoldEndsTheCallForEveryone) {
    Create(3);
    team.Advance(600);
    HoldSos(2);
    team.Advance(30);
    ASSERT_EQ(Device(3).Row(2).sos, SosState::kConfirmed);
    // Number 3 misses the end.
    team.net.Block(2, true);
    HoldSos(2);
    EXPECT_EQ(Device(2).Sos(), SosState::kEnded);
    team.Advance(30);
    EXPECT_EQ(Device(1).Row(2).sos, SosState::kEnded);
    EXPECT_EQ(Device(3).Row(2).sos, SosState::kConfirmed);
    team.net.Block(2, false);
    team.Advance(61);
    EXPECT_EQ(Device(3).Row(2).sos, SosState::kEnded);
}

// A confirmation that arrives late belongs to the call before. It must not stop the new one.
TEST_F(TeamOf, TT04_AnOldConfirmationDoesNotStopANewCall) {
    Create(2);
    team.Advance(600);
    HoldSos(2);
    ASSERT_LE(Until([&] { return Device(1).Row(2).sos == SosState::kCalling; }, 60), 11);
    team.net.Block(1, true);
    const std::size_t before = SentBy(1);
    ASSERT_LE(Until([&] { return SentBy(1) > before; }, 60), 11);
    const device_kit::Message confirmation = team.net.Transmissions().back().message;
    HoldSos(2);
    team.Advance(1);
    HoldSos(2);
    ASSERT_EQ(Device(2).Sos(), SosState::kCalling);
    team.net.Block(1, false);
    team.net.Intrude(confirmation);
    Member(2).Poll();
    EXPECT_EQ(Device(2).Row(1).heard_ago, 0U) << "it was accepted as a message";
    EXPECT_EQ(Device(2).Sos(), SosState::kCalling);
}

TEST_F(TeamOf, TT04_ACallGoesOnAfterAPowerCut) {
    Create(3);
    team.Advance(600);
    team.net.Block(1, true);
    HoldSos(2);
    team.Advance(20);
    Member(2).SwitchOff();
    ASSERT_TRUE(Member(2).SwitchOn());
    EXPECT_EQ(Device(2).Sos(), SosState::kCalling);
    team.net.Block(1, false);
    EXPECT_LE(Until([&] { return Device(2).Sos() == SosState::kConfirmed; }, 120), 70);
    Member(2).SwitchOff();
    ASSERT_TRUE(Member(2).SwitchOn());
    EXPECT_EQ(Device(2).Sos(), SosState::kConfirmed);
}

TEST_F(TeamOf, TT04_ConfirmingLeavesAirtimeForAnOwnCall) {
    Create(2);
    team.Advance(300);
    // Number 2 sends, and hears nothing back.
    HoldSos(2);
    for (int i = 0; i < 360; ++i) {
        team.net.Block(0, Device(1).SavedAirtime() == 0);
        Device(2).EndCall();
        Device(2).Call();
        team.Advance(10);
        ASSERT_GE(Device(1).SavedAirtime() + 1000, Device(1).Airtime());
    }
}

TEST_F(TeamOf, TT04_TwoCallsAreBothConfirmed) {
    Create(3);
    team.Advance(600);
    Member(2).is_sos_down = true;
    HoldSos(3);
    Member(2).is_sos_down = false;
    EXPECT_LE(Until(
                  [&] {
                      return Device(2).Sos() == SosState::kConfirmed &&
                             Device(3).Sos() == SosState::kConfirmed;
                  },
                  100),
              31);
}

}  // namespace
