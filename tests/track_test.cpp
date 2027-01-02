// The bytes of the track in flash (TT-14).
#include "team_tracker/track.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>

using namespace team_tracker;

namespace {

constexpr std::int32_t kRounding = 5;  // in 1e-7 of a degree, about 6 cm

void ExpectSame(const TrackPart& a, const TrackPart& b) {
    EXPECT_EQ(a.walk, b.walk);
    EXPECT_EQ(a.time, b.time);
    EXPECT_EQ(a.clock_was_set, b.clock_was_set);
    EXPECT_EQ(a.steps, b.steps);
    EXPECT_EQ(a.has_heading, b.has_heading);
    ASSERT_EQ(a.count, b.count);
    for (std::size_t i = 0; i < a.count; ++i) {
        ASSERT_EQ(a.points[i].has_position, b.points[i].has_position) << i;
        EXPECT_NEAR(a.points[i].position.latitude, b.points[i].position.latitude, kRounding);
        EXPECT_NEAR(a.points[i].position.longitude, b.points[i].position.longitude, kRounding);
    }
}

TrackPart Example() {
    TrackPart part;
    part.walk = 513;
    part.time = 1800000000;
    part.clock_was_set = true;
    part.count = 5;
    for (int i = 0; i < 5; ++i) {
        // South and west of the first point, so the differences are negative.
        part.points[static_cast<std::size_t>(i)] = {true, {515123456 - 271 * i, 30765432 - 399 * i}};
    }
    part.steps = 18;
    return part;
}

TEST(Track, TT14_PartComesBackAsItWas) {
    device_kit::SlotBytes slot;
    ASSERT_TRUE(Encode(Example(), slot));
    EXPECT_EQ(KindOf(slot), SlotKind::kPart);
    ExpectSame(DecodePart(slot), Example());
}

TEST(Track, TT14_WorksOnTheOtherHalvesOfTheWorld) {
    TrackPart part = Example();
    for (auto& point : part.points) {
        point.position = {-point.position.latitude, -1799999990 + point.position.longitude % 1000};
    }
    device_kit::SlotBytes slot;
    ASSERT_TRUE(Encode(part, slot));
    ExpectSame(DecodePart(slot), part);
}

TEST(Track, TT14_EveryMixOfPointsWithoutPosition) {
    for (unsigned present = 0; present < 32; ++present) {
        for (std::size_t count = 1; count <= kPointsPerSlot; ++count) {
            TrackPart part = Example();
            part.count = count;
            for (std::size_t i = 0; i < kPointsPerSlot; ++i) {
                if ((present >> i & 1U) == 0 || i >= count) {
                    part.points[i] = {};
                }
            }
            device_kit::SlotBytes slot;
            ASSERT_TRUE(Encode(part, slot));
            ASSERT_NO_FATAL_FAILURE(ExpectSame(DecodePart(slot), part)) << present;
        }
    }
}

TEST(Track, TT14_RefusesPointsThatAreTooFarApart) {
    TrackPart part = Example();
    part.points[4].position.latitude = part.points[0].position.latitude + 20470;
    device_kit::SlotBytes slot;
    EXPECT_TRUE(Encode(part, slot));
    ExpectSame(DecodePart(slot), part);
    part.points[4].position.latitude += 20;
    EXPECT_FALSE(Encode(part, slot));
}

TEST(Track, TT14_HeadingIsWithinOneDegree) {
    for (std::uint32_t heading = 0; heading < 36000; ++heading) {
        TrackPart part = Example();
        part.has_heading = true;
        part.heading = static_cast<std::uint16_t>(heading);
        device_kit::SlotBytes slot;
        ASSERT_TRUE(Encode(part, slot));
        const int difference = std::abs(int{DecodePart(slot).heading} - static_cast<int>(heading));
        ASSERT_LE(std::min(difference, 36000 - difference), 71) << heading;
    }
}

TEST(Track, TT14_StartAndEndOfAWalk) {
    for (const bool is_start : {true, false}) {
        WalkMark mark;
        mark.is_start = is_start;
        mark.walk = 65535;
        mark.time = 77;
        mark.device_id = 0x0123456789ABCDEF;
        const auto slot = Encode(mark);
        EXPECT_EQ(KindOf(slot), SlotKind::kMark);
        const WalkMark back = DecodeMark(slot);
        EXPECT_EQ(back.is_start, is_start);
        EXPECT_EQ(back.walk, mark.walk);
        EXPECT_EQ(back.time, mark.time);
        EXPECT_FALSE(back.clock_was_set);
        EXPECT_EQ(back.device_id, mark.device_id);
    }
}

TEST(Track, TT14_ExactBytes) {
    device_kit::SlotBytes slot;
    ASSERT_TRUE(Encode(Example(), slot));
    // Marker, version and kind, flags, count, and the time with its lowest byte first.
    const std::array<std::uint8_t, 8> start{0x7A, 0x13, 0x3F, 5, 0x00, 0xD2, 0x49, 0x6B};
    EXPECT_TRUE(std::equal(start.begin(), start.end(), slot.begin()));
    EXPECT_EQ(slot[28], 18);
    EXPECT_EQ(slot[30], 1);
    EXPECT_EQ(slot[31], 2);
}

// Software from before this kind skips the slot, and shows a gap and not a wrong track.
TEST(Track, TT10_EstimatesAreAKindOfTheirOwn) {
    TrackPart part = Example();
    part.is_estimated = true;
    part.has_heading = true;
    part.heading = 9000;
    for (const auto& [radius, stored] : {std::pair{0.0F, 0.0F}, {15.1F, 20.0F}, {1275.0F, 1275.0F},
                                         {9000.0F, 1275.0F}}) {
        part.radius = radius;
        device_kit::SlotBytes slot;
        ASSERT_TRUE(Encode(part, slot));
        EXPECT_EQ(slot[1], 0x15);
        EXPECT_EQ(KindOf(slot), SlotKind::kPart);
        const TrackPart back = DecodePart(slot);
        EXPECT_TRUE(back.is_estimated);
        EXPECT_FALSE(back.has_heading);
        EXPECT_EQ(back.steps, part.steps);
        for (std::size_t i = 0; i < part.count; ++i) {
            EXPECT_TRUE(back.points[i].is_estimated);
            EXPECT_EQ(back.points[i].radius, stored);
            EXPECT_NEAR(back.points[i].position.latitude, part.points[i].position.latitude,
                        kRounding);
        }
    }
}

TEST(Track, SkipsWhatItDoesNotKnow) {
    device_kit::SlotBytes slot;
    ASSERT_TRUE(Encode(Example(), slot));
    for (const auto& [place, value] : {std::pair{0, 0x7B}, {1, 0x23}, {1, 0x16}, {3, 0}, {3, 6}}) {
        auto changed = slot;
        changed[static_cast<std::size_t>(place)] = static_cast<std::uint8_t>(value);
        EXPECT_FALSE(IsKnownSlot(changed)) << place;
    }
}

}  // namespace
