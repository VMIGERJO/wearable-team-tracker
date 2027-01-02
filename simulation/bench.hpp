#pragma once

#include <condition_variable>
#include <functional>
#include <memory>
#include <mutex>
#include <set>
#include <string>
#include <thread>
#include <vector>

#include "simulated_screen.hpp"
#include "simulated_team.hpp"
#include "simulated_walk.hpp"
#include "usb_cable.hpp"

// A processor that runs the program for a board, and the line to it. See bench_board.hpp for what
// goes over that line.
class Processor {
public:
    Processor() = default;
    virtual ~Processor() = default;
    Processor(const Processor&) = delete;
    Processor& operator=(const Processor&) = delete;

    virtual void PowerOn() = 0;
    // At once, wherever the program is.
    virtual void CutPower() = 0;
    virtual std::string Receive() = 0;
    virtual void Send(const std::string& line) = 0;
};

// The processor of this laptop: the program runs in a thread, with a clock that only goes on when it
// waits.
class LaptopProcessor : public Processor {
public:
    using Ask = std::function<std::string(const std::string&)>;
    // `program` runs until `ask` throws.
    explicit LaptopProcessor(std::function<void(const Ask&)> program)
        : program_(std::move(program)) {}
    ~LaptopProcessor() override { Stop(); }

    void PowerOn() override;
    void CutPower() override { Stop(); }
    std::string Receive() override;
    void Send(const std::string& line) override;

private:
    struct PowerCut {};
    std::string Exchange(const std::string& question);
    void Stop();

    std::function<void(const Ask&)> program_;
    std::thread thread_;
    std::mutex mutex_;
    std::condition_variable changed_;
    bool has_power_ = false;
    std::string error_;
    std::string question_;
    std::string answer_;
    bool has_question_ = false;
    bool has_answer_ = false;
};

// Everything around a board: its wearer, the teammates, GPS, the cable and the buttons. The program
// on the board goes first, and the world follows its clock.
class Bench {
public:
    Bench(Processor& processor, SimulatedTeam& team, int width, int height, std::uint32_t seed = 1);

    void PowerOn();
    void CutPower();
    void Advance(double seconds);
    // Returns the seconds until it is so, or more than `most`.
    double Until(const std::function<bool()>& is_so, double most);
    void Press(double seconds);  // the select button
    void Next() { Press(0.2); }
    void Hold() { Press(1); }

    SimulatedWalk walk;
    SimulatedMagnetic magnetic{walk};
    NetRadio radio;
    SimulatedScreen screen;
    SimulatedCable cable;
    std::set<std::string> broken;  // from the next start on
    bool select_down = false;
    bool sos_down = false;
    bool hangs = false;  // one time
    std::uint16_t millivolts = 3912;

    std::vector<int> starts;  // the reason of each
    std::vector<std::string> notes;
    std::size_t sent = 0;

private:
    void Second();
    std::string Answer(const std::string& question);
    std::string Moment(std::uint64_t micros);

    Processor& processor_;
    SimulatedTeam& team_;
    std::uint64_t power_on_ = 0;  // on the clock of the net
    std::vector<std::uint64_t> seconds_;
    double samples_due_ = 0;
};
