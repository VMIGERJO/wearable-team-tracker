#include "team_tracker/magnetic_north.hpp"

#include <algorithm>
#include <array>
#include <cmath>

namespace team_tracker {
namespace {

// One wave of the field around the earth: its size in nanotesla at the start of 2025, and how much
// that changes in a year.
struct Wave {
    float g;
    float h;
    float g_change;
    float h_change;
};

constexpr int kDegrees = 12;

// The coefficients of the World Magnetic Model 2025, by NOAA and the British Geological Survey, in
// the public domain. Ordered by degree n from 1, and then by order m from 0 to n.
constexpr std::array<Wave, 90> kModel{{
    {-29351.8F, 0.0F, 12.0F, 0.0F}, {-1410.8F, 4545.4F, 9.7F, -21.5F},
    {-2556.6F, 0.0F, -11.6F, 0.0F}, {2951.1F, -3133.6F, -5.2F, -27.7F},
    {1649.3F, -815.1F, -8.0F, -12.1F}, {1361.0F, 0.0F, -1.3F, 0.0F},
    {-2404.1F, -56.6F, -4.2F, 4.0F}, {1243.8F, 237.5F, 0.4F, -0.3F},
    {453.6F, -549.5F, -15.6F, -4.1F}, {895.0F, 0.0F, -1.6F, 0.0F}, {799.5F, 278.6F, -2.4F, -1.1F},
    {55.7F, -133.9F, -6.0F, 4.1F}, {-281.1F, 212.0F, 5.6F, 1.6F}, {12.1F, -375.6F, -7.0F, -4.4F},
    {-233.2F, 0.0F, 0.6F, 0.0F}, {368.9F, 45.4F, 1.4F, -0.5F}, {187.2F, 220.2F, 0.0F, 2.2F},
    {-138.7F, -122.9F, 0.6F, 0.4F}, {-142.0F, 43.0F, 2.2F, 1.7F}, {20.9F, 106.1F, 0.9F, 1.9F},
    {64.4F, 0.0F, -0.2F, 0.0F}, {63.8F, -18.4F, -0.4F, 0.3F}, {76.9F, 16.8F, 0.9F, -1.6F},
    {-115.7F, 48.8F, 1.2F, -0.4F}, {-40.9F, -59.8F, -0.9F, 0.9F}, {14.9F, 10.9F, 0.3F, 0.7F},
    {-60.7F, 72.7F, 0.9F, 0.9F}, {79.5F, 0.0F, 0.0F, 0.0F}, {-77.0F, -48.9F, -0.1F, 0.6F},
    {-8.8F, -14.4F, -0.1F, 0.5F}, {59.3F, -1.0F, 0.5F, -0.8F}, {15.8F, 23.4F, -0.1F, 0.0F},
    {2.5F, -7.4F, -0.8F, -1.0F}, {-11.1F, -25.1F, -0.8F, 0.6F}, {14.2F, -2.3F, 0.8F, -0.2F},
    {23.2F, 0.0F, -0.1F, 0.0F}, {10.8F, 7.1F, 0.2F, -0.2F}, {-17.5F, -12.6F, 0.0F, 0.5F},
    {2.0F, 11.4F, 0.5F, -0.4F}, {-21.7F, -9.7F, -0.1F, 0.4F}, {16.9F, 12.7F, 0.3F, -0.5F},
    {15.0F, 0.7F, 0.2F, -0.6F}, {-16.8F, -5.2F, 0.0F, 0.3F}, {0.9F, 3.9F, 0.2F, 0.2F},
    {4.6F, 0.0F, 0.0F, 0.0F}, {7.8F, -24.8F, -0.1F, -0.3F}, {3.0F, 12.2F, 0.1F, 0.3F},
    {-0.2F, 8.3F, 0.3F, -0.3F}, {-2.5F, -3.3F, -0.3F, 0.3F}, {-13.1F, -5.2F, 0.0F, 0.2F},
    {2.4F, 7.2F, 0.3F, -0.1F}, {8.6F, -0.6F, -0.1F, -0.2F}, {-8.7F, 0.8F, 0.1F, 0.4F},
    {-12.9F, 10.0F, -0.1F, 0.1F}, {-1.3F, 0.0F, 0.1F, 0.0F}, {-6.4F, 3.3F, 0.0F, 0.0F},
    {0.2F, 0.0F, 0.1F, 0.0F}, {2.0F, 2.4F, 0.1F, -0.2F}, {-1.0F, 5.3F, 0.0F, 0.1F},
    {-0.6F, -9.1F, -0.3F, -0.1F}, {-0.9F, 0.4F, 0.0F, 0.1F}, {1.5F, -4.2F, -0.1F, 0.0F},
    {0.9F, -3.8F, -0.1F, -0.1F}, {-2.7F, 0.9F, 0.0F, 0.2F}, {-3.9F, -9.1F, 0.0F, 0.0F},
    {2.9F, 0.0F, 0.0F, 0.0F}, {-1.5F, 0.0F, 0.0F, 0.0F}, {-2.5F, 2.9F, 0.0F, 0.1F},
    {2.4F, -0.6F, 0.0F, 0.0F}, {-0.6F, 0.2F, 0.0F, 0.1F}, {-0.1F, 0.5F, -0.1F, 0.0F},
    {-0.6F, -0.3F, 0.0F, 0.0F}, {-0.1F, -1.2F, 0.0F, 0.1F}, {1.1F, -1.7F, -0.1F, 0.0F},
    {-1.0F, -2.9F, -0.1F, 0.0F}, {-0.2F, -1.8F, -0.1F, 0.0F}, {2.6F, -2.3F, -0.1F, 0.0F},
    {-2.0F, 0.0F, 0.0F, 0.0F}, {-0.2F, -1.3F, 0.0F, 0.0F}, {0.3F, 0.7F, 0.0F, 0.0F},
    {1.2F, 1.0F, 0.0F, -0.1F}, {-1.3F, -1.4F, 0.0F, 0.1F}, {0.6F, 0.0F, 0.0F, 0.0F},
    {0.6F, 0.6F, 0.1F, 0.0F}, {0.5F, -0.1F, 0.0F, 0.0F}, {-0.1F, 0.8F, 0.0F, 0.0F},
    {-0.4F, 0.1F, 0.0F, 0.0F}, {-0.2F, -1.0F, -0.1F, 0.0F}, {-1.3F, 0.1F, 0.0F, 0.0F},
    {-0.7F, 0.2F, -0.1F, -0.1F},
}};
static_assert(kModel.size() == kDegrees * (kDegrees + 3) / 2);

constexpr double kRadians = 3.14159265358979323846 / 180;

double YearsSince2025(std::uint32_t unix_seconds) {
    constexpr double kStart = 1735689600;
    constexpr double kYear = 365.25 * 86400;
    // The makers promise their accuracy until the end of 2029.
    return std::clamp((unix_seconds - kStart) / kYear, 0.0, 5.0);
}

}  // namespace

// A sum of waves over a sphere (spherical harmonics). Each needs a Legendre function, and every one
// of those follows from the two before it with the same m, so nothing has to be kept in a table.
float MagneticNorth(const Position& position, std::uint32_t unix_seconds) {
    const double years = YearsSince2025(unix_seconds);
    // At a pole there is no north or east.
    const double latitude = std::clamp(position.latitude / 1e7, -89.99, 89.99) * kRadians;
    const double longitude = position.longitude / 1e7 * kRadians;

    // The earth is a little flat, and the model counts from its middle.
    constexpr double kEquator = 6378.137;  // kilometres
    constexpr double kFlat = 0.00669437999014;
    constexpr double kModelRadius = 6371.2;
    const double to_axis = kEquator / std::sqrt(1 - kFlat * std::pow(std::sin(latitude), 2));
    const double out = to_axis * std::cos(latitude);
    const double up = to_axis * (1 - kFlat) * std::sin(latitude);
    const double radius = std::hypot(out, up);
    const double sine = out / radius;  // of the angle from the north pole
    const double cosine = up / radius;

    double north = 0;
    double east = 0;
    double down = 0;
    double diagonal = 1;  // the Legendre function with n = m, and its slope
    double diagonal_slope = 0;
    for (int m = 0; m <= kDegrees; ++m) {
        if (m > 0) {
            const double scale = m == 1 ? 1 : std::sqrt(1 - 0.5 / m);
            diagonal_slope = scale * (sine * diagonal_slope + cosine * diagonal);
            diagonal *= scale * sine;
        }
        double value = diagonal;
        double slope = diagonal_slope;
        double before = 0;
        double slope_before = 0;
        for (int n = m; n <= kDegrees; ++n) {
            if (n > m) {
                const double a = 2 * n - 1;
                const double b = std::sqrt((n - 1) * (n - 1) - m * m);
                const double c = std::sqrt(n * n - m * m);
                const double next = (a * cosine * value - b * before) / c;
                const double next_slope =
                    (a * (cosine * slope - sine * value) - b * slope_before) / c;
                before = value;
                slope_before = slope;
                value = next;
                slope = next_slope;
            }
            if (n == 0) {
                continue;
            }
            const Wave& wave = kModel[static_cast<std::size_t>(n * (n + 1) / 2 + m - 1)];
            const double g = wave.g + years * wave.g_change;
            const double h = wave.h + years * wave.h_change;
            const double size = std::pow(kModelRadius / radius, n + 2);
            const double along = g * std::cos(m * longitude) + h * std::sin(m * longitude);
            const double across = g * std::sin(m * longitude) - h * std::cos(m * longitude);
            north += size * along * slope;
            east += size * m * across * value / sine;
            down -= size * (n + 1) * along * value;
        }
    }
    // From the sphere to the real horizon.
    const double tilt = std::atan2(up, out) - latitude;
    north = north * std::cos(tilt) - down * std::sin(tilt);
    return static_cast<float>(std::atan2(east, north) / kRadians);
}

}  // namespace team_tracker
