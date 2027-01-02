// The correction of the compass (TT-10).
#include "team_tracker/magnetic_north.hpp"

#include <gtest/gtest.h>

#include <cmath>

using namespace team_tracker;

namespace {

constexpr std::uint32_t kStartOf2025 = 1735689600;
constexpr std::uint32_t kHalfYear = 15778800;
constexpr std::uint32_t kMiddleOf2027 = kStartOf2025 + 5 * kHalfYear;

Position At(int latitude, int longitude) { return {latitude * 10000000, longitude * 10000000}; }

// The rows for sea level in the test values that the makers publish with the model:
// https://www.ncei.noaa.gov/sites/default/files/2025-02/WMM2025testvalues.pdf
TEST(MagneticNorth, TT10_GivesThePublishedTestValues) {
    EXPECT_NEAR(MagneticNorth(At(80, 0), kStartOf2025), 1.28, 0.006);
    EXPECT_NEAR(MagneticNorth(At(0, 120), kStartOf2025), -0.16, 0.006);
    EXPECT_NEAR(MagneticNorth(At(-80, -120), kStartOf2025), 68.78, 0.006);
    EXPECT_NEAR(MagneticNorth(At(80, 0), kMiddleOf2027), 2.59, 0.006);
    EXPECT_NEAR(MagneticNorth(At(0, 120), kMiddleOf2027), -0.24, 0.006);
    EXPECT_NEAR(MagneticNorth(At(-80, -120), kMiddleOf2027), 68.49, 0.006);
}

TEST(MagneticNorth, TT10_ADateOutsideTheModelCountsAsItsNearestEnd) {
    const Position place = At(51, 4);
    EXPECT_EQ(MagneticNorth(place, 0), MagneticNorth(place, kStartOf2025));
    EXPECT_EQ(MagneticNorth(place, 0xFFFFFFFF),
              MagneticNorth(place, kStartOf2025 + 10 * kHalfYear));
}

TEST(MagneticNorth, TT10_APoleGivesANumber) {
    EXPECT_LE(std::abs(MagneticNorth(At(90, 0), kStartOf2025)), 180.0F);
    EXPECT_LE(std::abs(MagneticNorth(At(-90, 0), kStartOf2025)), 180.0F);
}

}  // namespace
