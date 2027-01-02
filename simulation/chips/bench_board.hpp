#pragma once

#include <functional>
#include <string>

#include "chips.hpp"
#include "simulated_sx1262.hpp"

// The simulated chips of a board, and the line to the bench that plays the rest of the world: see
// bench.hpp. It runs on a laptop, and inside the emulator around the program for the board.
//
// The board asks, and the bench answers one line to each:
//
//   boot <reset reason> <micros>   which parts are broken: any of gps motion magnet screen radio
//   tick <micros>                  what happens now, separated by semicolons. See Apply
//   tune <hertz> <factor> <power>  ok      from now on the radio listens and sends like this
//   send <bytes>                   ok      a radio message leaves
//   usb <bytes>                    ok      to the computer
//   screen <on> <dots>             ok      what the screen shows now, and whether it is lit
//   note <text>                    ok      for the report
class BenchBoard {
public:
    using Ask = std::function<std::string(const std::string&)>;
    static constexpr std::uint64_t kTick = 50'000;

    // `clock` and `delay` are those of the processor that this runs on.
    BenchBoard(Ask ask, device_kit::Clock& clock, team_tracker::Delay& delay,
               const team_tracker::RadioWiring& wiring);
    virtual ~BenchBoard() = default;
    BenchBoard(const BenchBoard&) = delete;
    BenchBoard& operator=(const BenchBoard&) = delete;

    // Call this first. `reason` is why the processor started.
    void Boot(int reason);
    // Waits for the next multiple of 50 milliseconds, and lets the world go on until there.
    void Tick();
    void Note(const std::string& text) { ask_("note " + text); }

    // Called with the moment of each pulse of GPS.
    std::function<void(std::uint64_t)> on_pulse;

protected:
    // `words` is one thing that happens, split at its spaces. Returns false when it is unknown.
    virtual bool Apply(const std::vector<std::string>& words);
    virtual void Break(const std::string& part);
    // The dots, when the screen has other ones than at the last call.
    virtual bool HasNewPicture() = 0;
    virtual std::vector<bool> Picture() = 0;
    virtual bool IsLit() = 0;

    // Waits with the world going on.
    class BenchDelay : public team_tracker::Delay {
    public:
        explicit BenchDelay(BenchBoard& board) : board_(board) {}
        void WaitMs(std::uint32_t milliseconds) override;

    private:
        BenchBoard& board_;
    };
    class RadioChip : public SimulatedSx1262 {
    public:
        RadioChip(BenchBoard& board, const team_tracker::RadioWiring& wiring);

    protected:
        std::uint64_t Now() override { return board_.clock_.NowMicros(); }
        void Wait(std::uint64_t micros) override {
            board_.plain_delay_.WaitMs(static_cast<std::uint32_t>((micros + 999) / 1000));
        }

    private:
        BenchBoard& board_;
    };
    class Cable : public team_tracker::UsbLink {
    public:
        explicit Cable(BenchBoard& board) : board_(board) {}
        std::size_t Read(std::uint8_t* data, std::size_t max) override;
        bool Write(const std::uint8_t* data, std::size_t size) override;
        std::string waiting;

    private:
        BenchBoard& board_;
    };
    class Pin : public team_tracker::InputPin {
    public:
        bool IsHigh() override { return is_high; }
        bool is_high = true;
    };

    device_kit::Clock& clock_;
    team_tracker::Delay& plain_delay_;
    BenchDelay delay_{*this};
    SimulatedL76k gps_;
    RadioChip radio_;
    Cable cable_{*this};
    bool sos_is_down_ = false;
    bool select_is_down_ = false;

private:
    void TellRadio();

    Ask ask_;
    std::uint64_t next_ = 0;
    std::string tuned_;
};
