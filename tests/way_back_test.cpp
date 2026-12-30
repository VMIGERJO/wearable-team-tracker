// The way back along the recorded track (TT-09), on tracks that were made up point by point.
#include "team_tracker/way_back.hpp"

#include <gtest/gtest.h>

#include <cmath>
#include <memory>
#include <random>
#include <vector>

#include "sha256_host.hpp"
#include "simulated_flash.hpp"
#include "team_tracker/track_recorder.hpp"
#include "test_support.hpp"

using namespace team_tracker;

namespace {

constexpr Position kOrigin{500000000, 40000000};

Position At(double east, double north) {
    return {kOrigin.latitude + static_cast<std::int32_t>(std::lround(north / 0.0111319)),
            kOrigin.longitude + static_cast<std::int32_t>(std::lround(
                                    east / (0.0111319 * std::cos(50 * 3.14159265 / 180))))};
}

struct Corner {
    double east;
    double north;
};

class WayBackTest : public ::testing::Test {
protected:
    WayBackTest() { way.OnSlot(Encode(WalkMark{})); }

    // One point every 2.6 metres, with an error.
    void Walk(const std::vector<Corner>& corners) {
        for (std::size_t i = 1; i < corners.size(); ++i) {
            const Corner& a = corners[i - 1];
            const Corner& b = corners[i];
            const double length = std::hypot(b.east - a.east, b.north - a.north);
            for (double d = 0; d < length; d += 2.6) {
                way.Add(At(a.east + d / length * (b.east - a.east) + Noise(),
                           a.north + d / length * (b.north - a.north) + Noise()));
            }
        }
        way.Add(At(corners.back().east, corners.back().north));
    }
    double Noise() { return static_cast<double>(random() % 600) / 100 - 3; }

    // Metres between the way and a place.
    float Off(double east, double north) const {
        return route.line.Nearest(route.line.ToSpot(At(east, north)), 0, route.line.Length()).distance;
    }

