// Turns of one second, from GPS time or from a teammate (TT-03).
#include "team_tracker/slot_clock.hpp"

#include <gtest/gtest.h>

using namespace team_tracker;

namespace {

constexpr std::uint64_t kSecond = SlotClock::kSecond;
constexpr std::uint32_t kAirtime = 267'264;

TEST(SlotClock, TT03_TheTurnFollowsFromWorldTime) {
    SlotClock a;
    SlotClock b;
    // Two devices that were switched on at other moments.
    a.FromGps(3'400'000, 1'799'053'207);
    b.FromGps(900'100'000, 1'799'053'207);
    EXPECT_EQ(a.Phase(3'400'000), 7 * kSecond);
    EXPECT_EQ(b.Phase(900'100'000), 7 * kSecond);
    EXPECT_EQ(a.Phase(3'400'000 + 4 * kSecond), 1 * kSecond);
}

TEST(SlotClock, TT03_MessagesStandInTheMiddleOfTheirSlotAndFarApart) {
    for (std::uint8_t number = 1; number <= kMostMembers; ++number) {
        const std::uint64_t start = SlotClock::StartOf(number, kAirtime);
        EXPECT_NEAR(static_cast<double>(start - (number - 1) * kSecond),
                    static_cast<double>(number * kSecond - (start + kAirtime)), 1);
    }
    EXPECT_GT(SlotClock::StartOf(2, kAirtime) - (SlotClock::StartOf(1, kAirtime) + kAirtime),
              700'000U);
}

TEST(SlotClock, TT03_WithoutGpsItFollowsATeammateWhoHasIt) {
    SlotClock clock;
    EXPECT_EQ(clock.Level(0), TimeLevel::kNone);
    clock.FromTeammate(50 * kSecond, 3, kAirtime, TimeLevel::kGps, 5, 51 * kSecond);
    EXPECT_EQ(clock.Phase(50 * kSecond), SlotClock::StartOf(3, kAirtime));
    EXPECT_EQ(clock.Level(51 * kSecond), TimeLevel::kKept);
}

TEST(SlotClock, TT03_OwnGpsTimeIsNotReplacedUntilItIsOld) {
    SlotClock clock;
    clock.FromGps(0, 1'799'053'200);
    clock.FromTeammate(5 * kSecond, 1, kAirtime, TimeLevel::kGps, 2, 6 * kSecond);
    EXPECT_EQ(clock.Phase(0), 0U);
    const std::uint64_t later = SlotClock::kFresh + 5 * kSecond;
    EXPECT_EQ(clock.Level(later), TimeLevel::kKept);
    clock.FromTeammate(later, 1, kAirtime, TimeLevel::kKept, 2, later);
    EXPECT_EQ(clock.Phase(0), 0U) << "someone who also only counts on is no better";
    clock.FromTeammate(later, 1, kAirtime, TimeLevel::kGps, 2, later);
    EXPECT_EQ(clock.Phase(later), SlotClock::StartOf(1, kAirtime));
}

TEST(SlotClock, TT03_WhenNobodyEverHadGpsAllFollowTheLowestNumber) {
    SlotClock second;
    SlotClock first;
    second.FromTeammate(3 * kSecond, 1, kAirtime, TimeLevel::kNone, 2, 4 * kSecond);
    first.FromTeammate(3 * kSecond, 2, kAirtime, TimeLevel::kNone, 1, 4 * kSecond);
    EXPECT_EQ(second.Phase(3 * kSecond), SlotClock::StartOf(1, kAirtime));
    EXPECT_EQ(second.Level(4 * kSecond), TimeLevel::kNone);
    EXPECT_EQ(first.Phase(3 * kSecond), 3 * kSecond);
}

}  // namespace
