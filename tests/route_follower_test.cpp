// Following a route (TT-08). The first cases are those of the watch app of the routes app.
#include "team_tracker/route_follower.hpp"

#include <gtest/gtest.h>

#include <random>
#include <string>

using namespace team_tracker;

namespace {

// A square of 1 km a side, clockwise from the southwest, that ends where it starts.
constexpr char kSquare[] =
    R"({"v":1,"err":3,"pts":[5000000,400000,900,0,0,1400,-900,0,0,-1400],
        "cues":[[0,0,"Start"],[1,3,"Right, path"],[2,3,"Right"],[3,3,"Right"],[4,10,"Finish"]]})";
// 900 m to the north and back over the same path.
constexpr char kOutAndBack[] =
    R"({"v":1,"err":0,"pts":[5000000,400000,800,0,-800,0],"cues":[[1,5,"Turn around"],[2,10,"Finish"]]})";

class Follow : public ::testing::Test {
protected:
    void Load(const std::string& text) {
        ASSERT_EQ(ReadRoute(text.data(), text.size(), route), RouteStatus::kOk);
        follower.Start(route);
    }
    void At(float east, float north, const float* course = nullptr) {
        follower.Update({east, north}, course);
    }

    Route route;
    RouteFollower follower;
};

class FollowSquare : public Follow {
protected:
    void SetUp() override { Load(kSquare); }
};

TEST_F(FollowSquare, TT08_StartsAtTheStartOfALoop) {
    At(0, 0);
    EXPECT_NEAR(follower.Done(), 0, 5);
    EXPECT_FALSE(follower.IsFinished());
    EXPECT_EQ(follower.NextCue().turn, Turn::kRight);
    EXPECT_NEAR(follower.MetresToNextCue(), 1001, 3);
}

// 35 m, the 3 m of the route itself, and the circle.
TEST_F(FollowSquare, TT10_AnEstimateWarnsOnlyOutsideItsCircle) {
    for (int i = 0; i < 5; ++i) {
        follower.Update({-90, 500}, nullptr, 60);
    }
    EXPECT_FALSE(follower.IsOff());
    EXPECT_NEAR(follower.Aim().east, 0, 1);
    for (int i = 0; i < 5; ++i) {
        follower.Update({-105, 500}, nullptr, 60);
    }
    EXPECT_TRUE(follower.IsOff());
    follower.Update({-80, 500}, nullptr, 60);
    EXPECT_FALSE(follower.IsOff());
    for (int i = 0; i < 5; ++i) {
        follower.Update({-80, 500}, nullptr);  // GPS is back
    }
    EXPECT_TRUE(follower.IsOff());
}

TEST_F(FollowSquare, TT08_CountsDownToTheNextTurn) {
    At(0, 500);
    EXPECT_NEAR(follower.MetresToNextCue(), 501, 3);
    At(0, 700);
    At(0, 900);
    EXPECT_EQ(follower.NextCue().point, 1);
    EXPECT_NEAR(follower.MetresToNextCue(), 101, 3);
    At(3, 1002);  // 3 m past the turn, which still counts
    EXPECT_EQ(follower.NextCue().point, 1);
    EXPECT_EQ(follower.MetresToNextCue(), 0);
    At(50, 1002);
    EXPECT_EQ(follower.NextCue().point, 2);
    EXPECT_NEAR(follower.MetresToNextCue(), 951, 5);
}

TEST_F(FollowSquare, TT08_FinishesOnlyAfterTheWholeLoop) {
    for (float place = 0; place < route.line.Length() - 50; place += 100) {
        const Spot spot = route.line.SpotAt(place);
        At(spot.east, spot.north);
        ASSERT_NEAR(follower.Done(), place, 1);
        ASSERT_FALSE(follower.IsFinished()) << place;
    }
    At(0, 0);
    EXPECT_TRUE(follower.IsFinished());
}

TEST_F(FollowSquare, TT08_WarnsAtTheThirdPositionOff) {
    At(0, 500);
    At(-107, 500);
    At(-107, 500);
    EXPECT_FALSE(follower.IsOff());
    At(-107, 500);
    EXPECT_TRUE(follower.IsOff());
    EXPECT_NEAR(follower.Off(), 107, 1);
    // Back is straight to the east.
    EXPECT_NEAR(Direction({-107, 500}, follower.Aim()), 90, 1);
    At(0, 510);
    EXPECT_FALSE(follower.IsOff());
}

TEST_F(FollowSquare, TT08_OnePositionOnTheRouteStartsTheCountAgain) {
    At(0, 500);
    for (int i = 0; i < 5; ++i) {
        At(-60, 500);
        At(-60, 500);
        At(-10, 500);
        EXPECT_FALSE(follower.IsOff());
    }
}

