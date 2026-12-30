// The whole of M1: a simulated walk with GPS errors, steps and compass, recorded by the device code
// with the parts of the board that this is built for (TT-14, TT-15).
#include <gtest/gtest.h>

#include <cmath>
#include <memory>
#include <optional>
#include <random>

#include "board.hpp"
#include "sha256_host.hpp"
#include "simulated_flash.hpp"
#include "simulated_walk.hpp"
#include "team_tracker/parts.hpp"
#include "team_tracker/tracker.hpp"
#include "test_support.hpp"

using namespace team_tracker;
using device_kit::kSectorSize;

namespace {

constexpr Functions kFunctions = FunctionsOf(board::kParts);

class Walk : public ::testing::Test {
protected:
    void SetUp() override {
        if (!kFunctions.record_track) {
            GTEST_SKIP() << board::kName << " has no GPS, so it records no track";
        }
    }

    void PowerOn() {
        flash.RestorePower();
        walk.RestartGps();
        walk.Samples().clear();
        clock.PowerOn();
        TrackerDevices devices{clock, flash};
        devices.gps = board::kParts.gps ? &gps : nullptr;
        devices.motion = board::kParts.motion_sensor ? &motion : nullptr;
        devices.compass = board::kParts.compass ? &compass : nullptr;
        tracker.emplace(devices, HostSha256, 1);
        ASSERT_EQ(tracker->Boot(), RecordStatus::kOk);
    }

    void Seconds(std::uint32_t count) {
        for (; count > 0; --count) {
            walk.AdvanceSecond();
            ASSERT_EQ(tracker->Second(), RecordStatus::kOk);
        }
    }

    void Read(Collector& stored) {
        ASSERT_EQ(tracker->Recorder().Log().ForEach(stored), device_kit::LogStatus::kOk);
    }

    double Error() const {
        const Place here = ToPlace(tracker->Here().position);
        const Place real = walk.TruePlace();
        return std::hypot(here.east - real.east, here.north - real.north);
    }

