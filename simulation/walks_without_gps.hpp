#pragma once

#include <array>
#include <cstdint>
#include <vector>

// Someone who walks with the whole tracker on, and loses GPS for the rest of the walk (TT-10,
// TT-11).
struct LostGps {
    // Metres walked since GPS was lost at which the estimate is compared with the real place.
    static constexpr std::array<double, 6> kMarks{100, 250, 500, 1000, 2000, 3000};
    static constexpr std::size_t kAfterOneKilometre = 3;

    std::array<double, kMarks.size()> error{};   // metres
    std::array<double, kMarks.size()> radius{};  // metres
    // Whether the walker was inside the circle in every second up to that mark.
    std::array<bool, kMarks.size()> stayed_inside{};
};

enum class Where {
    kPath,  // round the path, from a random place on it
    kFree,  // anywhere, with a turn every few minutes
};

// Each seed is another walker on another walk. GPS works for `seconds_with_gps`, or for 5 to 30
// minutes when that is 0.
LostGps WalkWithoutGps(std::uint32_t seed, Where where, int seconds_with_gps, double metres);

// The walks with the seeds from `first` on, divided over the processors.
std::vector<LostGps> WalkManyWithoutGps(std::uint32_t first, int count, Where where,
                                        int seconds_with_gps, double metres);

// What the results say at one of the marks.
struct LostGpsSummary {
    double at_most_100 = 0;    // share of the walks
    double stayed_inside = 0;  // share of the walks
    double median_error = 0;
    double error_90 = 0;  // 90% of the walks have less
    double median_radius = 0;
};
LostGpsSummary Summarise(const std::vector<LostGps>& walks, std::size_t mark);
