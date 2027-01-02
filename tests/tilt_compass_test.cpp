// A heading from a magnetic sensor in a device that hangs at an angle and has a magnet in it. The
// estimate without GPS needs it (TT-10).
#include "team_tracker/tilt_compass.hpp"

#include <gtest/gtest.h>

#include <cmath>
#include <optional>

#include "simulated_flash.hpp"
#include "simulated_walk.hpp"

using namespace team_tracker;
using device_kit::kSectorSize;

namespace {

class Turning : public ::testing::Test {
protected:
    class Micros : public device_kit::Clock {
    public:
        std::uint64_t NowMicros() override { return now; }
        std::uint64_t now = 0;
    };

    void Start() {
        compass.emplace(magnetic, motion, flash, clock);
        compass->Boot();
    }
    void Seconds(int count) {
        for (int i = 0; i < count; ++i) {
            walk.AdvanceSecond();
            for (int poll = 0; poll < 20; ++poll) {
                clock.now += 50'000;
                compass->Poll();
            }
            std::array<Acceleration, 200> samples{};
            static_cast<MotionSensor&>(*compass).Read(samples.data(), samples.size());
        }
    }
    void Calibrate() {
        magnetic.is_turning = true;
        compass->Begin();
        Seconds(40);
        magnetic.is_turning = false;
    }
    bool Read(std::uint16_t& heading) { return static_cast<Compass&>(*compass).Read(heading); }
    double Error() {
        std::uint16_t heading = 0;
        EXPECT_TRUE(Read(heading));
        // The simulated device looks 7.6 degrees to the left of where the walker goes.
        return std::remainder(heading / 100.0 + 7.6 - walk.CompassDirection(), 360.0);
    }

    SimulatedWalk walk{3};
    SimulatedMagnetic magnetic{walk};
    SimulatedMotion motion{walk};
    SimulatedFlash flash{2 * kSectorSize, 1};
    Micros clock;
    std::optional<TiltCompass> compass;
};

TEST_F(Turning, TT10_BeforeTheCalibrationThereIsNoHeading) {
    Start();
    Seconds(5);
    std::uint16_t heading = 0;
    EXPECT_FALSE(Read(heading));
    EXPECT_EQ(compass->State(), CalibrationState::kNone);
}

TEST_F(Turning, TT10_TurningTheDeviceTakesOutItsOwnMagnet) {
    Start();
    Calibrate();
    ASSERT_EQ(compass->State(), CalibrationState::kDone);
    Seconds(5);
    double sum = 0;
    double worst = 0;
    for (int i = 0; i < 300; ++i) {
        Seconds(1);
        // In a curve it follows with a delay of about a second.
        sum += std::abs(Error());
        worst = std::max(worst, std::abs(Error()));
    }
    EXPECT_LT(sum / 300, 4);
    EXPECT_LT(worst, 30);
}

TEST_F(Turning, TT10_TheCorrectionIsStillThereAfterARestart) {
    Start();
    Calibrate();
    Start();
    EXPECT_EQ(compass->State(), CalibrationState::kDone);
    walk.SetStanding(true);
    Seconds(10);
    EXPECT_LT(std::abs(Error()), 5);
}

TEST_F(Turning, TT10_ADeviceThatIsNotTurnedLearnsNothing) {
    Start();
    compass->Begin();
    Seconds(80);
    EXPECT_EQ(compass->State(), CalibrationState::kRunning);
    EXPECT_LT(compass->Progress(), 60);
    Seconds(15);
    EXPECT_EQ(compass->State(), CalibrationState::kFailed);
}

TEST_F(Turning, TT10_AFailedCalibrationKeepsTheOldOne) {
    Start();
    Calibrate();
    compass->Begin();
    Seconds(95);
    ASSERT_EQ(compass->State(), CalibrationState::kFailed);
    walk.SetStanding(true);
    Seconds(10);
    EXPECT_LT(std::abs(Error()), 5);
}

// A field that is no sphere can't be corrected with one middle.
TEST_F(Turning, TT10_IronCloseByMakesItFail) {
    Start();
    magnetic.bends = 0.4;
    magnetic.is_turning = true;
    compass->Begin();
    Seconds(95);
    EXPECT_EQ(compass->State(), CalibrationState::kFailed);
}

TEST_F(Turning, TT10_AMagnetCloseByTakesTheHeadingAway) {
    Start();
    Calibrate();
    Seconds(3);
    magnetic.magnet[0] += 120;
    Seconds(3);
    std::uint16_t heading = 0;
    EXPECT_FALSE(Read(heading));
}

TEST_F(Turning, TT16_ASensorThatFallsSilentGivesNoHeading) {
    Start();
    Calibrate();
    Seconds(3);
    clock.now += 3'000'000;
    std::uint16_t heading = 0;
    EXPECT_FALSE(Read(heading));
}

TEST(SphereFit, TT10_FindsTheMiddleFromAPartOfTheSphere) {
    SphereFit fit;
    for (int i = 0; i < 200; ++i) {
        const double angle = i * 0.4;
        const double up = 0.9 - i * 0.009;
        const double level = std::sqrt(1 - up * up);
        fit.Add(static_cast<float>(300 + 50 * level * std::cos(angle)),
                static_cast<float>(-120 + 50 * level * std::sin(angle)),
                static_cast<float>(40 + 50 * up));
    }
    std::array<float, 3> middle{};
    float radius = 0;
    float error = 0;
    ASSERT_TRUE(fit.Get(middle, radius, error));
    EXPECT_NEAR(middle[0], 300, 0.1);
    EXPECT_NEAR(middle[1], -120, 0.1);
    EXPECT_NEAR(middle[2], 40, 0.1);
    EXPECT_NEAR(radius, 50, 0.1);
    EXPECT_LT(error, 0.2);
}

TEST(SphereFit, TT10_PointsInAPlaneAreNoSphere) {
    SphereFit fit;
    for (int i = 0; i < 200; ++i) {
        fit.Add(static_cast<float>(50 * std::cos(i * 0.1)), static_cast<float>(50 * std::sin(i * 0.1)), 20);
    }
    std::array<float, 3> middle{};
    float radius = 0;
    float error = 0;
    EXPECT_TRUE(!fit.Get(middle, radius, error) || fit.LeastSpan() < 1);
}

}  // namespace
