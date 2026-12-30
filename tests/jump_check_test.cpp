#include "team_tracker/jump_check.hpp"

#include <gtest/gtest.h>

using namespace team_tracker;

namespace {

// 1e-7 of a degree north is 1.113 cm.
Position North(double metres) { return {static_cast<std::int32_t>(510000000 + metres * 89.83), 0}; }

}  // namespace

TEST(JumpCheck, AcceptsAFastRunAndTheUsualError) {
    JumpCheck check;
    for (std::uint32_t second = 0; second < 100; ++second) {
        EXPECT_TRUE(check.Accept(North(7.0 * second + (second % 2 == 0 ? 8 : -8)), second));
    }
    EXPECT_EQ(check.Refused(), 0U);
}

TEST(JumpCheck, RefusesAnImpossibleJumpAndTakesTheNextGoodPosition) {
    JumpCheck check;
    EXPECT_TRUE(check.Accept(North(0), 0));
    EXPECT_FALSE(check.Accept(North(200), 1));
    EXPECT_FALSE(check.Accept(North(200), 10));
    EXPECT_TRUE(check.Accept(North(14), 11));
    EXPECT_EQ(check.Refused(), 2U);
}

TEST(JumpCheck, BelievesAPositionThatStays) {
    JumpCheck check;
    EXPECT_TRUE(check.Accept(North(0), 0));
    EXPECT_FALSE(check.Accept(North(200), 21));
    EXPECT_TRUE(check.Accept(North(200), 22));  // 25 m, and 8 m for each second
}
