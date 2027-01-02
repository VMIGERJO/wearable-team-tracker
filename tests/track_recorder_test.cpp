// The track survives power cuts (TT-14), here on simulated flash.
#include "team_tracker/track_recorder.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <random>

#include "sha256_host.hpp"
#include "simulated_flash.hpp"
#include "test_support.hpp"

using namespace team_tracker;
using device_kit::kSectorSize;
using device_kit::kSlotSize;

namespace {

constexpr std::uint32_t kStart = 1800000000;

TrackPoint PointAt(std::uint32_t time) {
    const auto i = static_cast<std::int32_t>(time - kStart);
    return {i % 7 != 0, {515000000 + 100 * i, 30000000 - 130 * i}};
}

RecordStatus AddAt(TrackRecorder& recorder, std::uint32_t time) {
    return recorder.Add({time, true}, PointAt(time), 3, nullptr);
}

// After a restart.
void Read(SimulatedFlash& flash, Collector& stored) {
    TrackRecorder recorder(flash, HostSha256, 1);
    ASSERT_EQ(recorder.Mount(&stored), RecordStatus::kOk);
}

TEST(TrackRecorder, TT14_StoresAWalkFromStartToEnd) {
    SimulatedFlash flash(4 * kSectorSize, 1);
    TrackRecorder recorder(flash, HostSha256, 42);
    ASSERT_EQ(recorder.Mount(), RecordStatus::kOk);
    EXPECT_EQ(AddAt(recorder, kStart), RecordStatus::kNotStarted);
    ASSERT_EQ(recorder.Start({kStart, true}), RecordStatus::kOk);
    for (std::uint32_t i = 0; i < 13; ++i) {
        ASSERT_EQ(AddAt(recorder, kStart + 2 * i), RecordStatus::kOk);
    }
    ASSERT_EQ(recorder.Stop({kStart + 26, true}), RecordStatus::kOk);
    EXPECT_FALSE(recorder.IsRecording());

    Collector stored;
    Read(flash, stored);
    ASSERT_EQ(stored.marks.size(), 2U);
    EXPECT_EQ(stored.marks[0].device_id, 42U);
    EXPECT_FALSE(stored.marks[1].is_start);
    ASSERT_EQ(stored.parts.size(), 3U);
    EXPECT_EQ(stored.parts[2].count, 3U);  // the last points were still waiting
    EXPECT_EQ(stored.parts[0].steps, 15);
    const auto points = stored.Points();
    ASSERT_EQ(points.size(), 13U);
    for (std::uint32_t i = 0; i < 13; ++i) {
        EXPECT_EQ(points[i].time, kStart + 2 * i);
        EXPECT_EQ(points[i].point.has_position, PointAt(kStart + 2 * i).has_position);
    }
}

TEST(TrackRecorder, TT14_WalksGetTheirOwnNumbers) {
    SimulatedFlash flash(4 * kSectorSize, 1);
    for (std::uint16_t walk = 1; walk <= 3; ++walk) {
        TrackRecorder recorder(flash, HostSha256, 1);
        ASSERT_EQ(recorder.Mount(), RecordStatus::kOk);
        ASSERT_FALSE(recorder.IsRecording());
        ASSERT_EQ(recorder.Start({kStart, true}), RecordStatus::kOk);
        EXPECT_EQ(recorder.Walk(), walk);
        ASSERT_EQ(recorder.Stop({kStart + 1, true}), RecordStatus::kOk);
    }
}

TEST(TrackRecorder, TT14_AGapOrANewClockStartsANewSlot) {
    SimulatedFlash flash(4 * kSectorSize, 1);
    TrackRecorder recorder(flash, HostSha256, 1);
    ASSERT_EQ(recorder.Mount(), RecordStatus::kOk);
    ASSERT_EQ(recorder.Start({4, false}), RecordStatus::kOk);
    ASSERT_EQ(recorder.Add({4, false}, {}, 0, nullptr), RecordStatus::kOk);
    ASSERT_EQ(recorder.Add({6, false}, {}, 0, nullptr), RecordStatus::kOk);
    ASSERT_EQ(AddAt(recorder, kStart), RecordStatus::kOk);       // GPS has set the clock
    ASSERT_EQ(AddAt(recorder, kStart + 60), RecordStatus::kOk);  // a minute was missed
    ASSERT_EQ(recorder.Stop({kStart + 61, true}), RecordStatus::kOk);
    Collector stored;
    Read(flash, stored);
    ASSERT_EQ(stored.parts.size(), 3U);
    EXPECT_FALSE(stored.parts[0].clock_was_set);
    EXPECT_EQ(stored.parts[0].count, 2U);
    EXPECT_EQ(stored.parts[1].time, kStart);
    EXPECT_EQ(stored.parts[2].time, kStart + 60);
}

TEST(TrackRecorder, TT14_AFarPointStartsANewSlot) {
    SimulatedFlash flash(4 * kSectorSize, 1);
    TrackRecorder recorder(flash, HostSha256, 1);
    ASSERT_EQ(recorder.Mount(), RecordStatus::kOk);
    ASSERT_EQ(recorder.Start({kStart, true}), RecordStatus::kOk);
    ASSERT_EQ(recorder.Add({kStart, true}, {true, {515000000, 0}}, 1, nullptr), RecordStatus::kOk);
    ASSERT_EQ(recorder.Add({kStart + 2, true}, {true, {515100000, 0}}, 2, nullptr), RecordStatus::kOk);
    ASSERT_EQ(recorder.Stop({kStart + 3, true}), RecordStatus::kOk);
    Collector stored;
    Read(flash, stored);
    ASSERT_EQ(stored.parts.size(), 2U);
    EXPECT_EQ(stored.parts[1].time, kStart + 2);
    EXPECT_EQ(stored.parts[1].points[0].position.latitude, 515100000);
    EXPECT_EQ(stored.parts[0].steps, 1);
    EXPECT_EQ(stored.parts[1].steps, 2);
}

TEST(TrackRecorder, TT10_EstimatesAndGpsNeverShareASlot) {
    SimulatedFlash flash(4 * kSectorSize, 1);
    TrackRecorder recorder(flash, HostSha256, 1);
    ASSERT_EQ(recorder.Mount(), RecordStatus::kOk);
    ASSERT_EQ(recorder.Start({kStart, true}), RecordStatus::kOk);
    const Position place{515000000, 30000000};
    const std::array<TrackPoint, 7> points{{{true, place, false, 0},
                                            {true, place, false, 0},
                                            {true, place, true, 21},
                                            {true, place, true, 52},
                                            {true, place, true, 48},
                                            {true, place, false, 0},
                                            {true, place, false, 0}}};
    for (std::uint32_t i = 0; i < points.size(); ++i) {
        ASSERT_EQ(recorder.Add({kStart + 2 * i, true}, points[i], 2, nullptr), RecordStatus::kOk);
    }
    ASSERT_EQ(recorder.Stop({kStart + 14, true}), RecordStatus::kOk);
    Collector stored;
    Read(flash, stored);
    ASSERT_EQ(stored.parts.size(), 3U);
    EXPECT_EQ(stored.parts[1].radius, 55);
    const auto back = stored.Points();
    ASSERT_EQ(back.size(), points.size());
    for (std::uint32_t i = 0; i < points.size(); ++i) {
        EXPECT_EQ(back[i].time, kStart + 2 * i);
        EXPECT_EQ(back[i].point.is_estimated, points[i].is_estimated) << i;
    }
}

TEST(TrackRecorder, HeadingsAroundNorthAverageToNorth) {
    SimulatedFlash flash(kSectorSize, 1);
    TrackRecorder recorder(flash, HostSha256, 1);
    ASSERT_EQ(recorder.Mount(), RecordStatus::kOk);
    ASSERT_EQ(recorder.Start({kStart, true}), RecordStatus::kOk);
    const std::array<std::uint16_t, 4> headings{35800, 200, 35600, 400};
    for (std::uint32_t i = 0; i < 4; ++i) {
        ASSERT_EQ(recorder.Add({kStart + 2 * i, true}, {}, 0, &headings[i]), RecordStatus::kOk);
    }
    const int heading = recorder.Waiting().heading;
    EXPECT_LE(std::min(heading, 36000 - heading), 5);
}

TEST(TrackRecorder, TT14_AFullLogKeepsWhatItHas) {
    SimulatedFlash flash(kSectorSize, 1);
    TrackRecorder recorder(flash, HostSha256, 1);
    ASSERT_EQ(recorder.Mount(), RecordStatus::kOk);
    ASSERT_EQ(recorder.Start({kStart, true}), RecordStatus::kOk);
    RecordStatus status = RecordStatus::kOk;
    std::uint32_t time = kStart;
    for (; status == RecordStatus::kOk; time += 2) {
        status = AddAt(recorder, time);
    }
    EXPECT_EQ(status, RecordStatus::kFull);
    EXPECT_EQ(AddAt(recorder, time), RecordStatus::kFull);
    Collector stored;
    Read(flash, stored);
    EXPECT_EQ(stored.Points().size(), 63U * 5U);
}

TEST(TrackRecorder, TT14_AFailedWriteIsTriedAgainWithoutADouble) {
    for (const bool corrupt : {true, false}) {
        SimulatedFlash flash(4 * kSectorSize, 1);
        TrackRecorder recorder(flash, HostSha256, 1);
        ASSERT_EQ(recorder.Mount(), RecordStatus::kOk);
        ASSERT_EQ(recorder.Start({kStart, true}), RecordStatus::kOk);
        for (std::uint32_t i = 0; i < 20; ++i) {
            if (i == 9) {  // the write went well in the second case, but reading it back fails
                corrupt ? flash.CorruptNextWrite() : flash.FailNextRead();
            }
            ASSERT_EQ(AddAt(recorder, kStart + 2 * i), RecordStatus::kOk);
        }
        Collector stored;
        Read(flash, stored);
        const auto points = stored.Points();
        ASSERT_EQ(points.size(), 20U);
        for (std::uint32_t i = 0; i < 20; ++i) {
            EXPECT_EQ(points[i].time, kStart + 2 * i);
        }
    }
}

// Restarts after a cut at `cut_time`, and checks that at most the last ten seconds are gone and that
// everything stored is right.
void CheckAfterCut(SimulatedFlash& flash, std::uint32_t started, std::uint32_t cut_time,
                   std::size_t& stored_before) {
    flash.RestorePower();
    TrackRecorder recorder(flash, HostSha256, 1);
    Collector stored;
    ASSERT_EQ(recorder.Mount(&stored), RecordStatus::kOk);
    ASSERT_TRUE(recorder.IsRecording());
    ASSERT_EQ(recorder.Log().Summary().damaged_slots, 0U);
    ASSERT_EQ(flash.IllegalWrites(), 0U);
    const auto points = stored.Points();
    ASSERT_GE(points.size(), stored_before);
    for (std::size_t i = 1; i < points.size(); ++i) {
        ASSERT_LT(points[i - 1].time, points[i].time);
    }
    for (const auto& [time, point] : points) {
        ASSERT_EQ(point.has_position, PointAt(time).has_position);
        if (point.has_position) {
            ASSERT_NEAR(point.position.latitude, PointAt(time).position.latitude, 5);
            ASSERT_NEAR(point.position.longitude, PointAt(time).position.longitude, 5);
        }
    }
    if (cut_time - started > 10) {
        ASSERT_FALSE(points.empty());
        ASSERT_LE(cut_time - points.back().time, 10U);
    }
    stored_before = points.size();
}

class RandomCuts : public ::testing::TestWithParam<std::uint32_t> {};

TEST_P(RandomCuts, TT14_HundredCutsLoseAtMostTenSecondsEach) {
    std::mt19937 random(GetParam());
    SimulatedFlash flash(32 * kSectorSize, GetParam());
    std::uint32_t time = kStart;
    std::size_t stored = 0;
    for (int cut = 0; cut < 100; ++cut) {
        TrackRecorder recorder(flash, HostSha256, 1);
        ASSERT_EQ(recorder.Mount(), RecordStatus::kOk);
        const std::uint32_t started = time;
        if (random() % 2 == 0) {
            // In the middle of storing: at any byte of the next 20 slots.
            flash.CutPowerAfter(random() % (20 * kSlotSize));
        }
        // Or between two points, while they are only in memory.
        std::uint32_t points_left = 1 + static_cast<std::uint32_t>(random() % 100);
        try {
            if (!recorder.IsRecording()) {
                ASSERT_EQ(recorder.Start({time, true}), RecordStatus::kOk);
            }
            for (; points_left > 0; --points_left) {
                time += 2;
                ASSERT_EQ(AddAt(recorder, time), RecordStatus::kOk);
            }
            time += 1;  // the power fails just before the next point
        } catch (const PowerCut&) {
        }
        if (stored == 0 && cut == 0) {
            flash.RestorePower();
            TrackRecorder check(flash, HostSha256, 1);
            ASSERT_EQ(check.Mount(), RecordStatus::kOk);
            if (!check.IsRecording()) {
                continue;  // cut before the walk had started
            }
        }
        ASSERT_NO_FATAL_FAILURE(CheckAfterCut(flash, started, time, stored)) << "cut " << cut;
        time += 2 + static_cast<std::uint32_t>(random() % 60);  // off for a while
        time += time % 2;
    }
    EXPECT_GT(stored, 1000U);
}
INSTANTIATE_TEST_SUITE_P(Seeds, RandomCuts, ::testing::Range(1U, 21U));

// Not random: a cut at each byte of one write.
TEST(TrackRecorder, TT14_CutAtEveryByteOfAWrite) {
    for (std::size_t byte = 0; byte <= kSlotSize; ++byte) {
        for (std::uint32_t seed = 0; seed < 5; ++seed) {
            SimulatedFlash flash(kSectorSize, seed);
            TrackRecorder recorder(flash, HostSha256, 1);
            ASSERT_EQ(recorder.Mount(), RecordStatus::kOk);
            ASSERT_EQ(recorder.Start({kStart, true}), RecordStatus::kOk);
            for (std::uint32_t i = 0; i < 9; ++i) {
                ASSERT_EQ(AddAt(recorder, kStart + 2 * i), RecordStatus::kOk);
            }
            flash.CutPowerAfter(byte);
            ASSERT_THROW(AddAt(recorder, kStart + 18), PowerCut);
            std::size_t stored = 5;
            ASSERT_NO_FATAL_FAILURE(CheckAfterCut(flash, kStart, kStart + 18, stored)) << byte;
        }
    }
}

}  // namespace
