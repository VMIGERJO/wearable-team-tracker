#pragma once

#include <string>
#include <vector>

#include "team_tracker/devices.hpp"

// Dots in memory. Tests read the letters back from them, so they see what the wearer sees.
class SimulatedScreen : public team_tracker::Screen {
public:
    SimulatedScreen(int width, int height, bool is_paper)
        : width_(width),
          height_(height),
          is_paper_(is_paper),
          dots_(static_cast<std::size_t>(width * height)) {}

    int Width() const override { return width_; }
    int Height() const override { return height_; }
    void SetDot(int x, int y, bool ink) override;
    bool Refresh() override;
    bool IsBusy() override { return busy_ticks_ > 0; }
    // A twentieth of a second.
    void Tick() { busy_ticks_ -= busy_ticks_ > 0 ? 1 : 0; }
    bool IsPaper() const override { return is_paper_; }
    void Switch(bool on) override { is_on = on; }

    // What is shown, and not what was drawn since. One string for each row of letters, without the
    // spaces at the end. A letter that is not in the font is a '#', which an arrow gives too.
    std::vector<std::string> Rows() const;
    std::string Text() const;  // all rows, each with a line end
    bool Shows(const std::string& text) const { return Text().find(text) != std::string::npos; }
    bool IsInverted(std::size_t row) const;
    // The dots as characters, two rows in one line.
    std::string Picture() const;
    const std::vector<bool>& Shown() const { return shown_; }
    // For a picture that comes from somewhere else.
    void Show(const std::vector<bool>& dots) { shown_ = dots; }

    bool is_on = false;
    int refreshes = 0;

private:
    int Scale() const { return width_ >= 160 ? 2 : 1; }
    bool At(int x, int y) const { return shown_.at(static_cast<std::size_t>(y * width_ + x)); }

    int width_;
    int height_;
    bool is_paper_;
    std::vector<bool> dots_;
    std::vector<bool> shown_ = dots_;
    int busy_ticks_ = 0;
};
