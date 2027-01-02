#pragma once

// Simulated chips at the other end of the wires, for the tests of the drivers and for the program in
// the emulator. They know what the datasheets and the makers' own libraries say about the registers
// that the drivers use, and throw std::logic_error when a driver does something that a real chip
// would not understand.

#include <array>
#include <cstdint>
#include <deque>
#include <functional>
#include <map>
#include <string>
#include <vector>

#include "device_kit/radio.hpp"
#include "team_tracker/drivers/bus.hpp"

// Time in the tests. Waiting makes it pass.
class SimulatedTime : public device_kit::Clock, public team_tracker::Delay {
public:
    std::uint64_t NowMicros() override { return now; }
    void WaitMs(std::uint32_t milliseconds) override { now += std::uint64_t{milliseconds} * 1000; }
    std::uint64_t now = 0;
};

class SimulatedI2cChip {
public:
    virtual ~SimulatedI2cChip() = default;
    virtual void Write(const std::uint8_t* data, std::size_t size) = 0;
    virtual void Read(std::uint8_t from, std::uint8_t* data, std::size_t size) = 0;
    // A chip without power does not answer.
    std::function<bool()> has_power = [] { return true; };
};

class SimulatedI2cBus : public team_tracker::I2cBus {
public:
    bool Write(std::uint8_t address, const std::uint8_t* data, std::size_t size) override;
    bool Read(std::uint8_t address, std::uint8_t from, std::uint8_t* data,
              std::size_t size) override;
    std::map<std::uint8_t, SimulatedI2cChip*> chips;

private:
    SimulatedI2cChip* At(std::uint8_t address);
};

class SimulatedAxp2101 : public SimulatedI2cChip {
public:
    SimulatedAxp2101();
    void Write(const std::uint8_t* data, std::size_t size) override;
    void Read(std::uint8_t from, std::uint8_t* data, std::size_t size) override;

    // Whether this regulator (from 0) is on, with 3.3 V.
    bool Gives(unsigned rail) const;
    void Press(bool down);
    void SetBattery(std::uint16_t millivolts, bool is_there = true);
    std::uint8_t Register(std::uint8_t number) const { return registers_.at(number); }
    int restarts = 0;  // times that a regulator was turned off

private:
    std::array<std::uint8_t, 256> registers_{};
};

// Serves as either version. `field` gives what it measures, in hundredths of a microtesla.
class SimulatedQmc63xx : public SimulatedI2cChip {
public:
    SimulatedQmc63xx(bool is_6309, device_kit::Clock& clock);
    void Write(const std::uint8_t* data, std::size_t size) override;
    void Read(std::uint8_t from, std::uint8_t* data, std::size_t size) override;
    std::function<team_tracker::Magnetic()> field = [] { return team_tracker::Magnetic{}; };
    bool is_too_strong = false;

private:
    bool IsMeasuring() const { return (registers_[0x0A] & 3U) != 0; }
    double StepsPerGauss() const;

    bool is_6309_;
    device_kit::Clock& clock_;
    std::array<std::uint8_t, 64> registers_{};
    std::uint64_t read_at_ = 0;
};

class SimulatedSh1106 : public SimulatedI2cChip {
public:
    SimulatedSh1106();
    void Write(const std::uint8_t* data, std::size_t size) override;
    void Read(std::uint8_t, std::uint8_t* data, std::size_t size) override;

    bool IsOn() const { return is_on_; }
    // The 128 by 64 dots behind the glass, row by row.
    std::vector<bool> Dots() const;
    std::size_t bytes_received = 0;

private:
    void Command(std::uint8_t command);

    std::array<std::array<std::uint8_t, 132>, 8> memory_{};
    std::size_t page_ = 0;
    std::size_t column_ = 0;
    int skip_ = 0;  // values that belong to the last command
    bool is_on_ = false;
};

class SimulatedQmi8658 : public team_tracker::SpiChip {
public:
    bool Exchange(const std::uint8_t* out, std::uint8_t* in, std::size_t size) override;

    // One of 50 samples a second. Between two of them the movement is taken as straight.
    void Move(const team_tracker::Acceleration& sample);
    // One of 125 a second, as the chip measures itself.
    void Measure(double x, double y, double z);

    bool is_there = true;
    bool is_slow = false;  // needs a few looks before a command is done

private:
    std::uint8_t ReadByte(std::uint8_t from);
    void WriteByte(std::uint8_t to, std::uint8_t value);

    std::array<std::uint8_t, 128> registers_{};
    std::deque<std::uint8_t> fifo_;
    bool is_reading_ = false;
    bool has_overflowed_ = false;
    int looks_ = 0;
    bool has_last_ = false;
    team_tracker::Acceleration last_{};
    int phase_ = 0;
};

class SimulatedSsd1681 : public team_tracker::SpiChip {
public:
    explicit SimulatedSsd1681(device_kit::Clock& clock);
    bool Exchange(const std::uint8_t* out, std::uint8_t* in, std::size_t size) override;

    team_tracker::OutputPin& DataPin() { return data_; }
    team_tracker::OutputPin& ResetPin() { return reset_; }
    team_tracker::InputPin& BusyPin() { return busy_; }
    // The 176 by 192 dots on the paper.
    const std::vector<bool>& Paper() const { return paper_; }
    int pictures = 0;
    bool is_there = true;
    bool is_stuck = false;  // busy for ever

    static constexpr int kWidth = 176;
    static constexpr int kHeight = 192;

private:
    class Out : public team_tracker::OutputPin {
    public:
        void Set(bool high) override {
            if (on_change && high != is_high) {
                on_change(high);
            }
            is_high = high;
        }
        bool is_high = true;
        std::function<void(bool)> on_change;
    };
    class Busy : public team_tracker::InputPin {
    public:
        explicit Busy(SimulatedSsd1681& chip) : chip_(chip) {}
        bool IsHigh() override {
            return chip_.is_there && (chip_.is_stuck || chip_.clock_.NowMicros() < chip_.busy_until_);
        }

    private:
        SimulatedSsd1681& chip_;
    };
    void Obey(std::uint8_t command, const std::vector<std::uint8_t>& data);
    void Finish();

    device_kit::Clock& clock_;
    Out data_;
    Out reset_;
    Busy busy_{*this};
    bool is_asleep_ = false;
    std::uint64_t busy_until_ = 0;
    std::uint8_t command_ = 0;
    std::vector<std::uint8_t> values_;
    int last_row_ = 0;
    std::array<int, 2> columns_{};
    std::array<int, 2> rows_{};
    int column_ = 0;
    int row_ = 0;
    std::uint8_t how_ = 0;
    std::array<std::uint8_t, kWidth * kHeight / 8> memory_{};
    std::vector<bool> paper_ = std::vector<bool>(static_cast<std::size_t>(kWidth * kHeight));
};

// A GPS receiver that writes its sentences as the L76K does.
class SimulatedL76k : public team_tracker::SerialPort {
public:
    std::size_t Read(std::uint8_t* data, std::size_t max) override;
    void Write(const std::uint8_t* data, std::size_t size) override;

    // What it sends about one second. Null without a position, and 0 when it has no time either.
    void Report(std::uint32_t unix_seconds, const team_tracker::Fix* fix);
    void Send(const std::string& text) { waiting_ += text; }
    static std::string Sentence(const std::string& body);  // with its $, checksum and line end

    std::function<bool()> has_power = [] { return true; };
    bool is_there = true;
    std::vector<std::string> heard;  // without line end

private:
    bool only_used_ = false;  // it was asked to leave the other sentences out
    std::string waiting_;
    std::string command_;
};
