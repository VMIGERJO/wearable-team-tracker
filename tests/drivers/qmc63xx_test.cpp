#include "team_tracker/drivers/qmc63xx.hpp"

#include <gtest/gtest.h>

#include <memory>

#include "chips.hpp"

using namespace team_tracker;

namespace {

struct Version {
    std::uint8_t address;
    bool is_6309;
};

struct Magnet : ::testing::TestWithParam<Version> {
    Magnet() {
        bus.chips[GetParam().address] = &chip;
        chip.field = [this] { return field; };
        time.now = 1'000'000;
    }
    SimulatedTime time;
    SimulatedI2cBus bus;
    SimulatedQmc63xx chip{GetParam().is_6309, time};
    Magnetic field{1234, -2345, -4321};
    Mounting mounting;
};

TEST_P(Magnet, TT15_MeasuresTheField) {
    Qmc63xx driver(bus, time, mounting);
    ASSERT_TRUE(driver.Begin());
    EXPECT_EQ(driver.Address(), GetParam().address);
    Magnetic read;
    time.WaitMs(100);
    ASSERT_TRUE(driver.Read(read));
    EXPECT_NEAR(read.x, field.x, 3);
    EXPECT_NEAR(read.y, field.y, 3);
    EXPECT_NEAR(read.z, field.z, 3);
    EXPECT_FALSE(driver.Read(read)) << "the same one twice";
    time.WaitMs(100);
    EXPECT_TRUE(driver.Read(read));
}

TEST_P(Magnet, TT15_TurnsTheAxesAsTheChipIsSoldered) {
    mounting = {{1, true}, {0, false}, {2, true}};
    Qmc63xx driver(bus, time, mounting);
    ASSERT_TRUE(driver.Begin());
    time.WaitMs(100);
    Magnetic read;
    ASSERT_TRUE(driver.Read(read));
    EXPECT_NEAR(read.x, 2345, 3);
    EXPECT_NEAR(read.y, 1234, 3);
    EXPECT_NEAR(read.z, 4321, 3);
}

TEST_P(Magnet, TT02_LeavesOutWhatIsTooStrongToMeasure) {
    Qmc63xx driver(bus, time, mounting);
    ASSERT_TRUE(driver.Begin());
    time.WaitMs(100);
    chip.is_too_strong = true;
    Magnetic read;
    EXPECT_FALSE(driver.Read(read));
}

INSTANTIATE_TEST_SUITE_P(Versions, Magnet,
                         ::testing::Values(Version{0x1C, false}, Version{0x3C, false},
                                           Version{0x7C, true}),
                         [](const auto& one) { return "At" + std::to_string(one.param.address); });

TEST(NoMagnet, TT16_DoesNotTakeTheScreenForASensor) {
    SimulatedTime time;
    SimulatedI2cBus bus;
    SimulatedSh1106 screen;
    bus.chips[0x3C] = &screen;
    Qmc63xx driver(bus, time, Mounting{});
    EXPECT_FALSE(driver.Begin());
    Magnetic read;
    EXPECT_FALSE(driver.Read(read));
    EXPECT_EQ(screen.bytes_received, 0U);
}

}  // namespace
