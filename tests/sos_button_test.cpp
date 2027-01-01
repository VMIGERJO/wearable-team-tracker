// Three seconds, and nothing shorter (TT-04).
#include "team_tracker/sos_button.hpp"

#include <gtest/gtest.h>

using namespace team_tracker;

namespace {

constexpr std::uint64_t kTick = 50'000;

class Sos : public ::testing::Test {
protected:
    // Returns how often it went off.
    int Hold(bool is_down, std::uint64_t micros) {
        int count = 0;
        for (const std::uint64_t end = now_ + micros; now_ < end; now_ += kTick) {
            count += button_.Update(is_down, now_) ? 1 : 0;
        }
        return count;
    }
    SosButton button_;
    std::uint64_t now_ = 0;
};

TEST_F(Sos, TT04_GoesOffAfterThreeSecondsAndOnlyOnce) {
    Hold(false, 1'000'000);
    EXPECT_EQ(Hold(true, 3'000'000), 0);
    EXPECT_EQ(Hold(true, kTick), 1);
    EXPECT_EQ(Hold(true, 60'000'000), 0);
}

TEST_F(Sos, TT04_ShortPressesDoNotAddUp) {
    for (int i = 0; i < 10; ++i) {
        EXPECT_EQ(Hold(true, 2'900'000), 0);
        EXPECT_EQ(Hold(false, 200'000), 0);
    }
}

TEST_F(Sos, TT04_AContactThatSlipsIsStillHeld) {
    int count = 0;
    for (int i = 0; i < 4; ++i) {
        count += Hold(true, 800'000) + Hold(false, 100'000);
    }
    EXPECT_EQ(count, 1);
}

TEST_F(Sos, TT04_ASecondHoldNeedsARelease) {
    EXPECT_EQ(Hold(true, 4'000'000), 1);
    EXPECT_EQ(Hold(false, 500'000), 0);
    EXPECT_EQ(Hold(true, 4'000'000), 1);
}

}  // namespace
