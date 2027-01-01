// What was heard is still known after a power cut at any moment (TT-02).
#include "team_tracker/team_memory.hpp"

#include <gtest/gtest.h>

#include "simulated_flash.hpp"

using namespace team_tracker;
using device_kit::kSectorSize;
using device_kit::MessageNumber;

namespace {

constexpr std::uint32_t kKey = 77;

TEST(TeamMemory, TT02_OnlyHigherNumbersAreNew) {
    SimulatedFlash flash(2 * kSectorSize, 1);
    TeamMemory memory(flash);
    ASSERT_TRUE(memory.Load(kKey));
    EXPECT_TRUE(memory.IsNew(3, {1, 1}));
    ASSERT_TRUE(memory.Heard(3, {1, 5}));
    EXPECT_FALSE(memory.IsNew(3, {1, 5}));
    EXPECT_FALSE(memory.IsNew(3, {1, 4}));
    EXPECT_TRUE(memory.IsNew(3, {1, 6}));
    EXPECT_TRUE(memory.IsNew(3, {2, 1}));
    EXPECT_TRUE(memory.IsNew(4, {1, 1}));
}

TEST(TeamMemory, TT02_KeepsEverythingThroughManySectors) {
    SimulatedFlash flash(2 * kSectorSize, 1);
    {
        TeamMemory memory(flash);
        ASSERT_TRUE(memory.Load(kKey));
        ASSERT_TRUE(memory.StoreSos(2, 0x123));
        for (std::uint32_t i = 1; i <= 3000; ++i) {
            ASSERT_TRUE(memory.Heard(static_cast<std::uint8_t>(1 + i % kMostMembers), {7, i}));
        }
    }
    TeamMemory memory(flash);
    ASSERT_TRUE(memory.Load(kKey));
    for (std::uint32_t i = 3000 - kMostMembers + 1; i <= 3000; ++i) {
        const auto sender = static_cast<std::uint8_t>(1 + i % kMostMembers);
        EXPECT_FALSE(memory.IsNew(sender, {7, i}));
        EXPECT_TRUE(memory.IsNew(sender, {7, i + 1}));
    }
    EXPECT_EQ(memory.Sos(), 2);
    EXPECT_EQ(memory.SosId(), 0x123);
    EXPECT_EQ(flash.IllegalWrites(), 0U);
}

// Cuts the power after every possible number of bytes, also while it moves to the other sector.
TEST(TeamMemory, TT02_APowerCutLosesNothingThatWasStored) {
    for (std::size_t steps = 0; steps < 700; ++steps) {
        SimulatedFlash flash(2 * kSectorSize, static_cast<std::uint32_t>(steps));
        std::uint32_t stored = 0;
        {
            TeamMemory memory(flash);
            ASSERT_TRUE(memory.Load(kKey));
            ASSERT_TRUE(memory.Heard(2, {9, 9}));
            // Just before the sector is full.
            while (stored < 235) {
                ASSERT_TRUE(memory.Heard(1, {1, ++stored}));
            }
            flash.CutPowerAfter(steps);
            try {
                while (memory.Heard(1, {1, stored + 1})) {
                    ++stored;
                }
                FAIL() << "the power stayed on";
            } catch (const PowerCut&) {
            }
        }
        flash.RestorePower();
        TeamMemory memory(flash);
        ASSERT_TRUE(memory.Load(kKey));
        ASSERT_FALSE(memory.IsNew(1, {1, stored})) << "cut after " << steps;
        ASSERT_TRUE(memory.IsNew(1, {1, stored + 2})) << "cut after " << steps;
        ASSERT_FALSE(memory.IsNew(2, {9, 9})) << "cut after " << steps;
        ASSERT_TRUE(memory.Heard(1, {1, stored + 2}));
        TeamMemory again(flash);
        ASSERT_TRUE(again.Load(kKey));
        ASSERT_FALSE(again.IsNew(1, {1, stored + 2})) << "cut after " << steps;
        ASSERT_EQ(flash.IllegalWrites(), 0U);
    }
}

TEST(TeamMemory, TT02_ANewKeyStartsWithoutOldNumbers) {
    SimulatedFlash flash(2 * kSectorSize, 1);
    TeamMemory memory(flash);
    ASSERT_TRUE(memory.Load(kKey));
    ASSERT_TRUE(memory.Heard(1, {50, 5}));
    ASSERT_TRUE(memory.StoreSos(1, 3));
    ASSERT_TRUE(memory.Load(kKey + 1));
    EXPECT_TRUE(memory.IsNew(1, {1, 1}));
    EXPECT_EQ(memory.Sos(), 0);
    ASSERT_TRUE(memory.Heard(1, {1, 1}));
    TeamMemory again(flash);
    ASSERT_TRUE(again.Load(kKey + 1));
    EXPECT_FALSE(again.IsNew(1, {1, 1}));
    EXPECT_TRUE(again.IsNew(1, {1, 2}));
}

TEST(TeamMemory, TT02_TellsWhenTheFlashFails) {
    SimulatedFlash flash(2 * kSectorSize, 1);
    TeamMemory memory(flash);
    flash.FailNextRead();
    EXPECT_FALSE(memory.Load(kKey));
    ASSERT_TRUE(memory.Load(kKey));
    ASSERT_TRUE(memory.Heard(1, {1, 1}));
    flash.CorruptNextWrite();
    EXPECT_FALSE(memory.Heard(1, {1, 2}));
    EXPECT_FALSE(memory.IsNew(1, {1, 2})) << "it still counts until the power goes off";
}

}  // namespace
