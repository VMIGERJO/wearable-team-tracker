// The complete program for a board, with its drivers and simulated chips. The same tests run with the
// processor of a laptop and with the emulated one of the T-Beam Supreme (TT-15).
#include <gtest/gtest.h>

#include <algorithm>
#include <random>

#include "board.hpp"
#include "device_kit/psa_aes_gcm.hpp"
#include "sha256_host.hpp"
#include "test_support.hpp"
#include "under_test.hpp"
#include "usb_computer.hpp"

using namespace team_tracker;

namespace {

class Device : public ::testing::Test {
protected:
    Device()
        : processor(kUnderTest.make()),
          bench(*processor, team, kUnderTest.width, kUnderTest.height),
          computer(bench.cable, [this] { bench.Advance(0.3); }) {
        for (std::size_t i = 0; i < key.size(); ++i) {
            key[i] = static_cast<std::uint8_t>(i * 5 + 1);
        }
    }

    // What the program says about its memory and speed, for the report.
    void TearDown() override {
        for (const std::string& note : bench.notes) {
            std::printf("%s\n", note.c_str());
        }
    }

    void Start() {
        bench.PowerOn();
        bench.Until([this] { return Joined().find("Team tracker") != std::string::npos; },
                    kUnderTest.longest_start);
        ExpectShown("Team tracker");
    }
    void Close() {
        bench.Next();
        bench.Until([this] { return !bench.screen.Shows("Team tracker"); }, 6);
    }
    // This device is the first.
    void AddTeam(const std::vector<std::string>& names) {
        for (std::size_t i = 1; i < names.size(); ++i) {
            team.members.push_back(std::make_unique<SimulatedMember>(
                team.net, team.net.AddRadio(), 50 + static_cast<std::uint32_t>(i),
                Parts{true, true, true, true, true, true}, HostSha256, device_kit::PsaAes256Gcm()));
            SimulatedMember& member = *team.members.back();
            member.walk.StartAt(200.0 * static_cast<double>(i));
            ASSERT_TRUE(member.SwitchOn());
            const auto setup = SetupMessage(static_cast<std::uint8_t>(i + 1), key, names);
            ASSERT_EQ(member.Team().SetUp(setup.data(), setup.size()), Team::SetupStatus::kOk);
        }
        ASSERT_TRUE(computer.Ask(Ask::kSetUpTeam, SetupMessage(1, key, names)));
    }
    // Short presses until this is on the screen.
    void GoTo(const std::string& text) {
        bench.Next();  // it may be dark
        for (int i = 0; i < 12 && Joined().find(text) == std::string::npos; ++i) {
            bench.Next();
            bench.Advance(kUnderTest.is_paper ? 5 : 0.5);
        }
        ExpectShown(text);
    }
    // All rows, with spaces between them.
    std::string Joined() const {
        std::string out;
        for (const std::string& row : bench.screen.Rows()) {
            out += out.empty() || out.back() == ' ' ? row : " " + row;
        }
        return out;
    }
    void ExpectShown(const std::string& text) {
        EXPECT_NE(Joined().find(text), std::string::npos) << text << " is not in:\n"
                                                          << bench.screen.Text();
    }
    // Ends the walk, and reads all of it over USB.
    void EndAndCopy(Collector& walk) {
        std::vector<Computer::Walk> walks = computer.Walks();
        EXPECT_FALSE(walks.empty());
        if (walks.empty()) {
            return;
        }
        EXPECT_TRUE(computer.Ask(Ask::kEndWalk, walks.back().number));
        for (const Computer::Walk& one : computer.Walks()) {
            std::uint32_t next = one.first;
            Bytes copied;
            EXPECT_TRUE(computer.CopyWalk(one, next, copied));
            EXPECT_EQ(copied.size(), one.slots * 32);
            for (std::size_t at = 0; at + 32 <= copied.size(); at += 32) {
                device_kit::SlotBytes slot{};
                std::copy_n(copied.begin() + static_cast<std::ptrdiff_t>(at), 32, slot.begin());
                walk.OnSlot(slot);
            }
        }
    }

