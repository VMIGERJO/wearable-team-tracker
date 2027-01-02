// A team is set up over USB, and the laptop sees what the device hears (TT-01).
#include <gtest/gtest.h>

#include <algorithm>
#include <memory>
#include <random>
#include <string>

#include "board.hpp"
#include "device_kit/psa_aes_gcm.hpp"
#include "sha256_host.hpp"
#include "simulated_team.hpp"
#include "team_tracker/exchange.hpp"
#include "usb_computer.hpp"

using namespace team_tracker;
using device_kit::kSectorSize;

namespace {

struct Seen {
    std::uint8_t flags = 0;
    std::uint8_t sos = 0;
    std::uint32_t heard_ago = 0;
    std::uint32_t age = 0;
    Position position;
    std::uint32_t radius = 0;
    std::string name;
};

class TeamOverUsb : public ::testing::Test {
protected:
    void SetUp() override {
        if (!FunctionsOf(board::kParts).exchange_over_usb) {
            GTEST_SKIP() << board::kName << " has no exchange";
        }
        for (std::uint32_t i = 0; i < 3; ++i) {
            team.members.push_back(std::make_unique<SimulatedMember>(
                team.net, team.net.AddRadio(), 50 + i, board::kParts, HostSha256,
                device_kit::PsaAes256Gcm()));
            team.members[i]->walk.StartAt(300.0 * i);
            ASSERT_TRUE(team.members[i]->SwitchOn());
        }
        for (std::size_t i = 0; i < key.size(); ++i) {
            key[i] = static_cast<std::uint8_t>(i);
        }
        ASSERT_EQ(tracker.Boot(), RecordStatus::kOk);
        exchange = std::make_unique<Exchange>(cable, tracker, guide, routes, 1,
                                              &team.members[0]->Team());
    }
    std::vector<Seen> See() {
        const auto reply = computer.Ask(Ask::kTeam);
        EXPECT_TRUE(reply);
        std::vector<Seen> out;
        std::size_t at = 4;
        for (int i = 0; i < reply->at(1); ++i) {
            const std::size_t length = reply->at(at + 20);
            out.push_back({reply->at(at),
                           reply->at(at + 1),
                           Number32(*reply, at + 2),
                           Number32(*reply, at + 6),
                           {static_cast<std::int32_t>(Number32(*reply, at + 10)),
                            static_cast<std::int32_t>(Number32(*reply, at + 14))},
                           Number32(*reply, at + 18) & 0xFFFFU,
                           std::string(reply->begin() + static_cast<std::ptrdiff_t>(at + 21),
                                       reply->begin() +
                                           static_cast<std::ptrdiff_t>(at + 21 + length))});
            at += 21 + length;
        }
        EXPECT_EQ(at, reply->size());
        return out;
    }

