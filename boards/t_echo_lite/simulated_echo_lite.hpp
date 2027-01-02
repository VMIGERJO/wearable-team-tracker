#pragma once

#include "bench_board.hpp"
#include "echo_lite.hpp"

// The simulated chips of a T-Echo Lite, with their wires, and the program for it.
class SimulatedEchoLite : public BenchBoard {
public:
    SimulatedEchoLite(Ask ask, device_kit::Clock& clock, team_tracker::Delay& delay,
                      device_kit::FlashDevice& flash);

    EchoLite& Program() { return program_; }

protected:
    bool Apply(const std::vector<std::string>& words) override;
    void Break(const std::string& part) override;
    bool HasNewPicture() override;
    std::vector<bool> Picture() override { return paper_.Paper(); }
    bool IsLit() override { return true; }

private:
    class Cell : public team_tracker::Battery {
    public:
        bool ReadMillivolts(std::uint16_t& millivolts) override {
            millivolts = now;
            return now != 0;
        }
        std::uint16_t now = 0;
    };

    SimulatedSsd1681 paper_;
    Pin button_;
    Cell battery_;
    int shown_ = 0;
    EchoLite program_;
};
