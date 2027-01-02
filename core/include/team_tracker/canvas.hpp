#pragma once

#include <cstddef>
#include <cstdint>

#include "team_tracker/devices.hpp"
#include "team_tracker/words.hpp"

namespace team_tracker {

// Puts letters and arrows on a screen of any size. The letters are 5 by 7 dots, and twice as large
// on screens with small dots.
class Canvas {
public:
    explicit Canvas(Screen& screen);

    int Columns() const { return screen_.Width() / (6 * scale_); }
    int Rows() const { return screen_.Height() / (8 * scale_); }
    // Much wider than high, so that an arrow fits beside the text.
    bool IsWide() const { return 2 * screen_.Width() > 3 * screen_.Height(); }

    void Clear();
    // `inverted` swaps the ink over the whole rest of the row, for warnings.
    void Write(int column, int row, const Words& words, bool inverted = false);
    // Breaks lines between words. Returns the first row below it.
    int WriteLines(int row, const Words& words);
    // Points up for 0 degrees, and turns clockwise. Fills a square of rows.
    void Arrow(int column, int row, int rows, float degrees);

    // A number for what was drawn since Clear. Equal pictures have the same one.
    std::uint32_t Picture() const { return picture_; }

private:
    void Dots(int x, int y, bool ink);
    void Mix(std::uint32_t value) { picture_ = (picture_ ^ value) * 16777619U; }

    Screen& screen_;
    int scale_;
    std::uint32_t picture_ = 0;
};

}  // namespace team_tracker
