// Whether the simulator behaves as its description says. Its errors have to be there, because the
// other tests lean on them.
#include "simulated_walk.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>

namespace {

double Between(const Place& a, const Place& b) {
    return std::hypot(a.east - b.east, a.north - b.north);
}

TEST(SimulatedWalk, PathIsClosedAndSmooth) {
    const Path path;
    EXPECT_GT(path.Length(), 2000);
    EXPECT_LT(Between(path.At(0), path.At(path.Length() - 0.001)), 0.01);
    for (double d = 0; d < path.Length(); d += 1) {
        EXPECT_NEAR(Between(path.At(d), path.At(d + 1)), 1, 0.05);
        const double turn = std::remainder(path.Direction(d + 1) - path.Direction(d), 360);
        EXPECT_LT(std::abs(turn), 12) << d;
    }
}

TEST(SimulatedWalk, PlacesComeBackFromPositions) {
    const Place place{812.3, 447.7};
    EXPECT_LT(Between(ToPlace(ToPosition(place)), place), 0.02);
}

TEST(SimulatedWalk, GpsErrorHasTheSizeItShould) {
    SimulatedWalk walk(5);
    double open = 0;
    double trees = 0;
    int open_count = 0;
    int trees_count = 0;
    for (int second = 0; second < 20000; ++second) {
        walk.AdvanceSecond();
        const double error = Between(walk.GpsPlace(), walk.TruePlace());
        const bool under = Between(walk.TruePlace(), kWoods[0].middle) < kWoods[0].radius - 40;
        const bool clear = walk.TruePlace().east > 640 && walk.TruePlace().east < 700;
        (under ? trees : open) += under || clear ? error * error : 0;
        trees_count += under ? 1 : 0;
        open_count += clear ? 1 : 0;
    }
    EXPECT_NEAR(std::sqrt(open / open_count), 3.6, 1.2);
    EXPECT_NEAR(std::sqrt(trees / trees_count), 8.0, 2.5);
}

TEST(SimulatedWalk, GpsCanBeBlockedAndCanJump) {
    SimulatedWalk walk(6);
    SimulatedGps gps(walk);
    team_tracker::Fix fix;
    EXPECT_FALSE(gps.Read(fix));  // still searching
    for (int second = 0; second < 5; ++second) {
        walk.AdvanceSecond();
    }
    EXPECT_TRUE(gps.Read(fix));
    walk.JumpGps(1);
    walk.AdvanceSecond();
    EXPECT_GT(Between(walk.GpsPlace(), walk.TruePlace()), 200);
    walk.AdvanceSecond();
    EXPECT_LT(Between(walk.GpsPlace(), walk.TruePlace()), 20);
    walk.BlockGps(true);
    EXPECT_FALSE(gps.Read(fix));
}

TEST(SimulatedWalk, SameSeedSameWalk) {
    SimulatedWalk a(7);
    SimulatedWalk b(7);
    for (int second = 0; second < 100; ++second) {
        a.AdvanceSecond();
        b.AdvanceSecond();
    }
    EXPECT_EQ(a.GpsPlace().east, b.GpsPlace().east);
    EXPECT_EQ(a.CompassDirection(), b.CompassDirection());
}

TEST(SimulatedWalk, CompassHasItsErrors) {
    SimulatedWalk walk(8);
    double sum = 0;
    double worst = 0;
    for (int second = 0; second < 4000; ++second) {
        walk.AdvanceSecond();
        const double error = std::remainder(walk.CompassDirection() - walk.TrueDirection(), 360);
        sum += error;
        worst = std::max(worst, std::abs(error));
    }
    EXPECT_NEAR(sum / 4000, -2, 2.5);
    EXPECT_GT(worst, 12);
    EXPECT_LT(worst, 35);
}

}  // namespace
