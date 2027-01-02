// The activity of the wearer, from the small AI model (TT-12).
#include "team_tracker/activity.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <limits>
#include <map>
#include <optional>
#include <string>

#include "board.hpp"
#include "recording.hpp"
#include "sha256_host.hpp"
#include "simulated_flash.hpp"
#include "simulated_walk.hpp"
#include "team_tracker/activity_model.hpp"
#include "team_tracker/parts.hpp"
#include "team_tracker/tracker.hpp"

using namespace team_tracker;

namespace {

constexpr std::array<Activity, 3> kAsked{Activity::kLying, Activity::kWalking, Activity::kRunning};

struct Score {
    int windows = 0;
    int right = 0;
    double Share() const { return static_cast<double>(right) / windows; }
};

// Real people. The model was trained on seven others (model/train.py), so this is TT-12 itself.
class UnseenPerson : public ::testing::TestWithParam<const char*> {
protected:
    // What the monitor says at each second, by what the person did.
    std::map<Activity, Score> Measure() {
        const auto samples = ReadRecording(std::string(SOURCE_FOLDER) + "/tests/recordings/" +
                                           GetParam() + ".bin");
        Replay replay(samples);
        ActivityMonitor monitor;
        std::map<Activity, Score> scores;
        while (replay.Second()) {
            auto second = replay.Samples();
            for (Acceleration& sample : second) {
                sample = Turn(sample);
            }
            monitor.Add(second.data(), second.size(), replay.HasStep());
            if (const auto real = static_cast<Activity>(replay.Label());
                real != Activity::kUnknown) {
                ++scores[real].windows;
                scores[real].right += monitor.Get() == real;
            }
        }
        return scores;
    }
    // How the device hangs, compared with the sensor of the recording.
    virtual Acceleration Turn(const Acceleration& sample) const { return sample; }
};

// Of all the time that someone lay, walked or ran.
double ShareOfAsked(std::map<Activity, Score>& scores) {
    Score all;
    for (const Activity activity : kAsked) {
        EXPECT_GE(scores[activity].windows, 100);
        all.windows += scores[activity].windows;
        all.right += scores[activity].right;
    }
    return all.Share();
}

TEST_P(UnseenPerson, TT12_AtLeastNinetyPercentIsRight) {
    auto scores = Measure();
    EXPECT_GE(ShareOfAsked(scores), 0.90);
    // One activity may not hide behind another. The labels also cover lying down, getting up, and
    // the seconds before and after a run, and those count as mistakes here.
    for (const auto& [activity, score] : scores) {
        EXPECT_GE(score.Share(), 0.85) << "activity " << static_cast<int>(activity);
    }
}

class TurnedDevice : public UnseenPerson {
protected:
    // Upside down and with another side to the front.
    Acceleration Turn(const Acceleration& sample) const override {
        return {static_cast<std::int16_t>(-sample.y), static_cast<std::int16_t>(sample.z),
                static_cast<std::int16_t>(-sample.x)};
    }
};

TEST_P(TurnedDevice, TT12_ItDoesNotMatterHowTheDeviceHangs) {
    auto scores = Measure();
    EXPECT_GE(ShareOfAsked(scores), 0.90);
}

INSTANTIATE_TEST_SUITE_P(Pamap2, UnseenPerson, ::testing::Values("105", "108"));
INSTANTIATE_TEST_SUITE_P(Pamap2, TurnedDevice, ::testing::Values("105", "108"));

// The whole tracker on a board, with the simulated walker.
class SimulatedActivity : public ::testing::Test {
protected:
    void SetUp() override {
        if (!FunctionsOf(board::kParts).recognise_activity) {
            GTEST_SKIP() << board::kName << " has no motion sensor";
        }
        devices.gps = &gps;
        devices.motion = &motion;
        tracker.emplace(devices, HostSha256, 1);
        ASSERT_EQ(tracker->Boot(), RecordStatus::kOk);
    }
    // The share of the seconds in which the tracker says this. The first few still have some of
    // what was before.
    double ShareOf(Activity activity, int seconds) {
        constexpr int kChange = 4;
        int right = 0;
        for (int second = -kChange; second < seconds; ++second) {
            walk.AdvanceSecond();
            EXPECT_EQ(tracker->Second(), RecordStatus::kOk);
            right += second >= 0 && tracker->Activity() == activity;
        }
        return static_cast<double>(right) / seconds;
    }