    SimulatedTeam team{1};
    std::unique_ptr<Processor> processor;
    Bench bench;
    Computer computer;
    device_kit::RadioKey key;
};

TEST_F(Device, TT16_StartsWithAllPartsAndNamesWhatTheBoardLacks) {
    Start();
    EXPECT_EQ(Joined().find("broken"), std::string::npos) << bench.screen.Text();
    EXPECT_EQ(Joined().find("No compass") != std::string::npos, !board::kParts.compass);
    EXPECT_EQ(Joined().find("No step sensor") != std::string::npos, !board::kParts.motion_sensor);
    Close();
    GoTo("Battery 3.91V");
    ExpectShown(" sat");
    ExpectShown("Radio   team?");
    EXPECT_EQ(bench.starts.size(), 1U);
}

TEST_F(Device, TT16_GoesOnWithoutThePartsThatDoNotAnswer) {
    bench.broken = {"gps", "radio"};
    if (board::kParts.motion_sensor) {
        bench.broken.insert({"motion", "magnet"});
    }
    Start();
    ExpectShown("GPS broken: no track");
    if (board::kParts.motion_sensor) {
        ExpectShown("Step sensor broken: needs GPS all the time");
        ExpectShown("Compass broken: arrow only when walking");
    }
    Close();
    ASSERT_TRUE(computer.Ask(Ask::kSetUpTeam, SetupMessage(1, key, {"Anna", "Bram"})));
    GoTo("Radio   broken");
    EXPECT_EQ(bench.sent, 0U);
    EXPECT_EQ(bench.starts.size(), 1U);
}

TEST_F(Device, TT16_TellsWhenOnlyTheCompassDoesNotAnswer) {
    if (!board::kParts.compass) {
        GTEST_SKIP() << board::kName << " has no compass";
    }
    bench.broken = {"magnet"};
    Start();
    ExpectShown("Compass broken: arrow only when walking");
    EXPECT_EQ(Joined().find("Step sensor broken"), std::string::npos) << bench.screen.Text();
}

TEST_F(Device, TT16_BringsAStuckChipBackByItsPower) {
    if (!board::kParts.compass) {
        GTEST_SKIP() << board::kName << " has no power chip";
    }
    bench.broken = {"magnet-stuck"};
    Start();
    EXPECT_EQ(Joined().find("broken"), std::string::npos) << bench.screen.Text();
}

TEST_F(Device, TT15_FindsTheScreenAtItsOtherAddress) {
    if (!board::kParts.compass) {
        GTEST_SKIP() << board::kName << " has one kind of screen";
    }
    bench.broken = {"screen-at-3d"};
    Start();
    EXPECT_EQ(Joined().find("broken"), std::string::npos) << bench.screen.Text();
}

TEST_F(Device, TT16_WorksWithoutAScreen) {
    bench.broken = {"screen"};
    bench.PowerOn();
    bench.Advance(8);
    ASSERT_NO_FATAL_FAILURE(AddTeam({"Anna", "Bram"}));
    bench.Advance(100);
    EXPECT_TRUE(team.members[0]->Team().Row(1).has_position);
    EXPECT_EQ(bench.screen.refreshes, 0);
}

TEST_F(Device, TT01_ATeamSeesEachOther) {
    Start();
    Close();
    ASSERT_NO_FATAL_FAILURE(AddTeam({"Anna", "Bram", "Cleo", "Daan"}));
    bench.Advance(130);
    GoTo("Bram");
    ExpectShown("Cleo");
    ExpectShown("Daan");
    EXPECT_EQ(Joined().find("not heard"), std::string::npos) << bench.screen.Text();
    for (const auto& member : team.members) {
        const TeamRow row = member->Team().Row(1);
        ASSERT_TRUE(row.has_position);
        EXPECT_LT(row.age, 60U) << "TT-03";
        const Place shown = ToPlace(row.position);
        const Place real = bench.walk.TruePlace();
        // It walked on since.
        EXPECT_LT(std::hypot(shown.east - real.east, shown.north - real.north), 20 + 1.5 * row.age);
    }
    EXPECT_EQ(team.net.Count(SimulatedNet::Fate::kCollided) +
                  team.net.Count(SimulatedNet::Fate::kBusy), 0U)
        << "each radio has its own turn (TT-03)";
    EXPECT_LE(team.net.BusiestHour(0, Band::kUsual), 36'000'000U) << "TT-06";
}

TEST_F(Device, TT04_CallsForHelpWithTheSosButton) {
    Start();
    Close();
    ASSERT_NO_FATAL_FAILURE(AddTeam({"Anna", "Bram"}));
    // Airtime saves up from zero after a start (TT-06), and a call needs 0.3 seconds of it.
    bench.walk.SetStanding(true);
    bench.Advance(300);
    bench.sos_down = true;
    bench.Advance(3.4);
    bench.sos_down = false;
    const double seconds = bench.Until(
        [this] { return team.members[0]->Team().Row(1).sos == SosState::kCalling; }, 60);
    EXPECT_LE(seconds, 11) << "TT-04";
    bench.Until([this] { return bench.screen.Shows("SOS"); }, 6);
    ExpectShown("SOS");
}

TEST_F(Device, TT13_TakesARouteAndGivesTheWalkWithItsMessages) {
    Start();
    Close();
    bench.walk.StartAt(0);
    ASSERT_NO_FATAL_FAILURE(AddTeam({"Anna", "Bram"}));
    ASSERT_TRUE(computer.SendRoute(RouteFile("loop.json")));
    bench.Advance(200);
    GoTo("to go");  // TT-08
    Collector walk;
    EndAndCopy(walk);
    const auto points = walk.Points();
    ASSERT_GT(points.size(), 95U);
    std::size_t with_position = 0;
    std::uint32_t steps = 0;
    for (const auto& one : points) {
        with_position += one.point.has_position && !one.point.is_estimated ? 1U : 0U;
    }
    for (const TrackPart& part : walk.parts) {
        steps += part.steps;
    }
    EXPECT_GT(with_position, 90U);
    if (board::kParts.motion_sensor) {
        EXPECT_NEAR(steps, bench.walk.TrueSteps(), bench.walk.TrueSteps() / 10.0);
    }
    // TT-18, as the radio chip told it.
    ASSERT_FALSE(walk.heard.empty());
    for (const HeardPair& pair : walk.heard) {
        for (std::size_t i = 0; i < pair.count; ++i) {
            const HeardMessage& message = pair.messages[i];
            EXPECT_EQ(message.sender, 2);
            EXPECT_TRUE(message.has_signal);
            EXPECT_LT(message.signal.strength_dbm, -30);
            EXPECT_GT(message.signal.strength_dbm, -140);
            EXPECT_EQ(message.missed == HeardMessage::kNotKnown ? 0 : message.missed, 0);
        }
    }
}

TEST_F(Device, TT10_GoesOnWithoutGpsWhenItCanCountSteps) {
    if (!board::kParts.motion_sensor) {
        GTEST_SKIP() << board::kName << " can't";
    }
    Start();
    Close();
    // The compass is set first, by turning the device (TT-02).
    GoTo("Not set yet.");
    bench.magnetic.is_turning = true;
    bench.Hold();
    bench.Until([this] { return Joined().find("Set. Hold") != std::string::npos; }, 90);
    bench.magnetic.is_turning = false;
    ExpectShown("Set. Hold");
    ASSERT_NO_FATAL_FAILURE(AddTeam({"Anna", "Bram"}));
    bench.Advance(120);
    bench.walk.BlockGps(true);
    bench.Advance(120);
    Collector walk;
    EndAndCopy(walk);
    const auto points = walk.Points();
    const auto estimated = std::count_if(points.begin(), points.end(), [](const auto& one) {
        return one.point.has_position && one.point.is_estimated;
    });
    EXPECT_GT(estimated, 50);
    EXPECT_TRUE(team.members[0]->Team().Row(1).is_estimated);
    const TrackPoint last = points.back().point;
    ASSERT_TRUE(last.has_position);
    const Place shown = ToPlace(last.position);
    const Place real = bench.walk.TruePlace();
    EXPECT_LT(std::hypot(shown.east - real.east, shown.north - real.north), last.radius + 15);
}

// The battery falls out, at any moment.
TEST_F(Device, TT14_KeepsTheWalkThroughPowerCuts) {
    std::mt19937 random(3);
    Start();
    ASSERT_NO_FATAL_FAILURE(AddTeam({"Anna", "Bram"}));
    std::vector<double> lasted;
    for (int cut = 0; cut < 5; ++cut) {
        const double seconds = 20 + static_cast<double>(random() % 400) / 10;
        bench.Advance(seconds);
        lasted.push_back(seconds);
        bench.CutPower();
        bench.PowerOn();
        bench.Advance(6);
    }
    bench.Advance(120);
    EXPECT_EQ(bench.starts.size(), 6U);
    EXPECT_TRUE(team.members[0]->Team().Row(1).has_position);
    EXPECT_LT(team.members[0]->Team().Row(1).age, 60U) << "it still knows its team";
    Collector walk;
    EndAndCopy(walk);
    const auto points = walk.Points();
    double all = 120;
    for (const double seconds : lasted) {
        all += seconds;
    }
    // At most ten seconds of points are lost at each cut.
    EXPECT_GT(2.0 * static_cast<double>(points.size()), all - 5 * 10 - 15);
}

TEST_F(Device, TT14_TheWatchdogStartsAProgramAgainThatIsStuck) {
    if (!kUnderTest.has_watchdog) {
        GTEST_SKIP() << kUnderTest.name << " has no watchdog";
    }
    Start();
    Close();
    ASSERT_NO_FATAL_FAILURE(AddTeam({"Anna", "Bram"}));
    bench.Advance(60);
    bench.hangs = true;
    bench.Until([this] { return bench.starts.size() == 2; }, 1);
    ASSERT_EQ(bench.starts.size(), 2U);
    EXPECT_GE(bench.starts[1], 5);  // one of the watchdogs
    EXPECT_LE(bench.starts[1], 7);
    bench.Advance(100);
    EXPECT_LT(team.members[0]->Team().Row(1).age, 60U);
    Collector walk;
    EndAndCopy(walk);
    EXPECT_GT(walk.Points().size(), 50U);
}

}  // namespace
