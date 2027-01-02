#include "simulated_screen.hpp"

#include <stdexcept>

#include "team_tracker/font.hpp"

using namespace team_tracker;

void SimulatedScreen::SetDot(int x, int y, bool ink) {
    if (x < 0 || x >= width_ || y < 0 || y >= height_) {
        throw std::out_of_range("a dot next to the screen");
    }
    dots_[static_cast<std::size_t>(y * width_ + x)] = ink;
}

bool SimulatedScreen::Refresh() {
    if (busy_ticks_ > 0) {
        throw std::logic_error("the paper was still busy");
    }
    shown_ = dots_;
    ++refreshes;
    busy_ticks_ = is_paper_ ? 40 : 0;  // two seconds
    return true;
}

bool SimulatedScreen::IsInverted(std::size_t row) const {
    // The column of dots behind the last letter of a row is empty, or full.
    const int scale = Scale();
    return At(5 * scale, (static_cast<int>(row) * 8 + 3) * scale);
}

std::vector<std::string> SimulatedScreen::Rows() const {
    const int scale = Scale();
    std::vector<std::string> rows;
    for (int row = 0; row < height_ / (8 * scale); ++row) {
        const bool inverted = IsInverted(static_cast<std::size_t>(row));
        std::string text;
        for (int column = 0; column < width_ / (6 * scale); ++column) {
            Letter letter{};
            for (int x = 0; x < kLetterWidth; ++x) {
                for (int y = 0; y < kLetterHeight; ++y) {
                    const bool ink =
                        At((column * 6 + x) * scale, (row * 8 + y) * scale) != inverted;
                    letter[static_cast<std::size_t>(x)] = static_cast<std::uint8_t>(
                        letter[static_cast<std::size_t>(x)] | (ink ? 1U << y : 0U));
                }
            }
            char found = '#';
            for (std::size_t i = 0; i < kLetters; ++i) {
                found = kFont[i] == letter ? static_cast<char>(kFirstLetter + i) : found;
            }
            text += found;
        }
        text.erase(text.find_last_not_of(' ') + 1);
        rows.push_back(text);
    }
    return rows;
}

std::string SimulatedScreen::Text() const {
    std::string all;
    for (const std::string& row : Rows()) {
        all += row + "\n";
    }
    return all;
}

std::string SimulatedScreen::Picture() const {
    std::string out;
    for (int y = 0; y + 1 < height_; y += 2) {
        for (int x = 0; x < width_; ++x) {
            const bool above = At(x, y);
            const bool below = At(x, y + 1);
            out += above && below ? "\u2588" : above ? "\u2580" : below ? "\u2584" : " ";
        }
        out += "\n";
    }
    return out;
}
