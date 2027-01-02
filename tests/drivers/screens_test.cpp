#include <gtest/gtest.h>

#include "chips.hpp"
#include "team_tracker/canvas.hpp"
#include "team_tracker/drivers/sh1106.hpp"
#include "team_tracker/drivers/ssd1681.hpp"

using namespace team_tracker;

namespace {

// Something with a top, a bottom, a left and a right, so a picture that is turned fails.
bool IsInk(int x, int y) { return y == 3 || x == 5 || (x + 2 * y) % 31 == 0; }

void Paint(Screen& screen) {
    for (int y = 0; y < screen.Height(); ++y) {
        for (int x = 0; x < screen.Width(); ++x) {
            screen.SetDot(x, y, IsInk(x, y));
        }
    }
}

void ExpectPainted(const Screen& screen, const std::vector<bool>& dots) {
    ASSERT_EQ(dots.size(), static_cast<std::size_t>(screen.Width() * screen.Height()));
    int wrong = 0;
    for (int y = 0; y < screen.Height(); ++y) {
        for (int x = 0; x < screen.Width(); ++x) {
            wrong += dots[static_cast<std::size_t>(y * screen.Width() + x)] != IsInk(x, y) ? 1 : 0;
        }
    }
    EXPECT_EQ(wrong, 0);
}

struct Oled : ::testing::Test {
    Oled() { bus.chips[0x3D] = &chip; }
    SimulatedI2cBus bus;
    SimulatedSh1106 chip;
    Sh1106 driver{bus, 0x3D};
};

TEST_F(Oled, TT01_ShowsEachDotAtItsPlace) {
    ASSERT_TRUE(driver.Begin());
    EXPECT_TRUE(chip.IsOn());
    EXPECT_EQ(chip.Dots(), std::vector<bool>(128 * 64)) << "the noise of power-on";
    Paint(driver);
    ASSERT_TRUE(driver.Refresh());
    ExpectPainted(driver, chip.Dots());
}

TEST_F(Oled, TT17_SendsOnlyTheRowsThatChanged) {
    ASSERT_TRUE(driver.Begin());
    Paint(driver);
    driver.Refresh();
    chip.bytes_received = 0;
    driver.Refresh();
    EXPECT_EQ(chip.bytes_received, 0U);
    driver.SetDot(0, 40, !IsInk(0, 40));
    driver.Refresh();
    EXPECT_LT(chip.bytes_received, 140U);
    EXPECT_NE(chip.Dots()[40 * 128], IsInk(0, 40));
}

TEST_F(Oled, TT17_GoesDarkAndKeepsItsPicture) {
    ASSERT_TRUE(driver.Begin());
    Paint(driver);
    driver.Refresh();
    driver.Switch(false);
    EXPECT_FALSE(chip.IsOn());
    driver.Switch(true);
    EXPECT_TRUE(chip.IsOn());
    ExpectPainted(driver, chip.Dots());
}

TEST_F(Oled, TT16_SendsEverythingAgainAfterALooseWire) {
    ASSERT_TRUE(driver.Begin());
    bus.chips.clear();
    Paint(driver);
    EXPECT_FALSE(driver.Refresh());
    bus.chips[0x3D] = &chip;
    ASSERT_TRUE(driver.Refresh());
    ExpectPainted(driver, chip.Dots());
}

TEST_F(Oled, TT16_SendsEverythingAgainToAScreenThatLostItsPicture) {
    ASSERT_TRUE(driver.Begin());
    Paint(driver);
    ASSERT_TRUE(driver.Refresh());
    bus.chips.clear();
    driver.SetDot(0, 40, !IsInk(0, 40));
    EXPECT_FALSE(driver.Refresh());
    driver.SetDot(0, 40, IsInk(0, 40));
    SimulatedSh1106 without_picture;
    bus.chips[0x3D] = &without_picture;
    ASSERT_TRUE(driver.Refresh());
    ExpectPainted(driver, without_picture.Dots());
}

TEST_F(Oled, TT16_SaysThatItIsNotThere) {
    bus.chips.clear();
    EXPECT_FALSE(driver.Begin());
}

struct Paper : ::testing::Test {
    void WaitUntilDrawn() {
        for (int i = 0; i < 300 && driver.IsBusy(); ++i) {
            time.WaitMs(50);
        }
    }
    SimulatedTime time;
    SimulatedSsd1681 chip{time};
    Ssd1681 driver{{chip, chip.DataPin(), chip.ResetPin(), chip.BusyPin()}, time, time};
};

TEST_F(Paper, TT01_ShowsEachDotAtItsPlace) {
    ASSERT_TRUE(driver.Begin());
    EXPECT_TRUE(driver.IsBusy());
    WaitUntilDrawn();
    EXPECT_FALSE(driver.IsBusy());
    Paint(driver);
    const std::uint64_t before = time.now;
    ASSERT_TRUE(driver.Refresh());
    EXPECT_LT(time.now - before, 50'000U) << "it waits for the picture";
    WaitUntilDrawn();
    ExpectPainted(driver, chip.Paper());
    EXPECT_EQ(chip.pictures, 2);
}

// The chip throws when it hears something during sleep, so this shows that the driver wakes it.
TEST_F(Paper, TT17_SleepsBetweenPictures) {
    ASSERT_TRUE(driver.Begin());
    WaitUntilDrawn();
    const std::uint8_t command = 0x24;
    chip.DataPin().Set(false);
    EXPECT_THROW(chip.Exchange(&command, nullptr, 1), std::logic_error);
    EXPECT_TRUE(driver.Refresh());
}

TEST_F(Paper, TT16_DoesNotWaitForEverForABrokenWire) {
    ASSERT_TRUE(driver.Begin());
    WaitUntilDrawn();
    ASSERT_TRUE(driver.Refresh());
    const std::uint64_t from = time.now;
    chip.is_stuck = true;
    while (driver.IsBusy() && time.now - from < 60'000'000) {
        time.WaitMs(50);
    }
    EXPECT_LE(time.now - from, Ssd1681::kLongest + 50'000);
    EXPECT_FALSE(driver.Refresh());
}

TEST_F(Paper, TT16_SaysThatItIsNotThere) {
    chip.is_there = false;
    EXPECT_FALSE(driver.Begin());
}

}  // namespace
