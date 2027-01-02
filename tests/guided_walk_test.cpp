// The whole of M2: a simulated walker who knows nothing of the route, and goes where the arrow of
// the device points (TT-08, TT-09). GPS and compass have their errors.
#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "board.hpp"
#include "sha256_host.hpp"
#include "simulated_flash.hpp"
#include "simulated_walk.hpp"
#include "team_tracker/guide.hpp"
#include "team_tracker/parts.hpp"
#include "team_tracker/tracker.hpp"
#include "test_support.hpp"

using namespace team_tracker;

namespace {

constexpr Functions kFunctions = FunctionsOf(board::kParts);
// Metres that the walker may stray, including the error of GPS. Without a compass the arrow follows
// a turn late.
constexpr double kMostStrayed = kFunctions.direction_arrow == Arrow::kAlways ? 30 : 40;

double Between(const Place& a, const Place& b) {
    return std::hypot(a.east - b.east, a.north - b.north);
}

class GuidedWalk : public ::testing::TestWithParam<std::uint32_t> {
protected:
    void SetUp() override {
        if (!kFunctions.follow_route) {
            GTEST_SKIP() << board::kName << " has no GPS or screen, so it follows no route";
        }
        PowerOn();
    }

    void PowerOn() {
        flash.RestorePower();
        walk.RestartGps();
        walk.Samples().clear();
        clock.PowerOn();
        TrackerDevices devices{clock, flash};
        devices.gps = &gps;
        devices.motion = board::kParts.motion_sensor ? &motion : nullptr;
        devices.compass = board::kParts.compass ? &compass : nullptr;
        tracker.emplace(devices, HostSha256, 1);
        guide = std::make_unique<Guide>();
        ASSERT_EQ(tracker->Boot(), RecordStatus::kOk);
    }

    void LoadRoute(const std::string& name) {
        const std::string text = RouteFile(name);
        ASSERT_EQ(guide->Load(text.data(), text.size()), RouteStatus::kOk);
    }

    void Second() {
        walk.AdvanceSecond();
        ASSERT_EQ(tracker->Second(), RecordStatus::kOk);
        guide->Update(tracker->Here(), clock.Uptime());
        path.push_back(walk.TruePlace());
    }
    void Seconds(int count) {
        for (; count > 0; --count) {
            ASSERT_NO_FATAL_FAILURE(Second());
        }
    }

    // Turns to where the arrow points. An arrow from GPS follows a turn only after some metres, so
    // with that the walker looks at it less often.
    void LookAtTheArrow() {
        if (kFunctions.direction_arrow == Arrow::kWhileMoving && walk.Seconds() % 12 != 0) {
            return;
        }
        const std::uint16_t heading = tracker->TrueHeading();
        float arrow = 0;
        if (guide->Arrow(tracker->HasHeading() ? &heading : nullptr, arrow)) {
            walk.Steer(walk.TrueDirection() + static_cast<double>(arrow));
        }
    }

    // Returns the seconds that it took. The largest distance to `line` ends up in `strayed`.
    void WalkToTheEnd(const std::vector<Place>& line, int most_seconds) {
        strayed = 0;
        for (seconds = 0; seconds < most_seconds; ++seconds) {
            ASSERT_NO_FATAL_FAILURE(Second());
            Guidance shown;
            if (guide->Get(shown) && shown.is_finished) {
                return;
            }
            warned = warned || shown.is_off;
            LookAtTheArrow();
            double closest = 1e9;
            for (const Place& place : line) {
                closest = std::min(closest, Between(place, walk.TruePlace()));
            }
            strayed = std::max(strayed, closest);
        }
        FAIL() << "did not arrive";
    }

    std::vector<Place> Footpath() const {
        std::vector<Place> places;
        for (double d = 0; d < walk.Way().Length(); d += 2) {
            places.push_back(walk.Way().At(d));
        }
        return places;
    }

