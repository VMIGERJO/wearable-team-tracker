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
