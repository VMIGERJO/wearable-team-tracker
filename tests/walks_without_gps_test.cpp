// A thousand walkers who lose GPS, each with their own steps and compass errors (TT-10, TT-11).
// The settings of DeadReckoning were chosen on walks with seeds from 100,000 on. Seeds 1 to 1000
// were used once, before the last change. docs/test-report-m6.md tells more.
#include "walks_without_gps.hpp"

#include <gtest/gtest.h>

#include "board.hpp"
#include "team_tracker/parts.hpp"

namespace {

// Each board builds the same code, so the boards that don't have this function skip the work.
class AThousandWalks : public ::testing::Test {
protected:
    void SetUp() override {
        if (!team_tracker::FunctionsOf(board::kParts).continue_without_gps) {
            GTEST_SKIP() << board::kName << " has no compass or no motion sensor";
        }
    }
    // Half of them on the path and half anywhere.
    static LostGpsSummary WalkOneKilometre(int seconds_with_gps) {
        auto walks = WalkManyWithoutGps(1001, 500, Where::kPath, seconds_with_gps, 1000);
        const auto free = WalkManyWithoutGps(1501, 500, Where::kFree, seconds_with_gps, 1000);
        walks.insert(walks.end(), free.begin(), free.end());
        return Summarise(walks, LostGps::kAfterOneKilometre);
    }
};

TEST_F(AThousandWalks, TT10_TT11_StayInTheCircleAndWithin100MetresAfterOneKilometre) {
    const LostGpsSummary summary = WalkOneKilometre(0);
    EXPECT_GE(summary.stayed_inside, 0.95);
    EXPECT_GE(summary.at_most_100, 0.90);
    // A circle round the whole map would hold everyone too.
    EXPECT_LT(summary.median_radius, 170);
    RecordProperty("stayed_inside", static_cast<int>(1000 * summary.stayed_inside));
    RecordProperty("at_most_100", static_cast<int>(1000 * summary.at_most_100));
}

// It had no time to learn, so the estimate is worse. The circle has to know that.
TEST_F(AThousandWalks, TT10_TheCircleAlsoHoldsAfterOneMinuteOfGps) {
    const LostGpsSummary summary = WalkOneKilometre(60);
    EXPECT_GE(summary.stayed_inside, 0.95);
    EXPECT_GT(summary.median_radius, 200);
    RecordProperty("stayed_inside", static_cast<int>(1000 * summary.stayed_inside));
}

}  // namespace
