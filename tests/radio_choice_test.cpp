// How devices agree on a radio setting without a leader (TT-05).
#include "team_tracker/radio_choice.hpp"

#include <gtest/gtest.h>

using namespace team_tracker;

namespace {

constexpr std::uint64_t kMinute = RadioChoice::kMinute;

TEST(LossHistory, TT05_CountsTheLastTenMessages) {
    LossHistory history;
    EXPECT_EQ(history.Lost(), 0);
    history.Heard(0);
    history.Heard(3);
    EXPECT_EQ(history.Lost(), 3);
    history.Heard(1);
    EXPECT_EQ(history.Lost(), 4);
    for (int i = 0; i < 4; ++i) {
        history.Heard(0);
    }
    EXPECT_EQ(history.Lost(), 4) << "the three are at place 8 to 10";
    history.Heard(0);
    EXPECT_EQ(history.Lost(), 3);
    history.Heard(200);
    EXPECT_EQ(history.Lost(), 9) << "and the one that arrived";
    history.Clear();
    EXPECT_EQ(history.Lost(), 0);
}

class Choosing : public ::testing::Test {
protected:
    void SetUp() override {
        choice.Restart(0);
        choice.Start(0);  // the first common rounds
    }
    // What happens every few minutes.
    bool Review(int lost) { return choice.Review(lost, true, now); }
    void CommonRounds() {
        now += 4 * kMinute;
        choice.Start(now);
    }

    RadioChoice choice;
    std::uint64_t now = 0;
};

TEST_F(Choosing, TT05_ManyLossesGiveMoreReachAfterTheCommonRounds) {
    EXPECT_FALSE(Review(RadioChoice::kTooMany - 1));
    EXPECT_TRUE(Review(RadioChoice::kTooMany));
    EXPECT_EQ(choice.Agreed(), (Choice{1, kStrongSetting}));
    EXPECT_EQ(choice.Current(), kUsualSetting) << "not before the others know";
    EXPECT_FALSE(Review(RadioChoice::kTooMany)) << "one change at a time";
    EXPECT_TRUE(choice.Start(now));
    EXPECT_EQ(choice.Current(), kStrongSetting);
    EXPECT_FALSE(choice.Start(now));
    EXPECT_TRUE(Review(10));
    CommonRounds();
    EXPECT_EQ(choice.Current(), kFarSetting);
    EXPECT_FALSE(Review(10)) << "there is nothing with more reach";
}

TEST_F(Choosing, TT05_ADeviceThatJustStartedProposesNothingBeforeItCouldHearTheTeam) {
    choice.Restart(0);
    EXPECT_FALSE(Review(10));
    choice.Start(now);
    EXPECT_TRUE(Review(10));
}

TEST_F(Choosing, TT05_TheNewestChoiceCounts) {
    EXPECT_TRUE(choice.Heard({7, kStrongSetting}));
    EXPECT_FALSE(choice.Heard({7, kStrongSetting})) << "known already";
    EXPECT_FALSE(choice.Heard({6, kFarSetting})) << "older";
    EXPECT_FALSE(choice.Heard({0, kFarSetting})) << "from someone who never agreed on any";
    EXPECT_TRUE(choice.Heard({8, kUsualSetting}));
    EXPECT_EQ(choice.Agreed(), (Choice{8, kUsualSetting}));
}

TEST_F(Choosing, TT05_WhenTwoProposeAtOnceMoreReachWinsForBoth) {
    RadioChoice other = choice;
    other.Heard({3, kUsualSetting});
    choice.Heard({3, kFarSetting});
    EXPECT_TRUE(other.Heard(choice.Agreed()));
    EXPECT_FALSE(choice.Heard({3, kUsualSetting}));
    EXPECT_EQ(other.Agreed(), choice.Agreed());
}

TEST_F(Choosing, TT05_TheNumbersGoRound) {
    choice.Heard({255, kUsualSetting});
    ASSERT_TRUE(Review(10));
    EXPECT_EQ(choice.Agreed(), (Choice{1, kStrongSetting})) << "0 means never";
    RadioChoice other;
    other.Restart(0);
    other.Heard({255, kUsualSetting});
    EXPECT_TRUE(other.Heard(choice.Agreed()));
}

TEST_F(Choosing, TT05_ASettingThatDoesNotExistIsLeftOut) {
    EXPECT_FALSE(choice.Heard({1, kRouteSetting}));
    EXPECT_EQ(choice.Agreed(), Choice{});
}

TEST_F(Choosing, TT05_GoesBackAfterHalfAnHourWithoutLosses) {
    Review(10);
    CommonRounds();
    now += 29 * kMinute;
    EXPECT_FALSE(Review(0));
    now += kMinute;
    EXPECT_TRUE(Review(0));
    EXPECT_EQ(choice.Agreed(), (Choice{2, kUsualSetting}));
}

TEST_F(Choosing, TT05_LossesOfSomeoneElseStopItFromGoingBack) {
    Review(10);
    CommonRounds();
    now += 20 * kMinute;
    choice.SomeoneMisses(now);
    now += 20 * kMinute;
    EXPECT_FALSE(Review(0));
    EXPECT_FALSE(Review(RadioChoice::kSome));
    now += 29 * kMinute;
    EXPECT_FALSE(Review(0)) << "its own losses count too";
    now += kMinute;
    EXPECT_TRUE(Review(0));
}

TEST_F(Choosing, TT05_WaitsTwiceAsLongAfterGoingBackFailed) {
    for (std::uint64_t wait : {30U, 60U, 120U, 240U, 240U}) {
        ASSERT_TRUE(Review(10));
        CommonRounds();
        ASSERT_EQ(choice.Current(), kStrongSetting);
        now += (wait - 1) * kMinute;
        ASSERT_FALSE(Review(0)) << wait;
        now += kMinute;
        ASSERT_TRUE(Review(0)) << wait;
        CommonRounds();
        ASSERT_EQ(choice.Current(), kUsualSetting);
    }
}

// Otherwise someone who walked away alone would come back with a newer choice, and change the team.
TEST_F(Choosing, TT05_SomeoneWhoHearsNobodyChangesNothing) {
    Review(10);
    CommonRounds();
    now += 300 * kMinute;
    EXPECT_FALSE(choice.Review(0, false, now));
    EXPECT_EQ(choice.Agreed(), (Choice{1, kStrongSetting}));
}

}  // namespace
