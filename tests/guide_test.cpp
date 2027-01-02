// What the wearer is shown (TT-08, TT-09), without a walk around it.
#include "team_tracker/guide.hpp"

#include <gtest/gtest.h>

#include <cmath>
#include <memory>
#include <string>

#include "sha256_host.hpp"
#include "simulated_flash.hpp"

using namespace team_tracker;

namespace {

constexpr char kNorth[] = R"({"v":1,"pts":[5000000,400000,900,0]})";
constexpr std::int32_t kMetre = 90;  // of latitude

TrackPoint North(std::int32_t metres) { return {true, {500000000 + metres * kMetre, 40000000}}; }

class GuideTest : public ::testing::Test {
protected:
    void SetUp() override {
        ASSERT_EQ(recorder.Mount(), RecordStatus::kOk);
        ASSERT_EQ(recorder.Start({0, false}), RecordStatus::kOk);
    }
    void Load(const std::string& text = kNorth) {
        ASSERT_EQ(guide.Load(text.data(), text.size()), RouteStatus::kOk);
    }
    // Records and guides, as the device does.
    void Walk(std::int32_t from, std::int32_t to) {
        for (std::int32_t at = from; at != to; at += to > from ? 1 : -1) {
            const TrackPoint here = North(at);
            ++now;
            if (now % 2 == 0) {
                ASSERT_EQ(recorder.Add({now, false}, here, 1, nullptr), RecordStatus::kOk);
            }
            guide.Update(here, now);
        }
    }

