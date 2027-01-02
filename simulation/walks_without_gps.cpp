#include "walks_without_gps.hpp"

#include <algorithm>
#include <cmath>
#include <functional>
#include <thread>

#include "sha256_host.hpp"
#include "simulated_flash.hpp"
#include "simulated_walk.hpp"
#include "team_tracker/tracker.hpp"

LostGps WalkWithoutGps(std::uint32_t seed, Where where, int seconds_with_gps, double metres) {
    SimulatedWalk walk(seed, Person::Random(seed));
    Noise noise(seed ^ 0x4C4F5354U);
    walk.StartAt(noise.Uniform() * walk.Way().Length());
    if (seconds_with_gps == 0) {
        seconds_with_gps = 300 + static_cast<int>(1500 * noise.Uniform());
    }
    SimulatedGps gps(walk);
    SimulatedMotion motion(walk);
    SimulatedCompass compass(walk);
    SimulatedClock clock(walk);
    SimulatedFlash flash(2 * device_kit::kSectorSize, seed);
    team_tracker::TrackerDevices devices{clock, flash};
    devices.gps = &gps;
    devices.motion = &motion;
    devices.compass = &compass;
    // It is not started, so it finds its position and records nothing. That saves time.
    team_tracker::Tracker tracker(devices, HostSha256, 1);

    LostGps result;
    bool is_inside = true;
    double lost_at = 0;
    double next_turn = 0;
    std::size_t mark = 0;
    for (int second = 0; mark < LostGps::kMarks.size() && LostGps::kMarks[mark] <= metres;
         ++second) {
        if (where == Where::kFree && second >= next_turn) {
            walk.Steer(second == 0 ? 360 * noise.Uniform()
                                   : walk.TrueDirection() + 60 * noise.Normal());
            next_turn = second + 30 + 200 * noise.Uniform();
        }
        if (second == seconds_with_gps) {
            walk.BlockGps(true);
            lost_at = walk.Walked();
        }
        walk.AdvanceSecond();
        tracker.Second();
        if (second < seconds_with_gps) {
            continue;
        }
        const team_tracker::TrackPoint& here = tracker.Here();
        const Place estimate = ToPlace(here.position);
        const Place real = walk.TruePlace();
        const double error = std::hypot(estimate.east - real.east, estimate.north - real.north);
        const double radius = static_cast<double>(here.radius);
        is_inside = is_inside && here.is_estimated && error <= radius;
        if (walk.Walked() - lost_at >= LostGps::kMarks[mark]) {
            result.error[mark] = error;
            result.radius[mark] = radius;
            result.stayed_inside[mark] = is_inside;
            ++mark;
        }
    }
    return result;
}

std::vector<LostGps> WalkManyWithoutGps(std::uint32_t first, int count, Where where,
                                        int seconds_with_gps, double metres) {
    std::vector<LostGps> walks(static_cast<std::size_t>(count));
    const std::size_t threads = std::max(1U, std::thread::hardware_concurrency());
    std::vector<std::thread> running;
    for (std::size_t thread = 0; thread < threads; ++thread) {
        running.emplace_back([&, thread] {
            for (std::size_t i = thread; i < walks.size(); i += threads) {
                walks[i] = WalkWithoutGps(first + static_cast<std::uint32_t>(i), where,
                                          seconds_with_gps, metres);
            }
        });
    }
    for (std::thread& thread : running) {
        thread.join();
    }
    return walks;
}

LostGpsSummary Summarise(const std::vector<LostGps>& walks, std::size_t mark) {
    std::vector<double> errors;
    std::vector<double> radii;
    LostGpsSummary summary;
    for (const LostGps& walk : walks) {
        errors.push_back(walk.error[mark]);
        radii.push_back(walk.radius[mark]);
        summary.at_most_100 += walk.error[mark] <= 100 ? 1 : 0;
        summary.stayed_inside += walk.stayed_inside[mark] ? 1 : 0;
    }
    std::sort(errors.begin(), errors.end());
    std::sort(radii.begin(), radii.end());
    summary.at_most_100 /= static_cast<double>(walks.size());
    summary.stayed_inside /= static_cast<double>(walks.size());
    summary.median_error = errors[errors.size() / 2];
    summary.error_90 = errors[errors.size() * 9 / 10];
    summary.median_radius = radii[radii.size() / 2];
    return summary;
}