    SimulatedFlash flash{16 * device_kit::kSectorSize, GetParam()};
    SimulatedWalk walk{GetParam()};
    SimulatedGps gps{walk};
    SimulatedMotion motion{walk};
    SimulatedCompass compass{walk};
    SimulatedClock clock{walk};
    std::optional<Tracker> tracker;
    std::unique_ptr<Guide> guide;
    std::vector<Place> path;  // where the walker really was
    int seconds = 0;
    double strayed = 0;
    bool warned = false;
};

TEST_P(GuidedWalk, TT08_TheArrowLeadsRoundTheRoute) {
    ASSERT_NO_FATAL_FAILURE(LoadRoute("loop.json"));
    walk.Steer(200);  // facing away from it
    ASSERT_NO_FATAL_FAILURE(WalkToTheEnd(Footpath(), 3000));
    EXPECT_GT(seconds, 1700);
    EXPECT_FALSE(warned);
    EXPECT_LT(strayed, kMostStrayed);
    EXPECT_LT(Between(walk.TruePlace(), walk.Way().At(0)), 35);
    RecordProperty("strayed", static_cast<int>(strayed));
}

TEST_P(GuidedWalk, TT08_TheArrowLeadsOutAndBack) {
    ASSERT_NO_FATAL_FAILURE(LoadRoute("out_and_back.json"));
    ASSERT_NO_FATAL_FAILURE(WalkToTheEnd(Footpath(), 1500));
    EXPECT_GT(seconds, 600);
    EXPECT_FALSE(warned);
    EXPECT_LT(Between(walk.TruePlace(), walk.Way().At(0)), 35);
}

// After the restart nothing tells the device that it was on the way back already, except the walk.
TEST_P(GuidedWalk, TT08_APowerCutOnTheWayBackOfARoute) {
    ASSERT_NO_FATAL_FAILURE(LoadRoute("out_and_back.json"));
    Guidance shown;
    while (!guide->Get(shown) || shown.to_end > 350) {
        ASSERT_LT(walk.Seconds(), 900U);
        ASSERT_NO_FATAL_FAILURE(Second());
        LookAtTheArrow();
    }
    ASSERT_NO_FATAL_FAILURE(PowerOn());
    ASSERT_NO_FATAL_FAILURE(LoadRoute("out_and_back.json"));
    // The walker knows the way back and goes on for a while.
    const Place start = walk.Way().At(0);
    ASSERT_NO_FATAL_FAILURE(Seconds(45));
    ASSERT_TRUE(guide->Get(shown));
    EXPECT_EQ(shown.next, Turn::kFinish);
    EXPECT_LT(shown.to_end, 330);
    EXPECT_NEAR(shown.to_end, Between(walk.TruePlace(), start), 40);
}

TEST_P(GuidedWalk, TT08_NoWarningOnTheRouteAndOneAfterAWrongTurn) {
    ASSERT_NO_FATAL_FAILURE(LoadRoute("loop.json"));
    Guidance shown;
    for (int second = 0; second < 900; ++second) {
        ASSERT_NO_FATAL_FAILURE(Second());
        guide->Get(shown);
        ASSERT_FALSE(shown.is_off) << second;
    }
    walk.Steer(walk.TrueDirection() + 80);
    int until_warning = 0;
    const Place left = walk.TruePlace();
    for (; !shown.is_off; ++until_warning) {
        ASSERT_LT(until_warning, 120);
        ASSERT_NO_FATAL_FAILURE(Second());
        ASSERT_TRUE(guide->Get(shown));
    }
    EXPECT_GT(Between(left, walk.TruePlace()), 20);
    EXPECT_GT(shown.off, 36);
    // The arrow leads back to it.
    for (int second = 0; second < 90; ++second) {
        LookAtTheArrow();
        ASSERT_NO_FATAL_FAILURE(Second());
    }
    ASSERT_TRUE(guide->Get(shown));
    EXPECT_FALSE(shown.is_off);
    const Place on_path = walk.Way().At(walk.Way().Nearest(walk.TruePlace()));
    EXPECT_LT(Between(on_path, walk.TruePlace()), 30);
}

TEST_P(GuidedWalk, TT08_ShortGpsFaultsGiveNoWarning) {
    ASSERT_NO_FATAL_FAILURE(LoadRoute("loop.json"));
    ASSERT_NO_FATAL_FAILURE(Seconds(300));
    walk.JumpGps(10);
    Guidance shown;
    for (int second = 0; second < 120; ++second) {
        ASSERT_NO_FATAL_FAILURE(Second());
        guide->Get(shown);
        ASSERT_FALSE(shown.is_off);
    }
}

TEST_P(GuidedWalk, TT09_BackToTheStartAlongTheTrack) {
    ASSERT_NO_FATAL_FAILURE(Seconds(1000));
    const std::vector<Place> walked = path;
    ASSERT_TRUE(guide->GoBack(tracker->Recorder(), WayBack::kStartOfWalk, false));
    ASSERT_NO_FATAL_FAILURE(WalkToTheEnd(walked, 1800));
    EXPECT_FALSE(warned);
    EXPECT_LT(strayed, kMostStrayed);
    EXPECT_LT(Between(walk.TruePlace(), walked.front()), 35);
    RecordProperty("strayed", static_cast<int>(strayed));
}

// The device knows nothing any more but what is in its flash.
TEST_P(GuidedWalk, TT09_BackToASavedPointAfterAPowerCut) {
    ASSERT_NO_FATAL_FAILURE(Seconds(200));
    const Place saved = walk.TruePlace();
    ASSERT_EQ(tracker->SavePoint(), RecordStatus::kOk);
    ASSERT_NO_FATAL_FAILURE(Seconds(500));
    flash.CutPowerAfter(100);
    try {
        while (true) {
            walk.AdvanceSecond();
            ASSERT_EQ(tracker->Second(), RecordStatus::kOk);
        }
    } catch (const PowerCut&) {
    }
    ASSERT_NO_FATAL_FAILURE(PowerOn());
    EXPECT_EQ(tracker->Recorder().SavedPoints(), 1);
    ASSERT_NO_FATAL_FAILURE(Seconds(30));
    ASSERT_TRUE(guide->GoBack(tracker->Recorder(), 1, false));
    ASSERT_NO_FATAL_FAILURE(WalkToTheEnd(Footpath(), 1200));
    EXPECT_GT(seconds, 400);
    EXPECT_FALSE(warned);
    EXPECT_LT(Between(walk.TruePlace(), saved), 35);
}

TEST_P(GuidedWalk, TT09_BackInAStraightLine) {
    ASSERT_NO_FATAL_FAILURE(Seconds(1000));
    const Place from = walk.TruePlace();
    const Place start = path.front();
    std::vector<Place> line;
    for (int i = 0; i <= 200; ++i) {
        line.push_back({from.east + (start.east - from.east) * i / 200,
                        from.north + (start.north - from.north) * i / 200});
    }
    ASSERT_TRUE(guide->GoBack(tracker->Recorder(), WayBack::kStartOfWalk, true));
    ASSERT_NO_FATAL_FAILURE(WalkToTheEnd(line, 1200));
    EXPECT_LT(seconds, Between(from, start) / 1.3 * 1.25);
    EXPECT_LT(Between(walk.TruePlace(), start), 35);
}

// The walker follows the arrow over the path, without GPS for the whole way back. The arrow ends
// where the estimate says, so what counts is the real distance to the start.
TEST_P(GuidedWalk, TT10_BackToTheStartWithoutGps) {
    if (!kFunctions.continue_without_gps) {
        GTEST_SKIP() << board::kName << " has no compass or no motion sensor";
    }
    ASSERT_NO_FATAL_FAILURE(Seconds(800));
    const std::vector<Place> walked = path;
    walk.BlockGps(true);
    ASSERT_TRUE(guide->GoBack(tracker->Recorder(), WayBack::kStartOfWalk, false));
    ASSERT_NO_FATAL_FAILURE(WalkToTheEnd(walked, 1500));
    EXPECT_FALSE(warned);
    const TrackPoint& here = tracker->Here();
    ASSERT_TRUE(here.is_estimated);
    EXPECT_LT(Between(ToPlace(here.position), walk.TruePlace()), here.radius);
    EXPECT_LT(Between(walk.TruePlace(), walked.front()), 150);  // one in ten may be over 100 m off
    RecordProperty("missed", static_cast<int>(Between(walk.TruePlace(), walked.front())));
}

TEST_P(GuidedWalk, TT10_GoesOnAfterFiveMinutesWithoutGps) {
    if (!kFunctions.continue_without_gps) {
        GTEST_SKIP() << board::kName << " has no compass or no motion sensor";
    }
    ASSERT_NO_FATAL_FAILURE(LoadRoute("loop.json"));
    for (int second = 0; second < 900; ++second) {
        walk.BlockGps(second >= 300 && second < 600);
        ASSERT_NO_FATAL_FAILURE(Second());
        LookAtTheArrow();
    }
    walk.BlockGps(false);
    ASSERT_NO_FATAL_FAILURE(WalkToTheEnd(Footpath(), 2400));
    EXPECT_LT(strayed, kMostStrayed);
    EXPECT_LT(Between(walk.TruePlace(), walk.Way().At(0)), 35);
}

INSTANTIATE_TEST_SUITE_P(Walkers, GuidedWalk, ::testing::Range(1U, 11U));

}  // namespace