    SimulatedTeam team{5};
    device_kit::RadioKey key{};
    SimulatedFlash log_flash{16 * kSectorSize, 1};
    SimulatedFlash route_flash{18 * kSectorSize, 2};
    SimulatedWalk walk{1};
    SimulatedClock clock{walk};
    Tracker tracker{TrackerDevices{clock, log_flash}, HostSha256, 1};
    Guide guide;
    SafeStore routes{route_flash};
    SimulatedCable cable;
    std::unique_ptr<Exchange> exchange;
    Computer computer{cable, [this] { exchange->Poll(clock.Uptime()); }};
};

TEST_F(TeamOverUsb, TT01_TheLaptopSeesTheTeam) {
    EXPECT_TRUE(See().empty());
    const std::vector<std::string> names{"Anna", "Bram", "Twaalf bytes"};
    ASSERT_TRUE(computer.Ask(Ask::kSetUpTeam, SetupMessage(1, key, names)));
    for (std::uint8_t i = 1; i < 3; ++i) {
        const auto setup = SetupMessage(static_cast<std::uint8_t>(i + 1), key, names);
        ASSERT_EQ(team.members[i]->Team().SetUp(setup.data(), setup.size()),
                  Team::SetupStatus::kOk);
    }
    team.Advance(200);
    team.members[1]->Team().Call();
    team.Advance(12);
    const auto seen = See();
    ASSERT_EQ(seen.size(), 3U);
    const Team& own = team.members[0]->Team();
    for (std::uint8_t number = 1; number <= 3; ++number) {
        const Seen& one = seen[number - 1U];
        EXPECT_EQ(one.name, names[number - 1U]);
        EXPECT_EQ(one.flags, 3);
        EXPECT_EQ(one.position, own.Row(number).position);
        EXPECT_EQ(one.age, own.Row(number).age);
        EXPECT_EQ(one.heard_ago, own.Row(number).heard_ago);
    }
    EXPECT_NE(seen[1].sos, 0);
    EXPECT_EQ(seen[2].sos, 0);
}

TEST_F(TeamOverUsb, TT10_TheLaptopSeesWhichPositionIsAnEstimate) {
    if (!FunctionsOf(board::kParts).continue_without_gps) {
        GTEST_SKIP() << board::kName << " makes no estimates";
    }
    ASSERT_TRUE(computer.Ask(Ask::kSetUpTeam, SetupMessage(1, key, {"Anna", "Bram"})));
    team.Advance(200);
    team.members[0]->walk.BlockGps(true);
    team.Advance(100);
    const auto seen = See();
    ASSERT_EQ(seen.size(), 2U);
    EXPECT_EQ(seen[0].flags, 7);
    EXPECT_EQ(seen[0].radius, team.members[0]->Team().Row(1).radius);
    EXPECT_GT(seen[0].radius, 15U);
}

TEST_F(TeamOverUsb, TT01_ATeamThatCannotBeReadLeavesTheOldOne) {
    ASSERT_TRUE(computer.Ask(Ask::kSetUpTeam, SetupMessage(1, key, {"Anna", "Bram"})));
    EXPECT_FALSE(computer.Ask(Ask::kSetUpTeam, SetupMessage(4, key, {"Xena", "Yara"})));
    EXPECT_EQ(computer.refusal, static_cast<int>(Refusal::kNoTeam));
    EXPECT_FALSE(computer.Ask(Ask::kSetUpTeam));
    EXPECT_EQ(computer.refusal, static_cast<int>(Refusal::kNoTeam));
    ASSERT_EQ(See().size(), 2U);
    EXPECT_EQ(See()[0].name, "Anna");
}

TEST_F(TeamOverUsb, TT02_TheKeyNeverComesBack) {
    ASSERT_TRUE(computer.Ask(Ask::kSetUpTeam, SetupMessage(1, key, {"Anna", "Bram"})));
    const auto reply = computer.Ask(Ask::kTeam);
    ASSERT_TRUE(reply);
    EXPECT_EQ(std::search(reply->begin(), reply->end(), key.begin(), key.begin() + 8),
              reply->end());
}

TEST_F(TeamOverUsb, TT01_ABoardWithoutATeamRefusesTheQuestion) {
    Exchange without(cable, tracker, guide, routes, 1);
    Computer other(cable, [&] { without.Poll(0); });
    EXPECT_FALSE(other.Ask(Ask::kTeam));
    EXPECT_EQ(other.refusal, static_cast<int>(Refusal::kUnknown));
}

TEST_F(TeamOverUsb, TT01_AnyMessageDoesNoHarm) {
    std::mt19937 random(7);
    for (int i = 0; i < 3000; ++i) {
        Bytes data = SetupMessage(1, key, {"Anna", "Bram"});
        for (int changes = 0; changes < 3; ++changes) {
            data[random() % data.size()] = static_cast<std::uint8_t>(random());
        }
        data.resize(random() % 4 == 0 ? random() % 200 : data.size());
        computer.Ask(static_cast<Ask>(8 + random() % 2), data);
        See();
    }
}

}  // namespace