    std::mt19937 random{6};
    Route route;
    WayBack way{route, WayBack::kStartOfWalk};
};

TEST_F(WayBackTest, TT09_LeadsBackAlongTheTrack) {
    Walk({{0, 0}, {300, 0}, {300, 200}});
    ASSERT_TRUE(way.Finish());
    EXPECT_NEAR(route.line.Length(), 500, 60);
    EXPECT_LT(Distance(route.line.Point(0), route.line.ToSpot(At(300, 200))), 1);
    EXPECT_LT(Distance(route.line.SpotAt(route.line.Length()), route.line.ToSpot(At(0, 0))), 5);
    EXPECT_LT(Off(300, 0), 8);
    ASSERT_EQ(route.cue_count, 1U);
    EXPECT_EQ(route.cues[0].turn, Turn::kFinish);
    EXPECT_EQ(route.cues[0].point, route.line.Count() - 1);
}

TEST_F(WayBackTest, TT09_LeavesOutALoop) {
    // Round a block of 200 m and across the first street again.
    Walk({{0, 0}, {300, 0}, {300, 200}, {100, 200}, {100, -100}});
    ASSERT_TRUE(way.Finish());
    EXPECT_NEAR(route.line.Length(), 200, 25);
    EXPECT_GT(Off(300, 100), 150);
}

TEST_F(WayBackTest, TT09_LeavesOutADeadEnd) {
    Walk({{0, 0}, {200, 0}, {200, 400}, {200, 0}, {400, 0}});
    ASSERT_TRUE(way.Finish());
    EXPECT_NEAR(route.line.Length(), 400, 60);
    EXPECT_GT(Off(200, 200), 150);
}

TEST_F(WayBackTest, TT09_IsShortAfterWalkingBackAlready) {
    Walk({{0, 0}, {800, 0}, {60, 0}});
    ASSERT_TRUE(way.Finish());
    EXPECT_LT(route.line.Length(), 100);
}

TEST_F(WayBackTest, TT09_KeepsTwoStreetsThatRunNextToEachOther) {
    // 40 m apart, for example with a canal in between.
    Walk({{0, 0}, {500, 0}, {500, 40}, {0, 40}});
    ASSERT_TRUE(way.Finish());
    EXPECT_GT(route.line.Length(), 950);
}

TEST_F(WayBackTest, TT09_ALongTrackStaysWithinTheMargin) {
    std::vector<Corner> corners{{0, 0}};
    double direction = 0;
    for (int i = 0; i < 1500; ++i) {
        // Winding, but always further east, so that no loop can be left out.
        direction = 0.8 * direction + (static_cast<double>(random() % 100) - 49.5) / 80;
        corners.push_back({corners.back().east + 30 * std::cos(direction),
                           corners.back().north + 30 * std::sin(direction)});
    }
    Walk(corners);
    ASSERT_TRUE(way.Finish());
    EXPECT_GT(route.line.Length(), 35000);
    EXPECT_LE(route.line.Count(), Line::kMostPoints);
    EXPECT_GT(route.margin, 0);
    EXPECT_LT(route.margin, 35);
    for (const Corner& corner : corners) {
        // The error of the points themselves comes on top.
        ASSERT_LT(Off(corner.east, corner.north), route.margin + 12);
    }
    RecordProperty("margin", std::to_string(route.margin));
}

TEST_F(WayBackTest, TT09_ANewWalkStartsWithNothing) {
    Walk({{0, 0}, {300, 0}});
    WalkMark end;
    end.is_start = false;
    way.OnSlot(Encode(end));
    way.OnSlot(Encode(WalkMark{}));
    EXPECT_FALSE(way.Finish());
}

TEST(SavedPoint, TT09_IsWhereTheWayEnds) {
    Route route;
    for (const std::uint8_t target : {std::uint8_t{2}, std::uint8_t{3}}) {
        WayBack way(route, target);
        way.OnSlot(Encode(WalkMark{}));
        for (std::uint8_t number = 1; number <= 2; ++number) {
            SavedPoint saved;
            saved.number = number;
            saved.position = At(number * 100, 0);
            way.OnSlot(Encode(saved));
            way.Add(At(number * 100 + 50, 0));
        }
        EXPECT_EQ(way.Finish(), target == 2);
        if (target == 2) {
            EXPECT_NEAR(route.line.Length(), 50, 0.5);
        }
    }
}

TEST(SavedPoint, TT09_ComesBackFromTheFlashAsItWas) {
    SimulatedFlash flash(4 * device_kit::kSectorSize, 1);
    std::uint8_t in_second_walk = 0;
    {
        TrackRecorder recorder(flash, HostSha256, 1);
        ASSERT_EQ(recorder.Mount(), RecordStatus::kOk);
        EXPECT_EQ(recorder.SavePoint({5, false}, At(0, 0)), RecordStatus::kNotStarted);
        ASSERT_EQ(recorder.Start({10, false}), RecordStatus::kOk);
        ASSERT_EQ(recorder.Add({12, false}, {true, At(1, 0)}, 0, nullptr), RecordStatus::kOk);
        ASSERT_EQ(recorder.SavePoint({13, true}, At(-120, 340)), RecordStatus::kOk);
        ASSERT_EQ(recorder.SavePoint({14, true}, At(0, 0)), RecordStatus::kOk);
        EXPECT_EQ(recorder.Waiting().count, 0U);  // stored first, so the order is right
        ASSERT_EQ(recorder.Stop({20, false}), RecordStatus::kOk);
        ASSERT_EQ(recorder.Start({30, false}), RecordStatus::kOk);
        EXPECT_EQ(recorder.SavedPoints(), 0);
        ASSERT_EQ(recorder.SavePoint({31, false}, At(0, 0)), RecordStatus::kOk);
        in_second_walk = recorder.SavedPoints();
    }
    EXPECT_EQ(in_second_walk, 1);
    TrackRecorder recorder(flash, HostSha256, 1);
    Collector stored;
    ASSERT_EQ(recorder.Mount(&stored), RecordStatus::kOk);
    EXPECT_EQ(recorder.SavedPoints(), 1);
    ASSERT_EQ(stored.saved.size(), 3U);
    const SavedPoint& saved = stored.saved[0];
    EXPECT_EQ(saved.number, 1);
    EXPECT_EQ(saved.walk, 1);
    EXPECT_EQ(saved.time, 13U);
    EXPECT_TRUE(saved.clock_was_set);
    EXPECT_LT(DistanceMetres(saved.position, At(-120, 340)), 0.1);
    EXPECT_EQ(stored.saved[1].number, 2);
    EXPECT_EQ(stored.saved[2].walk, 2);
}

}  // namespace
