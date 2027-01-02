#include "bench_board.hpp"

#include <algorithm>
#include <cstdlib>
#include <stdexcept>

using namespace team_tracker;

namespace {

std::string Hex(const std::uint8_t* data, std::size_t size) {
    constexpr char kDigits[] = "0123456789abcdef";
    std::string text;
    text.reserve(2 * size);
    for (std::size_t i = 0; i < size; ++i) {
        text += kDigits[data[i] >> 4U];
        text += kDigits[data[i] & 0x0FU];
    }
    return text;
}

std::string FromHex(const std::string& text) {
    std::string bytes;
    const auto value = [](char digit) { return digit <= '9' ? digit - '0' : digit - 'a' + 10; };
    for (std::size_t i = 0; i + 1 < text.size(); i += 2) {
        bytes += static_cast<char>(value(text[i]) << 4 | value(text[i + 1]));
    }
    return bytes;
}

std::vector<std::string> Split(const std::string& text, char between) {
    std::vector<std::string> parts;
    for (std::size_t at = 0; at < text.size();) {
        const std::size_t end = std::min(text.find(between, at), text.size());
        if (end > at) {
            parts.push_back(text.substr(at, end - at));
        }
        at = end + 1;
    }
    return parts;
}

long Number(const std::string& text) { return std::strtol(text.c_str(), nullptr, 10); }

}  // namespace

BenchBoard::BenchBoard(Ask ask, device_kit::Clock& clock, Delay& delay, const RadioWiring& wiring)
    : clock_(clock), plain_delay_(delay), radio_(*this, wiring), ask_(std::move(ask)) {}

void BenchBoard::Boot(int reason) {
    const std::uint64_t now = clock_.NowMicros();
    next_ = now / kTick * kTick + kTick;
    for (const std::string& part :
         Split(ask_("boot " + std::to_string(reason) + " " + std::to_string(now)), ' ')) {
        Break(part);
    }
}

void BenchBoard::Break(const std::string& part) {
    if (part == "gps") {
        gps_.is_there = false;
    } else if (part == "radio") {
        radio_.SetConnected(false);
    } else {
        throw std::logic_error("no part is called " + part);
    }
}

void BenchBoard::TellRadio() {
    const std::string now = "tune " + std::to_string(radio_.FrequencyHz()) + " " +
                            std::to_string(radio_.Settings().spreading_factor) + " " +
                            std::to_string(radio_.PowerSetting());
    if (now != tuned_) {
        ask_(now);
        tuned_ = now;
    }
}

void BenchBoard::Tick() {
    if (radio_.IsListening()) {
        TellRadio();
    }
    if (HasNewPicture()) {
        const std::vector<bool> dots = Picture();
        std::vector<std::uint8_t> bytes(dots.size() / 8);
        for (std::size_t i = 0; i < dots.size(); ++i) {
            bytes[i / 8] = static_cast<std::uint8_t>(bytes[i / 8] | (dots[i] ? 1U << i % 8 : 0U));
        }
        ask_(std::string("screen ") + (IsLit() ? "1 " : "0 ") + Hex(bytes.data(), bytes.size()));
    }
    const std::uint64_t now = clock_.NowMicros();
    if (now < next_) {
        plain_delay_.WaitMs(static_cast<std::uint32_t>((next_ - now + 999) / 1000));
    }
    next_ = std::max(next_ + kTick, clock_.NowMicros() / kTick * kTick);
    for (const std::string& event : Split(ask_("tick " + std::to_string(clock_.NowMicros())), ';')) {
        if (!Apply(Split(event, ' '))) {
            throw std::logic_error("the bench says " + event);
        }
    }
}

// gps <micros> <unix seconds, or 0> [<latitude> <longitude> <satellites>]   a second began
// hear <dBm> <quarters of a dB> <bytes>                                     a radio message
// press <select> <sos>                                                      1 is down
// type <bytes>                                                              from the computer
// hang                                                                      the program is stuck
bool BenchBoard::Apply(const std::vector<std::string>& words) {
    const std::string& what = words.at(0);
    if (what == "gps") {
        const bool has_fix = words.size() == 6;
        Fix fix;
        if (has_fix) {
            fix.position.latitude = static_cast<std::int32_t>(Number(words[3]));
            fix.position.longitude = static_cast<std::int32_t>(Number(words[4]));
            fix.satellites = static_cast<std::uint8_t>(Number(words[5]));
        }
        // The receiver knows when a second begins as long as it has a position.
        if (has_fix && on_pulse && gps_.is_there && gps_.has_power()) {
            on_pulse(std::strtoull(words[1].c_str(), nullptr, 10));
        }
        gps_.Report(static_cast<std::uint32_t>(std::strtoul(words[2].c_str(), nullptr, 10)),
                    has_fix ? &fix : nullptr);
    } else if (what == "hear") {
        const std::string bytes = FromHex(words.at(3));
        device_kit::Message message;
        message.size = std::min(bytes.size(), message.bytes.size());
        std::copy_n(bytes.begin(), message.size, message.bytes.begin());
        radio_.Hear(message, {static_cast<std::int16_t>(Number(words[1])),
                              static_cast<std::int8_t>(Number(words[2]))});
    } else if (what == "press") {
        select_is_down_ = words.at(1) == "1";
        sos_is_down_ = words.at(2) == "1";
    } else if (what == "type") {
        cable_.waiting += FromHex(words.at(1));
    } else if (what == "hang") {
        const volatile bool is_stuck = true;
        while (is_stuck) {
        }
    } else {
        return false;
    }
    return true;
}

void BenchBoard::BenchDelay::WaitMs(std::uint32_t milliseconds) {
    for (; milliseconds >= kTick / 1000; milliseconds -= static_cast<std::uint32_t>(kTick / 1000)) {
        board_.Tick();
    }
    if (milliseconds > 0) {
        board_.plain_delay_.WaitMs(milliseconds);
    }
}

BenchBoard::RadioChip::RadioChip(BenchBoard& board, const RadioWiring& wiring)
    : SimulatedSx1262(wiring), board_(board) {
    on_send = [this](const device_kit::Message& message, std::uint32_t) {
        board_.TellRadio();
        board_.ask_("send " + Hex(message.bytes.data(), message.size));
    };
}

std::size_t BenchBoard::Cable::Read(std::uint8_t* data, std::size_t max) {
    const std::size_t count = std::min(max, waiting.size());
    std::copy_n(waiting.begin(), count, data);
    waiting.erase(0, count);
    return count;
}

bool BenchBoard::Cable::Write(const std::uint8_t* data, std::size_t size) {
    board_.ask_("usb " + Hex(data, size));
    return true;
}