    SimulatedFlash flash{16 * device_kit::kSectorSize, 1};
    TrackRecorder recorder{flash, HostSha256, 1};
    Guide guide;
    Guidance shown;
    std::uint32_t now = 0;
};

TEST_F(GuideTest, ShowsNothingWithoutARouteOrPosition) {
    EXPECT_FALSE(guide.FollowRoute());
    guide.Update(North(0), 1);
    EXPECT_FALSE(guide.Get(shown));
    Load();
    EXPECT_TRUE(guide.Get(shown));
    guide.Update({}, 2);
    EXPECT_FALSE(guide.Get(shown));
    float arrow = 0;
    EXPECT_FALSE(guide.Arrow(nullptr, arrow));
}

TEST_F(GuideTest, TT08_ARefusedRouteIsNotFollowed) {
    Load();
    const std::string wrong = R"({"v":1,"pts":[1]})";
    EXPECT_NE(guide.Load(wrong.data(), wrong.size()), RouteStatus::kOk);
    EXPECT_EQ(guide.Mode(), GuideMode::kNone);
    EXPECT_FALSE(guide.FollowRoute());
}

TEST_F(GuideTest, TT08_ShowsTurnDistanceAndDirection) {
    Load();
    Walk(0, 300);
    ASSERT_TRUE(guide.Get(shown));
    EXPECT_EQ(shown.next, Turn::kFinish);
    EXPECT_NEAR(shown.to_next, 701, 3);
    EXPECT_NEAR(shown.to_end, 701, 3);
    EXPECT_NEAR(shown.direction, 0, 1);
    EXPECT_FALSE(shown.is_off);
}

TEST_F(GuideTest, TT10_AnEstimateGivesNoWarningInsideItsCircle) {
    Load();
    Walk(0, 300);
    TrackPoint beside = North(300);
    beside.position = Moved(beside.position, {-90, 0});
    beside.is_estimated = true;
    beside.radius = 70;
    for (int i = 0; i < 5; ++i) {
        guide.Update(beside, ++now);
    }
    ASSERT_TRUE(guide.Get(shown));
    EXPECT_FALSE(shown.is_off);
    EXPECT_NEAR(shown.off, 90, 2);
    beside.radius = 20;
    for (int i = 0; i < 5; ++i) {
        guide.Update(beside, ++now);
    }
    ASSERT_TRUE(guide.Get(shown));
    EXPECT_TRUE(shown.is_off);
}

TEST_F(GuideTest, TT08_TheArrowComesFromTheCompassOrFromWalking) {
    Load();
    Walk(100, 60);  // the wrong way
    float arrow = 0;
    ASSERT_TRUE(guide.Arrow(nullptr, arrow));
    EXPECT_NEAR(std::abs(arrow), 180, 1);
    const std::uint16_t east = 9000;
    ASSERT_TRUE(guide.Arrow(&east, arrow));
    EXPECT_NEAR(arrow, -90, 1);
    // Standing still, only the compass still knows.
    for (int i = 0; i < 20; ++i) {
        guide.Update(North(60), ++now);
    }
    EXPECT_FALSE(guide.Arrow(nullptr, arrow));
    EXPECT_TRUE(guide.Arrow(&east, arrow));
}

TEST_F(GuideTest, TT09_GoesBackAndThenOnWithTheRoute) {
    Load();
    Walk(0, 400);
    ASSERT_TRUE(guide.GoBack(recorder, WayBack::kStartOfWalk, false));
    EXPECT_EQ(guide.Mode(), GuideMode::kTrackBack);
    ASSERT_TRUE(guide.Get(shown));
    EXPECT_NEAR(shown.to_end, 399, 3);
    EXPECT_NEAR(shown.direction, 180, 1);
    Walk(399, 150);
    ASSERT_TRUE(guide.Get(shown));
    EXPECT_NEAR(shown.to_end, 151, 3);
    EXPECT_FALSE(shown.is_finished);
    ASSERT_TRUE(guide.FollowRoute());
    ASSERT_TRUE(guide.Get(shown));
    EXPECT_NEAR(shown.to_end, 850, 5);
    Walk(150, 995);
    ASSERT_TRUE(guide.Get(shown));
    EXPECT_TRUE(shown.is_finished);
    ASSERT_TRUE(guide.FollowRoute());  // from the start again
    Walk(0, 50);
    ASSERT_TRUE(guide.Get(shown));
    EXPECT_FALSE(shown.is_finished);
    EXPECT_NEAR(shown.to_end, 952, 5);
}

TEST_F(GuideTest, TT08_KnowsFromTheWalkThatItIsOnTheWayBackOfARoute) {
    Load(R"({"v":1,"pts":[5000000,400000,900,0,-900,0],"cues":[[1,5,"Turn around"]]})");
    Walk(700, 400);
    ASSERT_TRUE(guide.Get(shown));
    EXPECT_NEAR(shown.to_end, 401, 5);
    EXPECT_NEAR(shown.direction, 180, 1);
}

TEST_F(GuideTest, TT09_GoesToASavedPointAndRefusesAnUnknownOne) {
    Walk(0, 200);
    ASSERT_EQ(recorder.SavePoint({now, false}, North(199).position), RecordStatus::kOk);
    EXPECT_EQ(recorder.SavedPoints(), 1);
    Walk(200, 500);
    EXPECT_FALSE(guide.GoBack(recorder, 2, false));
    EXPECT_EQ(guide.Mode(), GuideMode::kNone);
    ASSERT_TRUE(guide.GoBack(recorder, 1, false));
    ASSERT_TRUE(guide.Get(shown));
    EXPECT_NEAR(shown.to_end, 300, 3);
    ASSERT_TRUE(guide.GoBack(recorder, 1, true));
    ASSERT_TRUE(guide.Get(shown));
    EXPECT_NEAR(shown.to_end, 300, 3);
    EXPECT_NEAR(shown.direction, 180, 1);
    Walk(499, 210);
    ASSERT_TRUE(guide.Get(shown));
    EXPECT_TRUE(shown.is_finished);
}

TEST_F(GuideTest, TT09_AFailedWayBackKeepsTheRoute) {
    Load();
    Walk(0, 100);
    EXPECT_FALSE(guide.GoBack(recorder, 7, false));
    EXPECT_EQ(guide.Mode(), GuideMode::kRoute);
    EXPECT_TRUE(guide.Get(shown));
}

// The last seconds are only in memory, and without GPS nothing else tells where the wearer was.
TEST_F(GuideTest, TT09_BeginsAtTheLastPositionWhenGpsIsGone) {
    Walk(0, 119);
    guide.Update({}, ++now);
    ASSERT_TRUE(guide.GoBack(recorder, WayBack::kStartOfWalk, false));
    EXPECT_FALSE(guide.Get(shown));
    EXPECT_NEAR(guide.Followed().line.Length(), 117, 2);
}

TEST_F(GuideTest, TT09_WithoutATrackThereIsNoWayBack) {
    EXPECT_FALSE(guide.GoBack(recorder, WayBack::kStartOfWalk, false));
}

// The second board has 256 kB of memory for everything.
TEST(GuideSize, FitsInTheMemoryOfASmallBoard) { EXPECT_LT(sizeof(Guide), 24U * 1024U); }

}  // namespace
