#include "team_tracker/position.hpp"

#include <gtest/gtest.h>

using namespace team_tracker;

TEST(Position, DistanceNorthAndEast) {
    const Position here{510000000, 30000000};
    // A thousandth of a degree north is 111.3 m everywhere. To the east it is 70.06 m at 51 degrees.
    EXPECT_NEAR(DistanceMetres(here, {510010000, 30000000}), 111.32F, 0.05F);
    EXPECT_NEAR(DistanceMetres(here, {510000000, 30010000}), 70.06F, 0.05F);
    EXPECT_EQ(DistanceMetres(here, here), 0.0F);
}

TEST(Position, DistanceOverTheWholeRangeDoesNotOverflow) {
    EXPECT_GT(DistanceMetres({-900000000, -1800000000}, {900000000, 1800000000}), 1e7F);
}

TEST(Position, TT10_MovedGoesToWhereTheOffsetPoints) {
    for (const Position from : {Position{515000000, 30000000}, Position{-339000000, -1799000000}}) {
        for (const Spot offset : {Spot{0, 0}, Spot{1500, -700}, Spot{-3, 2500}}) {
            const Spot back = OffsetMetres(from, Moved(from, offset));
            EXPECT_NEAR(back.east, offset.east, 0.02);
            EXPECT_NEAR(back.north, offset.north, 0.02);
        }
    }
}
