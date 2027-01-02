// The complete device with its screen and buttons, on both sizes of screen (TT-01, TT-08, TT-16,
// TT-17). The tests read the letters back from the dots.
#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstdio>
#include <random>

#include "board.hpp"
#include "device_kit/psa_aes_gcm.hpp"
#include "sha256_host.hpp"
#include "simulated_wearable.hpp"
#include "team_tracker/crc32.hpp"
#include "test_support.hpp"

using namespace team_tracker;
using Page = Pages::Page;

namespace {

struct Size {
    const char* name;
    int width;
    int height;
    bool is_paper;
};
void PrintTo(const Size& size, std::ostream* out) { *out << size.name; }
const Size kOled{"Oled", 128, 64, false};
const Size kPaper{"Paper", 176, 192, true};

class OnScreen : public ::testing::TestWithParam<Size> {
protected:
    void SetUp() override {
        if (!board::kParts.screen) {
            GTEST_SKIP() << board::kName << " has no screen";
        }
        Create(board::kParts);
    }
    void Create(const Parts& parts) {
        device.reset();
        team = std::make_unique<SimulatedTeam>(1);
        const Size& size = GetParam();
        device = std::make_unique<SimulatedWearable>(*team, parts, size.width, size.height,
                                                     size.is_paper, HostSha256,
                                                     device_kit::PsaAes256Gcm());
    }
    // Names of the whole team. This device is the first.
    void AddTeam(const std::vector<std::string>& names) {
        device_kit::RadioKey key{1, 2, 3};
        for (std::size_t i = 1; i < names.size(); ++i) {
            team->members.push_back(std::make_unique<SimulatedMember>(
                team->net, team->net.AddRadio(), 50 + static_cast<std::uint32_t>(i),
                Parts{true, true, true, true, true, true}, HostSha256, device_kit::PsaAes256Gcm()));
            SimulatedMember& member = *team->members.back();
            member.walk.StartAt(200.0 * static_cast<double>(i));
            ASSERT_TRUE(member.SwitchOn());
            const auto setup = SetupMessage(static_cast<std::uint8_t>(i + 1), key, names);
            ASSERT_EQ(member.Team().SetUp(setup.data(), setup.size()), Team::SetupStatus::kOk);
        }
        const auto setup = SetupMessage(1, key, names);
        ASSERT_EQ(device->Device().Mates().SetUp(setup.data(), setup.size()),
                  Team::SetupStatus::kOk);
    }
    void Calibrate() {
        device->magnetic.is_turning = true;
        device->Device().Magnet().Begin();
        team->Advance(40);
        device->magnetic.is_turning = false;
    }
    // Short presses until this page is there.
    void GoTo(Page page) {
        for (int i = 0; i < 14; ++i) {
            if (device->Device().Display().Current() == page) {
                Settle();
                return;
            }
            device->Next();
        }
        FAIL() << "the page never came. Shown:\n" << device->screen.Text();
    }
    // Paper takes its time.
    void Settle() { team->Advance(GetParam().is_paper ? 5 : 1); }
    void WaitFor(const std::string& text) {
        for (int i = 0; i < 70 && !device->screen.Shows(text); ++i) {
            team->Advance(1);
        }
        ExpectShown(text);
    }
    std::string Shown() const { return device->screen.Text(); }
    // Without line ends, so that it does not matter where a line is broken.
    std::string Joined() const {
        std::string text = Shown();
        std::string out;
        for (const char letter : text) {
            if (letter != '\n') {
                out += letter;
            } else if (!out.empty() && out.back() != ' ') {
                out += ' ';
            }
        }
        return out;
    }
    void ExpectShown(const std::string& text) {
        EXPECT_NE(Joined().find(text), std::string::npos) << text << " is not in:\n" << Shown();
    }
    void LoadRoute() {
        const std::string text = RouteFile("loop.json");
        ASSERT_EQ(device->Device().Way().Load(text.data(), text.size()), RouteStatus::kOk);
    }