    SimulatedFlash flash{128 * device_kit::kSectorSize, 21};
    SimulatedWalk walk{21};
    SimulatedGps gps{walk};
    SimulatedMotion motion{walk};
    SimulatedClock clock{walk};
    TrackerDevices devices{clock, flash};
    std::optional<Tracker> tracker;
};

TEST_F(SimulatedActivity, TT12_TheTrackerFollowsWhatTheWalkerDoes) {
    ShareOf(Activity::kWalking, 20);
    EXPECT_GE(ShareOf(Activity::kWalking, 300), 0.95);
    walk.SetSpeed(SimulatedWalk::kRunningSpeed);
    EXPECT_GE(ShareOf(Activity::kRunning, 300), 0.95);
    walk.SetLying(true);
    EXPECT_GE(ShareOf(Activity::kLying, 300), 0.95);
    walk.SetLying(false);
    walk.SetStanding(true);
    EXPECT_GE(ShareOf(Activity::kUpright, 300), 0.95);
    walk.SetStanding(false);
    walk.SetSpeed(SimulatedWalk::kUsualSpeed);
    EXPECT_GE(ShareOf(Activity::kWalking, 300), 0.95);
}

TEST_F(SimulatedActivity, TT12_UnknownUntilTheWearerHasWalked) {
    walk.SetLying(true);
    EXPECT_EQ(ShareOf(Activity::kUnknown, 300), 1.0);
}

TEST_F(SimulatedActivity, TT12_UnknownWithoutAMotionSensor) {
    devices.motion = nullptr;
    tracker.emplace(devices, HostSha256, 1);
    ASSERT_EQ(tracker->Boot(), RecordStatus::kOk);
    EXPECT_EQ(ShareOf(Activity::kUnknown, 60), 1.0);
}

// The window by itself, with a device that hangs upside down.
class Window : public ::testing::Test {
protected:
    static constexpr std::size_t kSecond = MotionSensor::kSamplesPerSecond;
    void Add(int seconds, const Acceleration& sample, bool has_step) {
        std::array<Acceleration, kSecond> samples;
        samples.fill(sample);
        for (; seconds > 0; --seconds) {
            window.Add(samples.data(), samples.size(), has_step);
        }
    }
    MotionWindow window;
    MotionWindow::Input input{};
};

TEST_F(Window, KnowsWhichWayIsUpAfterEightSecondsWithSteps) {
    Add(60, {0, -1000, 0}, false);
    EXPECT_FALSE(window.Get(input));
    Add(7, {0, -1000, 0}, true);
    EXPECT_FALSE(window.Get(input));
    Add(1, {0, -1000, 0}, true);
    EXPECT_TRUE(window.Get(input));
}

TEST_F(Window, SplitsTheAccelerationAlongAndAcrossUp) {
    Add(8, {0, -1000, 0}, true);
    Add(3, {600, -800, 0}, false);
    ASSERT_TRUE(window.Get(input));
    for (std::size_t i = 0; i < input.size(); i += 2) {
        ASSERT_NEAR(input[i], -0.2F, 1e-5);
        ASSERT_NEAR(input[i + 1], 0.6F, 1e-5);
    }
}

TEST_F(Window, TheNewestSampleIsLast) {
    Add(8, {0, 0, 1000}, true);
    const Acceleration newest{0, 0, 1500};
    window.Add(&newest, 1, false);
    ASSERT_TRUE(window.Get(input));
    EXPECT_NEAR(input[input.size() - 2], 0.5F, 1e-5);
    EXPECT_NEAR(input[0], 0.0F, 1e-5);
}

TEST_F(Window, WaitsUntilAllOfItIsFilled) {
    std::array<Acceleration, 10> still{};
    still.fill({0, 0, 1000});
    for (int i = 0; i < 12; ++i) {
        window.Add(still.data(), still.size(), true);
    }
    EXPECT_FALSE(window.Get(input));
    window.Add(still.data(), still.size(), true);
    EXPECT_TRUE(window.Get(input));
}

// Cheap sensors are off by some percent.
TEST_F(Window, ASensorThatMeasuresTooLittleKeepsItsScale) {
    Add(8, {0, 0, 950}, true);
    ASSERT_TRUE(window.Get(input));
    EXPECT_NEAR(input[0], -0.05F, 1e-5);
    EXPECT_NEAR(input[1], 0.0F, 1e-3);
}

TEST_F(Window, FollowsADeviceThatIsHungInAnotherWay) {
    Add(600, {0, 0, 1000}, true);
    Add(300, {1000, 0, 0}, true);
    ASSERT_TRUE(window.Get(input));
    EXPECT_NEAR(input[0], 0.0F, 0.02);
}

TEST_F(Window, FallingFreelyWhileLearningGivesNoDirection) {
    Add(20, {0, 0, 0}, true);
    EXPECT_FALSE(window.Get(input));
}

// The calculation in C++ is written by hand, so this compares it with Keras. model/train.py prints
// these numbers after training.
TEST(Recognise, TT12_TheNetworkGivesTheScoresOfTheTrainingProgram) {
    MotionWindow::Input wave{};
    for (std::size_t i = 0; i < wave.size(); ++i) {
        wave[i] = std::sin(0.1F * static_cast<float>(i));
    }
    const std::array<float, 4> expected{-32.6772F, -21.9459F, 32.5416F, 12.9486F};
    const auto scores = activity_model::ScoresOf(wave);
    for (std::size_t i = 0; i < scores.size(); ++i) {
        EXPECT_NEAR(scores[i], expected[i], 0.001F);
    }
}

TEST(Recognise, AnInputThatIsNotANumberGivesNoActivity) {
    MotionWindow::Input input{};
    input[100] = std::numeric_limits<float>::infinity();
    input[101] = -std::numeric_limits<float>::infinity();
    input[102] = std::numeric_limits<float>::quiet_NaN();
    EXPECT_EQ(Recognise(input), Activity::kUnknown);
}

}  // namespace
