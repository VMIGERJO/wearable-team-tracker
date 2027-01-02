#pragma once

#include <array>

#include "device_kit/radio.hpp"
#include "team_tracker/drivers/bus.hpp"

namespace team_tracker {

// The L76K GPS receiver. Once a second it sends its position as text (NMEA), and it has a wire that
// goes high at the exact start of each second of world time.
//
// The text about a second comes some tenths of a second after that pulse. Putting the two together
// gives the date of the pulse, and from there the clock of the device runs on without GPS.
class L76k : public PositionSource, public SecondPulse, public Clock {
public:
    L76k(SerialPort& port, device_kit::Clock& clock) : port_(port), clock_(clock) {}

    // Asks for the two sentences that are used below, from GPS and GLONASS satellites. Works without
    // an answer: the receiver sends these by itself too, among others.
    void Begin();
    // Reads what came in. Call at least 10 times a second.
    void Poll();
    // The pulse, at this moment of the clock. The board calls it, also from an interrupt.
    void OnPulse(std::uint64_t at);

    // Whether the receiver ever sent a sentence that arrived whole.
    bool Answers() const { return sentences_ > 0; }
    std::uint32_t Damaged() const { return damaged_; }

    bool Read(Fix& fix) override;
    bool Read(Pulse& pulse) override;
    std::uint32_t Uptime() override;
    bool Now(std::uint32_t& seconds) override;

private:
    // NMEA allows 82 characters, and this receiver writes one digit more in each position.
    static constexpr std::size_t kMostLetters = 100;
    static constexpr std::size_t kMostFields = 20;
    struct Fields;

    void Add(char letter);
    void Take();
    void TakeRmc(const Fields& fields);
    void TakeGga(const Fields& fields);

    SerialPort& port_;
    device_kit::Clock& clock_;
    std::array<char, kMostLetters> line_{};
    std::size_t length_ = 0;
    std::uint32_t sentences_ = 0;
    std::uint32_t damaged_ = 0;

    // Written in an interrupt. Two parts of it could be from two pulses when one comes in the middle
    // of reading, so Poll reads it until two readings agree.
    volatile std::uint32_t pulse_high_ = 0;
    volatile std::uint32_t pulse_low_ = 0;
    volatile std::uint32_t pulses_ = 0;

    bool has_fix_ = false;
    std::uint64_t fix_at_ = 0;
    Fix fix_;
    Pulse pulse_;  // the newest one of which the second is known
    std::uint32_t pulse_number_ = 0;
};

}  // namespace team_tracker