    std::unique_ptr<SimulatedTeam> team;
    std::unique_ptr<SimulatedWearable> device;
};

TEST_P(OnScreen, TT16_TheFirstThingItSaysIsWhatIsMissing) {
    device->PowerOn();
    Settle();
    ExpectShown("Team tracker");
    if (board::kParts.compass && board::kParts.motion_sensor) {
        ExpectShown("Compass not set: arrow only when walking");
    } else {
        ExpectShown("No compass: arrow only when walking");
        ExpectShown("No step sensor: needs GPS all the time");
    }
}

TEST_P(OnScreen, TT16_EveryMixOfMissingPartsKeepsWorkingAndIsNamed) {
    for (int mix = 0; mix < 8; ++mix) {
        SCOPED_TRACE(mix);
        Parts parts{(mix & 1) != 0, (mix & 2) != 0, (mix & 4) != 0, true, true, true};
        Create(parts);
        device->PowerOn();
        Settle();
        EXPECT_EQ(Joined().find("No GPS") != std::string::npos, !parts.gps);
        EXPECT_EQ(Joined().find("No step sensor") != std::string::npos, !parts.motion_sensor);
        const bool says_compass = Joined().find("No compass") != std::string::npos;
        EXPECT_EQ(says_compass, !parts.compass) << Shown();
        ASSERT_NO_FATAL_FAILURE(AddTeam({"Anna", "Bram"}));
        team->Advance(130);
        EXPECT_EQ(device->Device().Track().Here().has_position, parts.gps);
        EXPECT_EQ(device->Device().Track().Steps() > 100, parts.motion_sensor);
        EXPECT_TRUE(device->Device().Mates().Row(2).has_position);
        EXPECT_EQ(device->Device().Stored(), RecordStatus::kOk);
        device->Next();  // puts the screen on
        ASSERT_NO_FATAL_FAILURE(GoTo(Page::kStatus));
        EXPECT_EQ(Joined().find("GPS     none") != std::string::npos, !parts.gps) << Shown();
        EXPECT_EQ(Joined().find("Steps   none") != std::string::npos, !parts.motion_sensor);
        EXPECT_EQ(Joined().find("Compass none") != std::string::npos, !parts.compass) << Shown();
    }
}

TEST_P(OnScreen, TT16_APartThatDoesNotAnswerIsCalledBroken) {
    Create({true, true, true, true, true, true});
    device->broken.magnetic = true;
    device->PowerOn();
    Settle();
    ExpectShown("Compass broken: arrow only when walking");
    EXPECT_FALSE(device->screen.Shows("Step sensor"));
    ASSERT_NO_FATAL_FAILURE(LoadRoute());
    team->Advance(60);
    EXPECT_TRUE(device->Device().Track().Here().has_position);
    EXPECT_GT(device->Device().Track().Steps(), 50U);
    device->broken = {};
    device->broken.gps = device->broken.motion = true;
    device->PowerOn();
    Settle();
    ExpectShown("GPS broken: no track");
    ExpectShown("Step sensor broken: needs GPS all the time");
    ExpectShown("Compass broken");  // it can't tell which way is up
}

TEST_P(OnScreen, TT16_TheStatusPageTellsHowEachPartIs) {
    device->PowerOn();
    device->Close();
    ASSERT_NO_FATAL_FAILURE(AddTeam({"Anna", "Bram"}));
    team->Advance(20);
    device->Next();
    ASSERT_NO_FATAL_FAILURE(GoTo(Page::kStatus));
    ExpectShown(" sat");
    ExpectShown("Radio   ok");
    ExpectShown("Memory  0%");
    ExpectShown("Battery 3.91V");
    if (board::kParts.compass) {
        ExpectShown("Compass to set");
    }
}

TEST_P(OnScreen, TT01_ShowsNameDistanceDirectionAndAgeOfEightTeammates) {
    device->PowerOn();
    device->Close();
    const std::vector<std::string> names{"Anna", "Bram", "Cl\u00e9o", "Daan", "Elif",
                                         "Finn", "Gita", "Hugo", "Iris-Maria12"};
    ASSERT_NO_FATAL_FAILURE(AddTeam(names));
    team->Advance(130);
    device->Next();
    ASSERT_NO_FATAL_FAILURE(GoTo(Page::kTeam));
    std::string all = Shown();
    if (GetParam().is_paper) {
        device->Next();
        Settle();
        ASSERT_EQ(device->Device().Display().Current(), Page::kTeam);
        all += Shown();
    }
    for (const char* name : {"Bram", "Cleo", "Daan", "Elif", "Finn", "Gita", "Hugo", "Iris-Mar"}) {
        EXPECT_NE(all.find(name), std::string::npos) << name << " is not in\n" << all;
    }
    const TeamRow row = device->Device().Mates().Row(2);
    ASSERT_TRUE(row.has_distance);
    // The team walked on since the picture.
    int distance = 0;
    std::array<char, 4> direction{};
    int age = 0;
    if (GetParam().is_paper) {
        ASSERT_EQ(std::sscanf(all.c_str(), "Bram %ds %dm %3[NESW]", &age, &distance, direction.data()), 3) << all;
    } else {
        ASSERT_EQ(std::sscanf(all.c_str(), "Bram %dm %3[NESW] %ds", &distance, direction.data(), &age), 3) << all;
    }
    EXPECT_NEAR(distance, row.distance, 25);
    EXPECT_STREQ(direction.data(), Words().Direction(row.direction).Text());
    EXPECT_NEAR(age, static_cast<int>(row.age), 12);
}

TEST_P(OnScreen, TT01_TheAgeOnTheScreenGoesOn) {
    device->PowerOn();
    device->Close();
    ASSERT_NO_FATAL_FAILURE(AddTeam({"Anna", "Bram"}));
    team->Advance(100);
    team->members[0]->SwitchOff();
    team->Advance(600);
    device->Next();
    ASSERT_NO_FATAL_FAILURE(GoTo(Page::kTeam));
    EXPECT_TRUE(device->screen.Shows("10m") || device->screen.Shows("11m")) << Shown();
}

TEST_P(OnScreen, TT08_ShowsTheNextTurnWithItsDistanceAndWarnsOffTheRoute) {
    device->PowerOn();
    device->Close();
    device->walk.StartAt(0);
    ASSERT_NO_FATAL_FAILURE(LoadRoute());
    if (board::kParts.compass) {
        Calibrate();
    }
    team->Advance(30);
    device->Next();
    ASSERT_NO_FATAL_FAILURE(GoTo(Page::kGuide));
    Guidance guidance;
    ASSERT_TRUE(device->Device().Way().Get(guidance));
    ASSERT_FALSE(guidance.is_off);
    ExpectShown(NameOf(guidance.next));
    ExpectShown("in ");
    ExpectShown("to go");
    EXPECT_GT(std::count(device->screen.Shown().begin(), device->screen.Shown().end(), true), 700)
        << "there should be an arrow:\n" << device->screen.Picture();

    team->Advance(60);  // the screen goes dark
    EXPECT_EQ(device->Device().Display().IsOn(), GetParam().is_paper);
    device->walk.Steer(device->walk.TrueDirection() + 90);
    double seconds = 0;
    while (!(device->Device().Way().Get(guidance) && guidance.is_off) && seconds < 120) {
        team->Advance(1);
        ++seconds;
    }
    ASSERT_TRUE(guidance.is_off);
    Settle();
    EXPECT_TRUE(device->Device().Display().IsOn()) << "TT-17: a warning puts the screen on";
    ExpectShown("OFF ROUTE ");
    EXPECT_TRUE(device->screen.IsInverted(0));
}

TEST_P(OnScreen, TT17_TheScreenGoesDarkAndAButtonOnlyWakesIt) {
    if (GetParam().is_paper) {
        GTEST_SKIP() << "paper keeps its picture without power";
    }
    device->PowerOn();
    device->Close();
    const Page page = device->Device().Display().Current();
    team->Advance(29);
    EXPECT_TRUE(device->screen.is_on);
    team->Advance(3);
    EXPECT_FALSE(device->screen.is_on);
    const int refreshes = device->screen.refreshes;
    team->Advance(60);
    EXPECT_EQ(device->screen.refreshes, refreshes);
    device->Next();
    EXPECT_TRUE(device->screen.is_on);
    EXPECT_EQ(device->Device().Display().Current(), page);
    device->Next();
    EXPECT_NE(device->Device().Display().Current(), page);
}

// A panel lasts about a million pictures, and flashes at each one.
TEST_P(OnScreen, TT17_PaperIsDrawnAtMostOnceAMinuteByItself) {
    if (!GetParam().is_paper) {
        GTEST_SKIP() << "only for paper";
    }
    device->PowerOn();
    device->Close();
    ASSERT_NO_FATAL_FAILURE(AddTeam({"Anna", "Bram"}));
    ASSERT_NO_FATAL_FAILURE(GoTo(Page::kTeam));
    const int before = device->screen.refreshes;
    team->Advance(3600);
    EXPECT_LE(device->screen.refreshes - before, 61);
    EXPECT_GE(device->screen.refreshes - before, 50);
}

TEST_P(OnScreen, TT04_TheCallForHelpOfATeammateComesUpByItself) {
    device->PowerOn();
    device->Close();
    ASSERT_NO_FATAL_FAILURE(AddTeam({"Anna", "Bram", "Cleo"}));
    team->Advance(100);
    EXPECT_EQ(device->Device().Display().IsOn(), GetParam().is_paper);
    team->members[1]->Team().Call();
    WaitFor("SOS Cleo");
    EXPECT_TRUE(device->Device().Display().IsOn());
    // Nobody looks. It lights up again every minute.
    team->Advance(50);
    EXPECT_EQ(device->Device().Display().IsOn(), GetParam().is_paper);
    team->Advance(15);
    EXPECT_TRUE(device->Device().Display().IsOn());
    ExpectShown("SOS Cleo");
    ExpectShown(" ago");
    ExpectShown("m ");
    device->Next();
    Settle();
    EXPECT_FALSE(device->screen.Shows("SOS Cleo"));
    // The same call does not come back, and a new one does.
    team->Advance(120);
    EXPECT_FALSE(device->screen.Shows("SOS Cleo"));
    team->members[1]->Team().EndCall();
    team->Advance(120);
    team->members[1]->Team().Call();
    WaitFor("SOS Cleo");
}

TEST_P(OnScreen, TT04_TheOwnCallShowsWhetherSomeoneKnows) {
    device->PowerOn();
    device->Close();
    ASSERT_NO_FATAL_FAILURE(AddTeam({"Anna", "Bram"}));
    team->Advance(30);
    team->net.Block(1, true);
    device->sos_down = true;
    team->Advance(1.5);
    EXPECT_TRUE(device->screen.Shows("Hold: SOS")) << Shown();
    team->Advance(2);
    device->sos_down = false;
    Settle();
    ExpectShown("SOS sent");
    ExpectShown("No answer yet.");
    team->net.Block(1, false);
    team->Advance(130);
    Settle();
    ExpectShown("SOS heard");
    ExpectShown("Bram knows.");
}

TEST_P(OnScreen, TT01_AContactThatBouncesIsOnePress) {
    device->PowerOn();
    device->Close();
    ASSERT_NO_FATAL_FAILURE(GoTo(Page::kTeam));
    for (const bool is_down : {true, false, true, false}) {
        device->select_down = is_down;
        team->Advance(0.05);
    }
    Settle();
    EXPECT_EQ(device->Device().Display().Current(), Page::kWalk);
}

// A press of a second does what the page offers, and three seconds call for help.
TEST_P(OnScreen, TT04_OneButtonIsEnough) {
    device->has_one_button = true;
    device->PowerOn();
    device->Close();
    ASSERT_NO_FATAL_FAILURE(AddTeam({"Anna", "Bram"}));
    team->Advance(20);
    device->Next();
    ASSERT_NO_FATAL_FAILURE(GoTo(Page::kWalk));
    device->Hold();
    EXPECT_EQ(device->Device().Track().Recorder().SavedPoints(), 1);
    EXPECT_EQ(device->Device().Mates().Sos(), SosState::kNone);
    device->Press(Button::kSos, 2.7);  // let go just too early
    EXPECT_EQ(device->Device().Track().Recorder().SavedPoints(), 1);
    EXPECT_EQ(device->Device().Mates().Sos(), SosState::kNone);
    device->Press(Button::kSos, 3.5);
    EXPECT_NE(device->Device().Mates().Sos(), SosState::kNone);
    EXPECT_EQ(device->Device().Track().Recorder().SavedPoints(), 1);
    device->Press(Button::kSos, 2.7);  // let go just too early
    EXPECT_NE(device->Device().Mates().Sos(), SosState::kNone);
}

TEST_P(OnScreen, TT09_SavesAPlaceAndLeadsBackToIt) {
    device->PowerOn();
    device->Close();
    team->Advance(20);
    device->Next();
    ASSERT_NO_FATAL_FAILURE(GoTo(Page::kWalk));
    device->Hold();
    Settle();
    ExpectShown("Point 1 saved");
    team->Advance(120);
    device->Next();
    ASSERT_NO_FATAL_FAILURE(GoTo(Page::kBackToPoint));
    ExpectShown("Hold to go to point 1");
    device->Hold();
    Settle();
    EXPECT_EQ(device->Device().Way().Mode(), GuideMode::kTrackBack);
    EXPECT_EQ(device->Device().Display().Current(), Page::kGuide);
    ExpectShown("Way back");
}

TEST_P(OnScreen, TT07_TakesTheRouteOfATeammate) {
    device->PowerOn();
    device->Close();
    ASSERT_NO_FATAL_FAILURE(AddTeam({"Anna", "Bram"}));
    SimulatedFlash route_flash(18 * device_kit::kSectorSize, 9);
    SafeStore route(route_flash);
    const std::string text = RouteFile("loop.json");
    const auto* bytes = reinterpret_cast<const std::uint8_t*>(text.data());
    ASSERT_EQ(route.Mount(), SafeStore::Status::kOk);
    ASSERT_EQ(route.Begin(text.size(), Crc32(bytes, text.size())), SafeStore::Status::kOk);
    ASSERT_EQ(route.Add(bytes, text.size()), SafeStore::Status::kOk);
    ASSERT_EQ(route.Check(), SafeStore::Status::kOk);
    ASSERT_EQ(route.Commit(), SafeStore::Status::kOk);
    team->Advance(40);
    ASSERT_TRUE(team->members[0]->Team().ShareRoute(route, kEveryone));
    double seconds = 0;
    while (!device->Device().Mates().Offered().IsComplete() && seconds < 1200) {
        team->Advance(1);
        ++seconds;
    }
    Settle();
    ExpectShown("Bram sent a route");
    EXPECT_FALSE(device->Device().Way().HasRoute());
    device->Next();
    Settle();
    EXPECT_EQ(device->Device().Display().Current(), Page::kOffer);
    device->Hold();
    EXPECT_TRUE(device->Device().Way().HasRoute());
    EXPECT_EQ(device->Device().Way().Mode(), GuideMode::kRoute);
    device->PowerOn();
    EXPECT_TRUE(device->Device().Way().HasRoute()) << "it has to be in flash";
}

TEST_P(OnScreen, TT14_AFullMemoryIsToldOnTheScreen) {
    device->PowerOn();
    device->Close();
    Tracker& tracker = device->Device().Track();
    TrackRecorder& recorder = tracker.Recorder();
    while (recorder.Log().FreeSlots() > 3) {
        ASSERT_EQ(recorder.SavePoint({0, false}, {}), recorder.SavedPoints() == 255
                                                          ? RecordStatus::kFull
                                                          : RecordStatus::kOk);
        if (recorder.SavedPoints() == 255) {
            ASSERT_EQ(tracker.EndWalk(), RecordStatus::kOk);
            ASSERT_EQ(tracker.StartWalk(), RecordStatus::kOk);
        }
    }
    team->Advance(70);
    Settle();
    ExpectShown("The track is not being stored.");
    device->Next();
    team->Advance(70);
    EXPECT_FALSE(device->screen.Shows("not being stored")) << "told once is enough";
}

TEST_P(OnScreen, TT10_TheCompassIsSetByTurningTheDevice) {
    if (!board::kParts.compass) {
        GTEST_SKIP() << board::kName << " has no compass";
    }
    device->PowerOn();
    device->Close();
    ASSERT_NO_FATAL_FAILURE(GoTo(Page::kCompass));
    ExpectShown("Not set yet.");
    device->Hold();
    device->magnetic.is_turning = true;
    team->Advance(4);
    Settle();
    ExpectShown("Turn the device slowly in all directions.");
    team->Advance(10);
    device->sos_down = true;  // keeps the screen on
    team->Advance(0.1);
    device->sos_down = false;
    team->Advance(20);
    device->magnetic.is_turning = false;
    Settle();
    ExpectShown("Set.");
    team->Advance(5);
    EXPECT_TRUE(device->Device().Track().HasHeading());
}

TEST_P(OnScreen, TT10_SaysThatThePositionIsAnEstimate) {
    Create({true, true, true, true, true, true});
    device->PowerOn();
    device->Close();
    ASSERT_NO_FATAL_FAILURE(LoadRoute());
    Calibrate();
    team->Advance(60);
    device->walk.BlockGps(true);
    team->Advance(60);
    device->Next();
    ASSERT_NO_FATAL_FAILURE(GoTo(Page::kGuide));
    ExpectShown("No GPS ~");
}

TEST_P(OnScreen, TT14_GoesOnAfterAPowerCutInTheMiddleOfEverything) {
    device->PowerOn();
    ASSERT_NO_FATAL_FAILURE(AddTeam({"Anna", "Bram", "Cleo"}));
    std::mt19937 random(5);
    for (int cut = 0; cut < 25; ++cut) {
        device->flash.CutPowerAfter(100 + random() % 3000);
        try {
            team->Advance(40);
        } catch (const PowerCut&) {
        }
        device->PowerOff();
        team->Advance(1);
        ASSERT_NO_THROW(device->PowerOn());
        ASSERT_EQ(device->Device().Track().Recorder().Walk(), 1);
        ASSERT_TRUE(device->Device().Mates().IsSetUp());
    }
    team->Advance(70);
    EXPECT_TRUE(device->Device().Mates().Row(2).has_position);
}

INSTANTIATE_TEST_SUITE_P(Sizes, OnScreen, ::testing::Values(kOled, kPaper),
                         [](const auto& one) { return std::string(one.param.name); });

}  // namespace
