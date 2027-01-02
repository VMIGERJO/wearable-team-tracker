#include "team_tracker/drivers/qmi8658.hpp"

#include <gtest/gtest.h>

#include <cmath>
#include <vector>

#include "chips.hpp"

using namespace team_tracker;

namespace {

struct Motion : ::testing::Test {
    std::vector<Acceleration> ReadAll() {
        std::vector<Acceleration> samples(300);
        samples.resize(driver.Read(samples.data(), samples.size()));
        return samples;
    }
    SimulatedTime time;
    SimulatedQmi8658 chip;
    Qmi8658 driver{chip, time, Mounting{}};
};

TEST_F(Motion, TT15_Gives50SamplesASecond) {
    ASSERT_TRUE(driver.Begin());
    std::size_t count = 0;
    for (int i = 0; i < 1250; ++i) {  // ten seconds
        chip.Measure(0, 0, 1000);
        if (i % 20 == 0) {
            driver.Poll();
            count += ReadAll().size();
        }
    }
    driver.Poll();
    count += ReadAll().size();
    EXPECT_EQ(count, 500U);
    EXPECT_EQ(driver.Overflows(), 0U);
}

TEST_F(Motion, TT15_KeepsTheShapeOfAMovement) {
    ASSERT_TRUE(driver.Begin());
    const auto wave = [](double seconds) { return 800 * std::sin(2 * 3.14159265 * 2 * seconds); };
    for (int i = 0; i < 125; ++i) {
        chip.Measure(wave(i / 125.0), -wave(i / 125.0), 1000);
    }
    driver.Poll();
    const auto samples = ReadAll();
    ASSERT_EQ(samples.size(), 50U);
    for (std::size_t i = 0; i < samples.size(); ++i) {
        // Each is the average of 20 ms, which begins where the one before ended.
        const double middle = wave((static_cast<double>(i) * 2.5 + 0.75) / 125);
        EXPECT_NEAR(samples[i].x, middle, 30) << i;
        EXPECT_NEAR(samples[i].y, -middle, 30) << i;
        EXPECT_NEAR(samples[i].z, 1000, 1) << i;
    }
}

// A runner's foot lands with more than 8 g.
TEST_F(Motion, TT12_DoesNotCutOffTheStepsOfARunner) {
    ASSERT_TRUE(driver.Begin());
    for (int i = 0; i < 5; ++i) {
        chip.Measure(0, -12'000, 15'500);
    }
    driver.Poll();
    const auto samples = ReadAll();
    ASSERT_EQ(samples.size(), 2U);
    EXPECT_NEAR(samples[0].y, -12'000, 2);
    EXPECT_NEAR(samples[0].z, 15'500, 2);
}

TEST_F(Motion, TT15_CountsTheTimesThatSamplesWereLost) {
    ASSERT_TRUE(driver.Begin());
    for (int i = 0; i < 200; ++i) {
        chip.Measure(i, 0, 1000);
    }
    driver.Poll();
    EXPECT_EQ(driver.Overflows(), 1U);
    const auto samples = ReadAll();
    ASSERT_EQ(samples.size(), 51U);  // the newest 128 of the chip
    EXPECT_NEAR(samples[0].x, 72, 2);
}

TEST_F(Motion, TT15_WaitsForASlowChip) {
    chip.is_slow = true;
    ASSERT_TRUE(driver.Begin());
    for (int i = 0; i < 25; ++i) {
        chip.Measure(0, 0, 1000);
    }
    driver.Poll();
    EXPECT_EQ(ReadAll().size(), 10U);
}

TEST_F(Motion, TT16_SaysThatItIsNotThere) {
    chip.is_there = false;
    EXPECT_FALSE(driver.Begin());
}

}  // namespace
