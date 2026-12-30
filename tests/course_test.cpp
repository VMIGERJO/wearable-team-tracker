#include "team_tracker/course.hpp"

#include <gtest/gtest.h>

using namespace team_tracker;

namespace {

constexpr std::int32_t kMetre = 90;  // of latitude

TEST(Course, FollowsTheDirectionOfWalking) {
    Course course;
    float degrees = 0;
    std::uint32_t now = 100;
    std::int32_t north = 0;
    for (int i = 0; i < 6; ++i) {
        course.Add({north, 0}, ++now);
        north += kMetre;
        EXPECT_FALSE(course.Get(now, degrees)) << "too short to tell";
    }
    for (int i = 0; i < 6; ++i) {
        course.Add({north, 0}, ++now);
        north += kMetre;
    }
    ASSERT_TRUE(course.Get(now, degrees));
    EXPECT_NEAR(degrees, 0, 0.1);
    for (int i = 0; i < 25; ++i) {
        course.Add({north, 0}, ++now);
        north -= kMetre;
    }
    ASSERT_TRUE(course.Get(now, degrees));
    EXPECT_NEAR(degrees, 180, 0.1);
}

TEST(Course, IsUnknownAgainAfterStandingStill) {
    Course course;
    float degrees = 0;
    std::uint32_t now = 0;
    for (std::int32_t i = 0; i < 20; ++i) {
        course.Add({i * kMetre, 0}, ++now);
    }
    EXPECT_TRUE(course.Get(now, degrees));
    for (int i = 0; i < 20; ++i) {
        course.Add({19 * kMetre, 0}, ++now);
    }
    EXPECT_FALSE(course.Get(now, degrees));
}

// The straight line over a gap says nothing about the direction of now.
TEST(Course, StartsAgainAfterAGapWithoutPositions) {
    Course course;
    float degrees = 0;
    course.Add({0, 0}, 1);
    course.Add({5000 * kMetre, 0}, 60);
    EXPECT_FALSE(course.Get(60, degrees));
}

}  // namespace