// 35 m, plus the 3 m that this route may differ from the real path.
// Otherwise it would come and go with every GPS error around the limit.
TEST_F(FollowSquare, TT08_TheWarningStaysUntilTheWearerIsClearlyBack) {
    for (int i = 0; i < 3; ++i) {
        At(-45, 500);
    }
    ASSERT_TRUE(follower.IsOff());
    At(-30, 510);
    EXPECT_TRUE(follower.IsOff());
    EXPECT_NEAR(follower.Aim().east, 0, 1);
    EXPECT_NEAR(follower.Aim().north, 510, 1);
    At(-24, 520);
    EXPECT_TRUE(follower.IsOff());
    At(-22, 530);
    EXPECT_FALSE(follower.IsOff());
    EXPECT_NEAR(follower.Done(), 530, 2);
    At(-30, 540);  // near enough for someone who was not off
    EXPECT_FALSE(follower.IsOff());
}

TEST_F(FollowSquare, TT08_TheLimitIncludesTheMargin) {
    for (int i = 0; i < 10; ++i) {
        At(-37.5F, 500);
    }
    EXPECT_FALSE(follower.IsOff());
    for (int i = 0; i < 3; ++i) {
        At(-38.5F, 500);
    }
    EXPECT_TRUE(follower.IsOff());
}

// Someone who begins on the last side of the loop, close to the start, has not done it all.
TEST_F(FollowSquare, TT08_TheEndOfALoopDoesNotCountAtItsStart) {
    At(0, 0);
    for (int i = 0; i < 3; ++i) {
        At(60, -30);
    }
    EXPECT_NEAR(follower.Done(), 0, 1);
    EXPECT_TRUE(follower.IsOff());
    EXPECT_FALSE(follower.IsFinished());
}

TEST_F(FollowSquare, TT08_FindsTheRouteAgainAfterAShortcut) {
    At(0, 500);
    At(1000, 500);
    EXPECT_FALSE(follower.IsOff());
    EXPECT_NEAR(follower.Done(), 2502, 10);
}

TEST_F(FollowSquare, TT08_PointsToTheClosestPartWhileTheProgressWaits) {
    At(0, 334);
    for (float north = 445; north < 560; north += 33) {
        At(-107, north);
        if (follower.IsOff()) {
            EXPECT_NEAR(Direction({-107, north}, follower.Aim()), 90, 1);
        }
    }
    EXPECT_TRUE(follower.IsOff());
    EXPECT_NEAR(follower.Done(), 334, 1);
}

TEST_F(FollowSquare, TT08_AimsAheadButNotPastTheTurn) {
    At(4, 900);
    EXPECT_NEAR(follower.Aim().north, 920, 1);
    At(4, 995);
    EXPECT_NEAR(follower.Aim().north, 1001, 1);
    EXPECT_NEAR(follower.Aim().east, 0, 1);
}

// On the way back every place on the route is there twice. The direction of walking tells which.
TEST_F(Follow, TT08_WalksARouteOutAndBackOverTheSamePath) {
    ASSERT_NO_FATAL_FAILURE(Load(kOutAndBack));
    std::mt19937 random(2);
    const auto noise = [&random] { return static_cast<float>(random() % 600) / 100 - 3; };
    const float turn = route.line.At(1);
    const float out = 0;
    const float back = 180;
    for (float place = 0; place < turn - 12; place += 1.3F) {
        At(noise(), place + noise(), &out);
        ASSERT_NEAR(follower.Done(), place, 8);
        ASSERT_EQ(follower.NextCue().turn, Turn::kAround);
    }
    for (float place = 0; place < turn - 20; place += 1.3F) {
        // The course follows a few seconds later.
        At(noise(), turn - place + noise(), place < 12 ? &out : &back);
        if (place > 20) {
            ASSERT_NEAR(follower.Done(), turn + place, 8);
            ASSERT_EQ(follower.NextCue().turn, Turn::kFinish);
        }
    }
    At(0, 5, &back);
    EXPECT_TRUE(follower.IsFinished());
}

// After a restart on the way back, the device has to find out that this is the second time.
TEST_F(Follow, TT08_TheDirectionTellsOutFromBack) {
    ASSERT_NO_FATAL_FAILURE(Load(kOutAndBack));
    const float back = 180;
    At(0, 400, &back);
    EXPECT_NEAR(follower.Left(), 400, 2);
    follower.Start(route);
    const float out = 0;
    At(0, 400, &out);
    EXPECT_NEAR(follower.Done(), 400, 2);
}

}  // namespace
