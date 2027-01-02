#include "team_tracker/canvas.hpp"

#include <algorithm>
#include <cmath>

#include "team_tracker/font.hpp"

namespace team_tracker {
namespace {
constexpr int kCellWidth = kLetterWidth + 1;
constexpr int kCellHeight = kLetterHeight + 1;
constexpr int kWidthForLarge = 160;
}  // namespace

Canvas::Canvas(Screen& screen) : screen_(screen), scale_(screen.Width() >= kWidthForLarge ? 2 : 1) {}

void Canvas::Clear() {
    picture_ = 2166136261U;
    for (int y = 0; y < screen_.Height(); ++y) {
        for (int x = 0; x < screen_.Width(); ++x) {
            screen_.SetDot(x, y, false);
        }
    }
}

// One dot of a letter.
void Canvas::Dots(int x, int y, bool ink) {
    for (int down = 0; down < scale_; ++down) {
        for (int right = 0; right < scale_; ++right) {
            const int at_x = x * scale_ + right;
            const int at_y = y * scale_ + down;
            if (at_x < screen_.Width() && at_y < screen_.Height()) {
                screen_.SetDot(at_x, at_y, ink);
            }
        }
    }
}

void Canvas::Write(int column, int row, const Words& words, bool inverted) {
    if (row < 0 || row >= Rows() || column < 0) {
        return;
    }
    Mix(static_cast<std::uint32_t>(row << 8 | column << 1) | (inverted ? 1U : 0U));
    const auto length = static_cast<int>(words.Length());
    for (int i = 0; column + i < Columns(); ++i) {
        if (i >= length && !inverted) {
            break;
        }
        const char letter = i < length ? words.Text()[i] : ' ';
        Mix(static_cast<std::uint8_t>(letter));
        const Letter& drawn = kFont[static_cast<std::size_t>(letter - kFirstLetter) % kLetters];
        for (int x = 0; x < kCellWidth; ++x) {
            const std::uint32_t dots = x < kLetterWidth ? drawn[static_cast<std::size_t>(x)] : 0U;
            for (int y = 0; y < kCellHeight; ++y) {
                const bool ink = (dots >> static_cast<unsigned>(y) & 1U) != 0;
                Dots((column + i) * kCellWidth + x, row * kCellHeight + y, ink != inverted);
            }
        }
    }
}

int Canvas::WriteLines(int row, const Words& words) {
    const auto columns = static_cast<std::size_t>(Columns());
    const char* text = words.Text();
    std::size_t at = 0;
    while (at < words.Length()) {
        std::size_t end = std::min(at + columns, words.Length());
        if (end < words.Length() && text[end] != ' ') {
            std::size_t space = end;
            while (space > at && text[space] != ' ') {
                --space;
            }
            end = space > at ? space : end;
        }
        Words line;
        for (std::size_t i = at; i < end; ++i) {
            line.Add(text[i]);
        }
        Write(0, row, line);
        ++row;
        at = end < words.Length() && text[end] == ' ' ? end + 1 : end;
    }
    return row;
}

void Canvas::Arrow(int column, int row, int rows, float degrees) {
    const int size = rows * kCellHeight * scale_;
    const int left = column * kCellWidth * scale_;
    const int top = row * kCellHeight * scale_;
    // To three degrees, or an arrow that trembles would draw a new picture each time.
    const auto steps = static_cast<int>(std::lround(degrees / 3.0F));
    Mix(0x10000U | static_cast<std::uint32_t>((steps % 120 + 120) % 120));
    const float angle = static_cast<float>(steps) * 3.0F * 0.01745329F;
    const float cosine = std::cos(angle);
    const float sine = std::sin(angle);
    const float half = static_cast<float>(size) / 2.0F;
    for (int y = 0; y < size; ++y) {
        for (int x = 0; x < size; ++x) {
            const float right = (static_cast<float>(x) + 0.5F - half) / half;
            const float down = (static_cast<float>(y) + 0.5F - half) / half;
            // Turned back, so that the arrow points up. From -1 to 1 in both directions.
            const float across = std::abs(right * cosine + down * sine);
            const float up = right * sine - down * cosine;
            const bool is_head = up > 0.0F && across < 0.7F * (0.95F - up);
            const bool is_shaft = up <= 0.0F && up > -0.9F && across < 0.22F;
            if (is_head || is_shaft) {
                screen_.SetDot(left + x, top + y, true);
            }
        }
    }
}

}  // namespace team_tracker
