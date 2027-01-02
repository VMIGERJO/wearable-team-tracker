// Prints the table in docs/test-report-m6.md: how far the estimate is off after GPS is lost, and
// how many walkers stay inside the circle (TT-10, TT-11). Everything here is simulated, and the
// sizes of the errors are estimates.
//
// Usage: lose_gps [<walks for each line, 1000 without this> [<first seed, 1 without this>]]
#include <cstdio>
#include <cstdlib>

#include "walks_without_gps.hpp"

int main(int count, char** arguments) {
    const int walks = count > 1 ? std::atoi(arguments[1]) : 1000;
    const int first = count > 2 ? std::atoi(arguments[2]) : 1;
    struct Case {
        const char* name;
        Where where;
        int seconds_with_gps;
    };
    const Case cases[] = {{"path, 5 to 30 minutes of GPS", Where::kPath, 0},
                          {"free, 5 to 30 minutes of GPS", Where::kFree, 0},
                          {"path, 1 minute of GPS", Where::kPath, 60},
                          {"free, 1 minute of GPS", Where::kFree, 60}};
    for (const Case& one : cases) {
        std::printf("\n%s\n", one.name);
        std::printf("walked  <=100 m  median  90%%    circle  never outside\n");
        const auto results = WalkManyWithoutGps(static_cast<std::uint32_t>(first), walks, one.where,
                                                one.seconds_with_gps, 3000);
        for (std::size_t mark = 0; mark < LostGps::kMarks.size(); ++mark) {
            const LostGpsSummary at = Summarise(results, mark);
            std::printf("%4.0f m  %5.1f%%   %4.0f m  %4.0f m  %4.0f m  %5.1f%%\n",
                        LostGps::kMarks[mark], 100 * at.at_most_100, at.median_error, at.error_90,
                        at.median_radius, 100 * at.stayed_inside);
        }
    }
    return 0;
}
