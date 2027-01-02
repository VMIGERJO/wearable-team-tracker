#include "team_tracker/drivers/axp2101.hpp"

#include <gtest/gtest.h>

#include "chips.hpp"

using namespace team_tracker;

namespace {

struct PowerChip : ::testing::Test {
    PowerChip() { bus.chips[0x34] = &chip; }
    SimulatedTime time;
    SimulatedI2cBus bus;
    SimulatedAxp2101 chip;
    Axp2101 driver{bus, time};
};

TEST_F(PowerChip, TT15_GivesOnlyTheseParts3Volt3) {
    const std::uint8_t loose[] = {0x90, 0xFF};
    chip.Write(loose, 2);
    ASSERT_TRUE(driver.Begin(Axp2101::kAldo1 | Axp2101::kAldo3, false));
    for (unsigned rail = 0; rail < 6; ++rail) {
        EXPECT_EQ(chip.Gives(rail), rail == 0 || rail == 2) << rail;
    }
    // Two rails that the board does not use are left as they were.
    EXPECT_EQ(chip.Register(0x90) & 0xC0, 0xC0);
}

TEST_F(PowerChip, TT15_CanLetAllPartsStartAfresh) {
    ASSERT_TRUE(driver.Begin(Axp2101::kAldo1, false));
    const int before = chip.restarts;
    ASSERT_TRUE(driver.Begin(Axp2101::kAldo1, true));
    EXPECT_EQ(chip.restarts, before + 1);
    EXPECT_TRUE(chip.Gives(0));
}

TEST_F(PowerChip, TT17_ChargesALithiumCellTo4Volt2) {
    ASSERT_TRUE(driver.Begin(0, false));
    EXPECT_EQ(chip.Register(0x64) & 7, 3);
    EXPECT_EQ(chip.Register(0x62) & 0x1F, 11);  // 500 mA
}

TEST_F(PowerChip, TT17_ReadsTheBattery) {
    ASSERT_TRUE(driver.Begin(0, false));
    chip.SetBattery(4187);
    std::uint16_t millivolts = 0;
    ASSERT_TRUE(driver.ReadMillivolts(millivolts));
    EXPECT_EQ(millivolts, 4187);
    chip.SetBattery(4187, false);
    EXPECT_FALSE(driver.ReadMillivolts(millivolts));
}

TEST_F(PowerChip, TT01_ReadsItsButton) {
    ASSERT_TRUE(driver.Begin(0, false));
    EXPECT_FALSE(driver.IsButtonDown());
    chip.Press(true);
    EXPECT_TRUE(driver.IsButtonDown());
    EXPECT_TRUE(driver.IsButtonDown());
    chip.Press(false);
    EXPECT_FALSE(driver.IsButtonDown());
}

TEST_F(PowerChip, TT01_SeesAPressThatIsOverAlready) {
    ASSERT_TRUE(driver.Begin(0, false));
    chip.Press(true);
    chip.Press(false);
    EXPECT_TRUE(driver.IsButtonDown());
    EXPECT_FALSE(driver.IsButtonDown());
}

TEST_F(PowerChip, TT16_NobodyHoldsTheButtonAfterALooseWire) {
    ASSERT_TRUE(driver.Begin(0, false));
    chip.Press(true);
    EXPECT_TRUE(driver.IsButtonDown());
    bus.chips.clear();
    EXPECT_FALSE(driver.IsButtonDown());
    bus.chips[0x34] = &chip;
    EXPECT_FALSE(driver.IsButtonDown());
}

TEST_F(PowerChip, TT16_SaysThatItIsNotThere) {
    bus.chips.clear();
    EXPECT_FALSE(driver.Begin(0, false));
    std::uint16_t millivolts = 0;
    EXPECT_FALSE(driver.ReadMillivolts(millivolts));
    EXPECT_FALSE(driver.IsButtonDown());
}

}  // namespace
