#pragma once

#include <memory>

#include "bench.hpp"

// The program for one board, on one processor. Each pair has a file that fills this in, in the
// folder of the board.
struct UnderTest {
    const char* name;
    int width;
    int height;
    bool is_paper;
    bool has_watchdog;
    double longest_start;  // seconds from power-on to the first picture
    std::unique_ptr<Processor> (*make)();
};
extern const UnderTest kUnderTest;