    SimulatedFlash flash{128 * kSectorSize, 11};
    SimulatedWalk walk{11};
    SimulatedGps gps{walk};
    SimulatedMotion motion{walk};
    SimulatedCompass compass{walk};
    SimulatedClock clock{walk};
    std::optional<Tracker> tracker;
};

TEST_F(Walk, TT14_TwelveHoursFitAndAllOfItIsStored) {
    ASSERT_NO_FATAL_FAILURE(PowerOn());
    constexpr std::uint32_t kTwelveHours = 12 * 3600;
    std::vector<Place> real;
    for (std::uint32_t second = 1; second <= kTwelveHours; ++second) {
        ASSERT_NO_FATAL_FAILURE(Seconds(1));
        real.push_back(walk.TruePlace());
    }
    Collector stored;
    Read(stored);
    EXPECT_EQ(stored.marks.size(), 1U);
    const auto points = stored.Points();
    ASSERT_GE(points.size(), kTwelveHours / 2 - 5);
    double squares = 0;
    std::size_t with_position = 0;
    for (const auto& [time, point] : points) {
        if (!point.has_position) {
            continue;
        }
        const Place place = ToPlace(point.position);
        const Place& at = real[time - SimulatedClock::kStartOfWalk - 1];
        squares += std::pow(place.east - at.east, 2) + std::pow(place.north - at.north, 2);
        ++with_position;
    }
    EXPECT_GT(with_position, points.size() - 5);
    EXPECT_LT(std::sqrt(squares / static_cast<double>(with_position)), 8);
    const std::size_t bytes = tracker->Recorder().Log().Summary().records * device_kit::kSlotSize;
    RecordProperty("bytes", static_cast<int>(bytes));
    EXPECT_LT(bytes, 280000U);
}

TEST_F(Walk, TT14_GoesOnAfterThePowerCut) {
    ASSERT_NO_FATAL_FAILURE(PowerOn());
    ASSERT_NO_FATAL_FAILURE(Seconds(333));
    tracker.reset();
    for (int second = 0; second < 40; ++second) {
        walk.AdvanceSecond();  // without power
    }
    ASSERT_NO_FATAL_FAILURE(PowerOn());
    ASSERT_NO_FATAL_FAILURE(Seconds(60));
    Collector stored;
    Read(stored);
    EXPECT_EQ(stored.marks.size(), 1U);  // still the same walk
    std::uint32_t last_before = 0;
    std::uint32_t first_after = 0;
    for (const auto& [time, point] : stored.Points()) {
        if (!point.has_position) {
            continue;
        }
        const std::uint32_t second = time - SimulatedClock::kStartOfWalk;
        if (second <= 333) {
            last_before = second;
        } else if (first_after == 0) {
            first_after = second;
        }
    }
    EXPECT_GE(last_before, 323U);
    EXPECT_LE(first_after, 380U);
}

TEST_F(Walk, TT14_RandomCutsDuringAWholeWalk) {
    std::mt19937 random(5);
    std::vector<Collector::TimedPoint> before;
    ASSERT_NO_FATAL_FAILURE(PowerOn());
    for (int cut = 0; cut < 100; ++cut) {
        flash.CutPowerAfter(random() % (12 * device_kit::kSlotSize));
        try {
            while (true) {
                walk.AdvanceSecond();
                ASSERT_EQ(tracker->Second(), RecordStatus::kOk);
            }
        } catch (const PowerCut&) {
        }
        const std::uint32_t cut_at = SimulatedClock::kStartOfWalk + walk.Seconds();
        const std::uint32_t had_power = clock.Uptime();
        ASSERT_NO_FATAL_FAILURE(PowerOn());
        Collector stored;
        Read(stored);
        const auto points = stored.Points();
        ASSERT_GE(points.size(), before.size());
        for (std::size_t i = 0; i < before.size(); ++i) {
            ASSERT_EQ(points[i].time, before[i].time);
            ASSERT_EQ(points[i].point.position, before[i].point.position);
        }
        if (points.size() == before.size()) {
            ASSERT_LE(had_power, 10U);
        } else if (stored.parts.back().clock_was_set) {
            ASSERT_LE(cut_at - points.back().time, 10U);
        } else {
            ASSERT_LE(had_power - points.back().time, 10U);
        }
        before = points;
    }
    EXPECT_GT(before.size(), 1500U);
    EXPECT_EQ(flash.IllegalWrites(), 0U);
}

TEST_F(Walk, WithoutGpsThePointsHaveNoPosition) {
    ASSERT_NO_FATAL_FAILURE(PowerOn());
    ASSERT_NO_FATAL_FAILURE(Seconds(60));
    EXPECT_TRUE(tracker->Here().has_position);
    walk.BlockGps(true);
    ASSERT_NO_FATAL_FAILURE(Seconds(60));
    EXPECT_FALSE(tracker->Here().has_position);
    EXPECT_EQ(tracker->Satellites(), 0);
    Collector until_now;
    Read(until_now);
    const TrackPart last = until_now.parts.back();
    EXPECT_FALSE(last.points[0].has_position);
    // Steps and headings go on, for the boards that have them.
    EXPECT_EQ(last.steps > 10, board::kParts.motion_sensor);
    EXPECT_EQ(last.has_heading, board::kParts.compass);
    walk.BlockGps(false);
    ASSERT_NO_FATAL_FAILURE(Seconds(5));
    EXPECT_TRUE(tracker->Here().has_position);
}

TEST_F(Walk, AnImpossibleJumpIsNotStored) {
    ASSERT_NO_FATAL_FAILURE(PowerOn());
    ASSERT_NO_FATAL_FAILURE(Seconds(60));
    walk.JumpGps(10);
    ASSERT_NO_FATAL_FAILURE(Seconds(10));
    EXPECT_EQ(tracker->RefusedPositions(), 10U);
    EXPECT_FALSE(tracker->Here().has_position);
    ASSERT_NO_FATAL_FAILURE(Seconds(2));
    EXPECT_TRUE(tracker->Here().has_position);
    EXPECT_LT(Error(), 30);
}

TEST_F(Walk, StepsAndHeadingFollowTheWalker) {
    ASSERT_NO_FATAL_FAILURE(PowerOn());
    ASSERT_NO_FATAL_FAILURE(Seconds(600));
    if (board::kParts.motion_sensor) {
        EXPECT_NEAR(tracker->Steps(), walk.TrueSteps(), walk.TrueSteps() * 0.02);
        Collector stored;
        Read(stored);
        std::uint32_t steps = 0;
        for (const TrackPart& part : stored.parts) {
            steps += part.steps;
        }
        EXPECT_NEAR(steps, tracker->Steps(), 20);
    } else {
        EXPECT_EQ(tracker->Steps(), 0U);
    }
    EXPECT_EQ(tracker->HasHeading(), board::kParts.compass);
}

TEST_F(Walk, StepsAreNotLostWhileTheProcessorIsBusy) {
    ASSERT_NO_FATAL_FAILURE(PowerOn());
    ASSERT_NO_FATAL_FAILURE(Seconds(60));
    const std::uint32_t before = tracker->Steps();
    const std::uint32_t real_before = walk.TrueSteps();
    for (int second = 0; second < 3; ++second) {
        walk.AdvanceSecond();
    }
    ASSERT_EQ(tracker->Second(), RecordStatus::kOk);
    if (board::kParts.motion_sensor) {
        EXPECT_NEAR(tracker->Steps() - before, walk.TrueSteps() - real_before, 1);
    }
}

}  // namespace
