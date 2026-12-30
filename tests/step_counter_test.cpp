#include "team_tracker/step_counter.hpp"

#include <gtest/gtest.h>

#include "simulated_walk.hpp"

using namespace team_tracker;

namespace {

class StepsAtSpeed : public ::testing::TestWithParam<double> {};

TEST_P(StepsAtSpeed, CountsWithinTwoPercentInHalfAnHour) {
    SimulatedWalk walk(3);
    walk.SetSpeed(GetParam());
    SimulatedMotion motion(walk);
    StepCounter counter;
    std::array<Acceleration, 50> samples{};
    for (int second = 0; second < 1800; ++second) {
        walk.AdvanceSecond();
        counter.Add(samples.data(), motion.Read(samples.data(), samples.size()));
    }
    EXPECT_NEAR(counter.Steps(), walk.TrueSteps(), walk.TrueSteps() * 0.02);
}
INSTANTIATE_TEST_SUITE_P(Speeds, StepsAtSpeed, ::testing::Values(0.9, 1.3, 1.7, 2.8));

TEST(StepCounter, StandingStillIsNoStep) {
    SimulatedWalk walk(4);
    walk.SetStanding(true);
    SimulatedMotion motion(walk);
    StepCounter counter;
    std::array<Acceleration, 50> samples{};
    for (int second = 0; second < 1800; ++second) {
        walk.AdvanceSecond();
        counter.Add(samples.data(), motion.Read(samples.data(), samples.size()));
    }
    EXPECT_EQ(counter.Steps(), 0U);
}

TEST(StepCounter, OneKnockIsAtMostOneStep) {
    StepCounter counter;
    std::vector<Acceleration> samples(200, {0, 0, 1000});
    samples[100] = {0, 0, 4000};
    samples[101] = {0, 0, -500};
    counter.Add(samples.data(), samples.size());
    EXPECT_LE(counter.Steps(), 1U);
}

}  // namespace
