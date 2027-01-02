// The position without GPS (TT-10), with steps and a compass whose errors are known exactly.
// walks_without_gps_test.cpp has the whole walks.
#include "team_tracker/dead_reckoning.hpp"

#include <gtest/gtest.h>

#include <cmath>

using namespace team_tracker;

namespace {

constexpr Position kStart{515000000, 30000000};
constexpr float kCadence = 2.0F;

// Someone who takes two steps every second, and whose compass is off by `compass_error` degrees.
class Walker {
public:
    void Go(int seconds, float direction, bool has_gps, bool has_compass = true) {
        for (; seconds > 0; --seconds) {
            const float metres = 2 * step;
            const float radians = direction * 0.01745329F;
            real.east += metres * std::sin(radians);
            real.north += metres * std::cos(radians);
            const float shown = std::fmod(direction - compass_error + 360.0F, 360.0F);
            reckoning.Walk(2, kCadence, has_compass ? &shown : nullptr);
            Look(has_gps);
        }
    }
    void Stand(int seconds, bool has_gps) {
        const float shown = 0.0F;
        for (; seconds > 0; --seconds) {
            reckoning.Walk(0, kCadence, &shown);
            Look(has_gps);
        }
    }
    void Look(bool has_gps) {
        const Position here = Moved(kStart, real);
        reckoning.Gps(has_gps ? &here : nullptr);
    }
    // Round a square of 500 metres, a bit more than once.
    void Learn() {
        for (const float direction : {0.0F, 90.0F, 180.0F, 270.0F, 0.0F}) {
            Go(330, direction, true);
        }
    }
    float Error() const {
        Position estimate;
        float radius = 0.0F;
        EXPECT_TRUE(reckoning.Get(estimate, radius));
        return Distance(OffsetMetres(kStart, estimate), real);
    }
    float Radius() const {
        Position estimate;
        float radius = 0.0F;
        EXPECT_TRUE(reckoning.Get(estimate, radius));
        return radius;
    }

    float step = 0.78F;
    float compass_error = 0.0F;
    Spot real;
    DeadReckoning reckoning;
};

TEST(DeadReckoning, TT10_WithoutAStartThereIsNoPosition) {
    DeadReckoning reckoning;
    const float north = 0.0F;
    reckoning.Walk(2, kCadence, &north);
    reckoning.Gps(nullptr);
    Position position;
    float radius = 0.0F;
    EXPECT_FALSE(reckoning.Get(position, radius));
}

TEST(DeadReckoning, TT10_LearnsTheStepsAndTheCompassWhileGpsWorks) {
    Walker walker;
    walker.step = 0.64F;
    walker.compass_error = 12.0F;
    walker.Learn();
    EXPECT_NEAR(walker.reckoning.StepLength(kCadence), 0.64F, 0.02F);
    for (const float direction : {45.0F, 200.0F}) {
        walker.Go(500, direction, false);
    }
    EXPECT_LT(walker.Error(), 40);  // of 1,280 m. Without learning, the compass alone is off 130 m
    EXPECT_LT(walker.Error(), walker.Radius());
}

TEST(DeadReckoning, TT10_TheCircleGrowsAndNeverShrinksWithoutGps) {
    Walker walker;
    walker.Learn();
    const float at_first = walker.Radius();
    float before = at_first;
    for (int minute = 0; minute < 20; ++minute) {
        walker.Go(60, minute < 10 ? 30.0F : 210.0F, false);  // back to where it began
        EXPECT_GE(walker.Radius(), before);
        before = walker.Radius();
    }
    EXPECT_GT(before, 2 * at_first);
    walker.Look(true);
    EXPECT_EQ(walker.Radius(), at_first);
    EXPECT_LT(walker.Error(), 0.1F);
}

TEST(DeadReckoning, TT10_WhoStandsStillStaysThereAndKeepsTheCircle) {
    Walker walker;
    walker.Learn();
    walker.Go(100, 90.0F, false);
    const float radius = walker.Radius();
    const float error = walker.Error();
    walker.Stand(600, false);
    EXPECT_EQ(walker.Radius(), radius);
    EXPECT_EQ(walker.Error(), error);
}

// Every metre without a direction can be one in any direction.
TEST(DeadReckoning, TT10_WithoutACompassTheCircleGrowsWithEveryStep) {
    Walker walker;
    walker.Learn();
    walker.Look(true);
    const float radius = walker.Radius();
    walker.Go(100, 90.0F, false, false);
    EXPECT_NEAR(walker.Radius(), radius + 200 * walker.step, 10);
    EXPECT_LT(walker.Error(), walker.Radius());
}

// Ten kilometres by car, with a few shakes that look like steps.
TEST(DeadReckoning, TT10_ARideTeachesNothing) {
    Walker walker;
    walker.Learn();
    const float learned = walker.reckoning.StepLength(kCadence);
    const float east = 90.0F;
    for (int second = 0; second < 600; ++second) {
        walker.real.east += 16;
        walker.reckoning.Walk(second % 2 == 0 ? 1 : 0, kCadence, &east);
        walker.Look(true);
    }
    EXPECT_NEAR(walker.reckoning.StepLength(kCadence), learned, 0.01F);
}

}  // namespace
