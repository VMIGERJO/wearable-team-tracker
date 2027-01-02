#include "team_tracker/drivers/l76k.hpp"

#include <gtest/gtest.h>

#include "chips.hpp"

using namespace team_tracker;

namespace {

constexpr std::uint32_t kNoon = 1'805'371'200;  // 18 March 2027, 12:00 UTC

struct Gps : ::testing::Test {
    // The pulse, and the sentences 0.3 seconds later.
    void Second(std::uint32_t unix_seconds, const Fix* seen, bool has_pulse = true) {
        time.now = (time.now / 1'000'000 + 1) * 1'000'000;
        if (has_pulse) {
            driver.OnPulse(time.now);
        }
        time.now += 300'000;
        chip.Report(unix_seconds, seen);
        driver.Poll();
    }
    SimulatedTime time;
    SimulatedL76k chip;
    L76k driver{chip, time};
    Fix fix{{511'234'567, 43'210'987}, 11};
};

TEST_F(Gps, TT15_AsksOnlyForTheSentencesItUses) {
    driver.Begin();
    ASSERT_EQ(chip.heard.size(), 2U);
    EXPECT_EQ(chip.heard[0], "$PCAS03,1,0,0,0,1,0,0,0,0,0,,,0,0");
    EXPECT_EQ(chip.heard[1], "$PCAS04,5");
}

TEST_F(Gps, TT07_ReadsWhereItIs) {
    Fix read;
    EXPECT_FALSE(driver.Read(read));
    Second(kNoon, &fix);
    ASSERT_TRUE(driver.Read(read));
    // The fifth decimal of a minute is 2 cm.
    EXPECT_NEAR(read.position.latitude, fix.position.latitude, 2);
    EXPECT_NEAR(read.position.longitude, fix.position.longitude, 2);
    EXPECT_EQ(read.satellites, 11);
}

TEST_F(Gps, TT07_ReadsTheOtherHalvesOfTheWorld) {
    fix.position = {-339'000'001, -184'000'009};
    Second(kNoon, &fix);
    Fix read;
    ASSERT_TRUE(driver.Read(read));
    EXPECT_NEAR(read.position.latitude, fix.position.latitude, 2);
    EXPECT_NEAR(read.position.longitude, fix.position.longitude, 2);
}

TEST_F(Gps, TT10_SaysWhenThereIsNoPosition) {
    Second(kNoon, &fix);
    Second(kNoon + 1, nullptr);
    Fix read;
    EXPECT_FALSE(driver.Read(read));
}

TEST_F(Gps, TT10_SaysSoWhenTheReceiverFallsSilent) {
    Second(kNoon, &fix);
    Fix read;
    time.now += 1'000'000;
    EXPECT_TRUE(driver.Read(read)) << "one sentence was lost";
    time.now += 2'000'000;
    EXPECT_FALSE(driver.Read(read));
    Pulse pulse;
    EXPECT_FALSE(driver.Read(pulse));
}

TEST_F(Gps, TT03_KnowsWhichSecondBeganAtThePulse) {
    Second(kNoon, &fix);
    Pulse pulse;
    ASSERT_TRUE(driver.Read(pulse));
    EXPECT_EQ(pulse.at, time.now - 300'000);
    EXPECT_EQ(pulse.unix_seconds, kNoon);
}

TEST_F(Gps, TT03_DoesNotGiveAnOldPulseTheNewSecond) {
    Second(kNoon, &fix);
    Second(kNoon + 1, &fix, false);
    Pulse pulse;
    ASSERT_TRUE(driver.Read(pulse));
    EXPECT_EQ(pulse.unix_seconds, kNoon);
}

TEST_F(Gps, TT03_DoesNotGiveAPulseTheSecondAfterIt) {
    driver.OnPulse(time.now);  // without a sentence, and then the next pulse is missed
    time.now += 1'300'000;
    chip.Report(kNoon, &fix);
    driver.Poll();
    Pulse pulse;
    EXPECT_FALSE(driver.Read(pulse));
}

TEST_F(Gps, TT07_TheClockRunsOnWithoutGps) {
    std::uint32_t now = 0;
    EXPECT_FALSE(driver.Now(now));
    Second(kNoon, &fix);
    ASSERT_TRUE(driver.Now(now));
    EXPECT_EQ(now, kNoon);
    time.now += 3'600'000'000;
    ASSERT_TRUE(driver.Now(now));
    EXPECT_EQ(now, kNoon + 3600);
}

struct Date {
    std::uint32_t unix_seconds;
    const char* name;
};
struct GpsDates : Gps, ::testing::WithParamInterface<Date> {};
TEST_P(GpsDates, TT07_CountsTheDays) {
    Second(GetParam().unix_seconds, &fix);
    std::uint32_t now = 0;
    ASSERT_TRUE(driver.Now(now));
    EXPECT_EQ(now, GetParam().unix_seconds);
}
INSTANTIATE_TEST_SUITE_P(All, GpsDates,
                         ::testing::Values(Date{1'798'847'999, "LastSecondOfAYear"},
                                           Date{1'798'848'000, "NewYear"},
                                           Date{1'835'395'200, "LeapDay"},
                                           Date{1'835'481'600, "AfterTheLeapDay"}),
                         [](const auto& one) { return one.param.name; });

TEST_F(Gps, TT07_LeavesOutDamagedSentences) {
    chip.Report(kNoon, &fix);
    std::array<std::uint8_t, 1000> bytes{};
    const std::size_t size = chip.Read(bytes.data(), bytes.size());
    const std::string good(bytes.begin(), bytes.begin() + static_cast<std::ptrdiff_t>(size));
    // Each bit of each letter once.
    for (std::size_t i = 0; i < good.size(); ++i) {
        for (unsigned bit = 0; bit < 8; ++bit) {
            SimulatedL76k other;
            L76k gps(other, time);
            std::string damaged = good;
            damaged[i] = static_cast<char>(damaged[i] ^ static_cast<char>(1U << bit));
            other.Send(damaged);
            gps.Poll();
            Fix read;
            if (gps.Read(read)) {
                EXPECT_NEAR(read.position.latitude, fix.position.latitude, 2) << damaged;
                EXPECT_NEAR(read.position.longitude, fix.position.longitude, 2) << damaged;
            }
        }
    }
}

TEST_F(Gps, TT07_FindsItsWayBackAfterNoise) {
    chip.Send(std::string(5000, 'x') + "$$GNRMC,,,,");
    driver.Poll();
    EXPECT_FALSE(driver.Answers());
    Second(kNoon, &fix);
    Fix read;
    EXPECT_TRUE(driver.Read(read));
    EXPECT_TRUE(driver.Answers());
}

}  // namespace
