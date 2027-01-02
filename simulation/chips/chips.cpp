#include "chips.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <ctime>
#include <stdexcept>

using namespace team_tracker;

// --- I2C ---

SimulatedI2cChip* SimulatedI2cBus::At(std::uint8_t address) {
    const auto found = chips.find(address);
    return found != chips.end() && found->second->has_power() ? found->second : nullptr;
}

bool SimulatedI2cBus::Write(std::uint8_t address, const std::uint8_t* data, std::size_t size) {
    SimulatedI2cChip* const chip = At(address);
    if (chip != nullptr) {
        chip->Write(data, size);
    }
    return chip != nullptr;
}

bool SimulatedI2cBus::Read(std::uint8_t address, std::uint8_t from, std::uint8_t* data,
                           std::size_t size) {
    SimulatedI2cChip* const chip = At(address);
    if (chip != nullptr) {
        chip->Read(from, data, size);
    }
    return chip != nullptr;
}

// --- AXP2101 ---

SimulatedAxp2101::SimulatedAxp2101() {
    registers_[0x03] = 0x4A;
    SetBattery(3900);
}

void SimulatedAxp2101::Write(const std::uint8_t* data, std::size_t size) {
    for (std::size_t i = 1; i < size; ++i) {
        const auto to = static_cast<std::uint8_t>(data[0] + i - 1);
        if (to >= 0x48 && to <= 0x4A) {
            registers_[to] = static_cast<std::uint8_t>(registers_[to] & ~data[i]);
            continue;
        }
        if (to == 0x90) {
            restarts += (registers_[to] & ~data[i]) != 0 ? 1 : 0;
        }
        registers_[to] = data[i];
    }
}

void SimulatedAxp2101::Read(std::uint8_t from, std::uint8_t* data, std::size_t size) {
    for (std::size_t i = 0; i < size; ++i) {
        data[i] = registers_.at(from + i);
    }
}

bool SimulatedAxp2101::Gives(unsigned rail) const {
    return (registers_[0x90] & 1U << rail) != 0 && registers_[0x92 + rail] == 28;
}

void SimulatedAxp2101::Press(bool down) {
    const unsigned note = down ? 2U : 1U;
    registers_[0x49] = static_cast<std::uint8_t>(registers_[0x49] | (registers_[0x41] & note));
}

void SimulatedAxp2101::SetBattery(std::uint16_t millivolts, bool is_there) {
    registers_[0x00] = is_there ? 0x08 : 0x00;
    registers_[0x34] = static_cast<std::uint8_t>(millivolts >> 8U);
    registers_[0x35] = static_cast<std::uint8_t>(millivolts);
}

// --- QMC6310 and QMC6309 ---

SimulatedQmc63xx::SimulatedQmc63xx(bool is_6309, device_kit::Clock& clock)
    : is_6309_(is_6309), clock_(clock) {
    registers_[0] = is_6309 ? 0x90 : 0x80;
}

double SimulatedQmc63xx::StepsPerGauss() const {
    const unsigned range = registers_[0x0B] >> 2U & 3U;
    constexpr std::array<double, 4> k6310{1000, 2500, 3750, 15000};
    constexpr std::array<double, 4> k6309{1000, 2000, 4000, 0};
    return is_6309_ ? k6309[range] : k6310[range];
}

void SimulatedQmc63xx::Write(const std::uint8_t* data, std::size_t size) {
    if (size != 2 || data[0] < 0x0A || data[0] > 0x29) {
        throw std::logic_error("the magnetic sensor does not know this");
    }
    registers_[data[0]] = data[1];
    if (data[0] == 0x0B && (data[1] & 0x80U) != 0) {
        registers_[0x0A] = 0;
    }
}

void SimulatedQmc63xx::Read(std::uint8_t from, std::uint8_t* data, std::size_t size) {
    const std::uint64_t now = clock_.NowMicros();
    const bool is_resetting = (registers_[0x0B] & 0x80U) != 0;
    const bool is_ready = IsMeasuring() && !is_resetting && now - read_at_ >= 100'000;
    registers_[0x09] = static_cast<std::uint8_t>((is_ready ? 1U : 0U) | (is_too_strong ? 2U : 0U));
    if (from == 1) {
        const Magnetic now_field = field();
        const std::array<std::int16_t, 3> values{now_field.x, now_field.y, now_field.z};
        for (std::size_t i = 0; i < 3; ++i) {
            const auto raw = static_cast<std::int16_t>(
                std::lround(std::clamp(values[i] / 1e4 * StepsPerGauss(), -32768.0, 32767.0)));
            registers_[1 + 2 * i] = static_cast<std::uint8_t>(raw);
            registers_[2 + 2 * i] = static_cast<std::uint8_t>(raw >> 8);
        }
        read_at_ = now;
    }
    for (std::size_t i = 0; i < size; ++i) {
        data[i] = registers_.at(from + i);
    }
}

// --- SH1106 ---

// Noise, as after power-on.
SimulatedSh1106::SimulatedSh1106() {
    unsigned noise = 1;
    for (auto& page : memory_) {
        for (std::uint8_t& eight : page) {
            noise = noise * 1103515245U + 12345U;
            eight = static_cast<std::uint8_t>(noise >> 16U);
        }
    }
}

void SimulatedSh1106::Write(const std::uint8_t* data, std::size_t size) {
    bytes_received += size;
    if (size < 2 || (data[0] != 0x00 && data[0] != 0x40)) {
        throw std::logic_error("the screen does not know what these bytes are");
    }
    for (std::size_t i = 1; i < size; ++i) {
        if (data[0] == 0x00) {
            Command(data[i]);
        } else if (column_ < 132) {
            memory_[page_][column_] = data[i];
            ++column_;
        }
    }
}

// The status byte.
void SimulatedSh1106::Read(std::uint8_t, std::uint8_t* data, std::size_t size) {
    std::fill_n(data, size, static_cast<std::uint8_t>(is_on_ ? 0x08 : 0x48));
}

void SimulatedSh1106::Command(std::uint8_t command) {
    if (skip_ > 0) {
        --skip_;
        return;
    }
    if (command < 0x10) {
        column_ = (column_ & 0xF0U) | command;
    } else if (command < 0x20) {
        column_ = (column_ & 0x0FU) | (command & 0x0FU) << 4U;
    } else if (command >= 0xB0 && command <= 0xB7) {
        page_ = command - 0xB0U;
    } else if (command == 0xAE || command == 0xAF) {
        is_on_ = command == 0xAF;
    } else if (command == 0xD5 || command == 0xA8 || command == 0xD3 || command == 0xAD ||
               command == 0xDA || command == 0x81 || command == 0xD9 || command == 0xDB) {
        skip_ = 1;
    } else if (command < 0x30 || (command > 0x33 && command < 0x40) ||
               (command > 0x7F && command != 0xA0 && command != 0xA1 && command != 0xA4 &&
                command != 0xA6 && command != 0xC0 && command != 0xC8)) {
        throw std::logic_error("unknown screen command " + std::to_string(command));
    }
}

std::vector<bool> SimulatedSh1106::Dots() const {
    std::vector<bool> dots;
    for (std::size_t y = 0; y < 64; ++y) {
        for (std::size_t x = 0; x < 128; ++x) {
            dots.push_back((memory_[y / 8][x + 2] & 1U << (y % 8)) != 0);
        }
    }
    return dots;
}

// --- QMI8658 ---

bool SimulatedQmi8658::Exchange(const std::uint8_t* out, std::uint8_t* in, std::size_t size) {
    if (!is_there) {
        if (in != nullptr) {
            std::fill_n(in, size, std::uint8_t{0xFF});
        }
        return true;
    }
    const bool is_read = (out[0] & 0x80U) != 0;
    auto at = static_cast<std::uint8_t>(out[0] & 0x7FU);
    for (std::size_t i = 1; i < size; ++i) {
        if (is_read && in != nullptr) {
            in[i] = ReadByte(at);
        } else if (!is_read) {
            WriteByte(at, out[i]);
        }
        // The bytes of the FIFO all come from one place.
        if (at != 0x17 && (registers_[0x02] & 0x40U) != 0) {
            ++at;
        }
    }
    return true;
}

std::uint8_t SimulatedQmi8658::ReadByte(std::uint8_t from) {
    const std::size_t pairs = fifo_.size() / 2;
    switch (from) {
        case 0x00:
            return 0x05;
        case 0x15:
            return static_cast<std::uint8_t>(pairs);
        case 0x16: {
            const unsigned status = (pairs >> 8U & 3U) | (fifo_.empty() ? 0U : 0x10U) |
                                    (has_overflowed_ ? 0x20U : 0U);
            has_overflowed_ = false;
            return static_cast<std::uint8_t>(status);
        }
        case 0x17: {
            if (!is_reading_) {
                throw std::logic_error("the motion sensor was not asked for its samples");
            }
            if (fifo_.empty()) {
                return 0;
            }
            const std::uint8_t byte = fifo_.front();
            fifo_.pop_front();
            return byte;
        }
        case 0x2D:
            if (looks_ > 0) {
                --looks_;
                return 0;
            }
            return registers_[0x0A] != 0 ? 0x80 : 0x00;
        default:
            return registers_.at(from);
    }
}

void SimulatedQmi8658::WriteByte(std::uint8_t to, std::uint8_t value) {
    if (to == 0x60) {
        registers_.fill(0);
        registers_[0x4D] = value == 0xB0 ? 0x80 : 0x00;
        fifo_.clear();
        is_reading_ = false;
        return;
    }
    registers_.at(to) = value;
    if (to == 0x0A) {
        looks_ = is_slow ? 3 : 0;
        if (value == 0x04) {
            fifo_.clear();
        } else if (value == 0x05) {
            is_reading_ = true;
        } else if (value != 0) {
            throw std::logic_error("unknown command for the motion sensor");
        }
    } else if (to == 0x14) {
        is_reading_ = (value & 0x80U) != 0;
    }
}

void SimulatedQmi8658::Measure(double x, double y, double z) {
    const bool is_on = (registers_[0x08] & 1U) != 0 && (registers_[0x14] & 3U) == 2;
    if (!is_on || is_reading_) {
        return;
    }
    if ((registers_[0x03] & 0x0FU) != 6) {
        throw std::logic_error("the motion sensor runs at another speed");
    }
    const double range = 2.0 * (1U << (registers_[0x03] >> 4U & 7U));
    for (const double value : {x, y, z}) {
        const auto raw = static_cast<std::int16_t>(
            std::lround(std::clamp(value / 1000 / range * 32768, -32768.0, 32767.0)));
        fifo_.push_back(static_cast<std::uint8_t>(raw));
        fifo_.push_back(static_cast<std::uint8_t>(raw >> 8));
    }
    while (fifo_.size() > 128 * 6) {
        fifo_.erase(fifo_.begin(), fifo_.begin() + 6);
        has_overflowed_ = true;
    }
}

void SimulatedQmi8658::Move(const Acceleration& sample) {
    if (!has_last_) {
        last_ = sample;
        has_last_ = true;
    }
    // In tenths of the time between two samples of 50 a second. Those of 125 are 4 tenths apart.
    for (; phase_ < 10; phase_ += 4) {
        const double part = phase_ / 10.0;
        const auto between = [part](int from, int to) { return from + part * (to - from); };
        Measure(between(last_.x, sample.x), between(last_.y, sample.y), between(last_.z, sample.z));
    }
    phase_ -= 10;
    last_ = sample;
}

// --- SSD1681 ---

SimulatedSsd1681::SimulatedSsd1681(device_kit::Clock& clock) : clock_(clock) {
    reset_.on_change = [this](bool high) {
        if (high) {
            is_asleep_ = false;
            busy_until_ = 0;
        }
    };
}

bool SimulatedSsd1681::Exchange(const std::uint8_t* out, std::uint8_t*, std::size_t size) {
    if (!is_there) {
        return true;
    }
    if (is_asleep_) {
        throw std::logic_error("the e-paper chip is asleep");
    }
    if (busy_.IsHigh()) {
        throw std::logic_error("the e-paper chip is busy");
    }
    if (!data_.is_high) {
        if (size != 1) {
            throw std::logic_error("a command is one byte");
        }
        command_ = out[0];
        values_.clear();
        if (command_ == 0x12) {
            busy_until_ = clock_.NowMicros() + 8'000;
        } else if (command_ == 0x20) {
            Finish();
        }
        return true;
    }
    if (command_ == 0x24) {
        for (std::size_t i = 0; i < size; ++i) {
            if (row_ < 0 || row_ >= kHeight || column_ >= kWidth / 8) {
                throw std::logic_error("dots next to the paper");
            }
            memory_[static_cast<std::size_t>(row_ * kWidth / 8 + column_)] = out[i];
            if (++column_ > columns_[1]) {
                column_ = columns_[0];
                row_ += rows_[1] < rows_[0] ? -1 : 1;
            }
        }
        return true;
    }
    values_.insert(values_.end(), out, out + size);
    Obey(command_, values_);
    return true;
}

void SimulatedSsd1681::Obey(std::uint8_t command, const std::vector<std::uint8_t>& data) {
    const auto word = [&data](std::size_t at) { return data[at] | data[at + 1] << 8; };
    switch (command) {
        case 0x01:
            last_row_ = data.size() >= 2 ? word(0) : 0;
            break;
        case 0x44:
            columns_ = {data[0], data.size() > 1 ? data[1] : 0};
            break;
        case 0x45:
            if (data.size() == 4) {
                rows_ = {word(0), word(2)};
            }
            break;
        case 0x4E:
            column_ = data[0];
            break;
        case 0x4F:
            if (data.size() == 2) {
                row_ = word(0);
            }
            break;
        case 0x22:
            how_ = data[0];
            break;
        case 0x10:
            is_asleep_ = true;
            break;
        case 0x11:
        case 0x18:
        case 0x3C:
            break;
        default:
            throw std::logic_error("unknown e-paper command " + std::to_string(command));
    }
}

void SimulatedSsd1681::Finish() {
    if (how_ != 0xF7 || last_row_ != kHeight - 1) {
        throw std::logic_error("the e-paper chip would draw something else");
    }
    // The first line in its memory is at the bottom of the glass, because the rows count up from
    // there. The driver begins with the highest row.
    for (int y = 0; y < kHeight; ++y) {
        for (int x = 0; x < kWidth; ++x) {
            const std::uint8_t eight = memory_[static_cast<std::size_t>((kHeight - 1 - y) * kWidth / 8 + x / 8)];
            paper_[static_cast<std::size_t>(y * kWidth + x)] = (eight >> (7 - x % 8) & 1) == 0;
        }
    }
    ++pictures;
    busy_until_ = clock_.NowMicros() + 2'000'000;
}

// --- L76K ---

std::string SimulatedL76k::Sentence(const std::string& body) {
    unsigned sum = 0;
    for (const char letter : body) {
        sum ^= static_cast<unsigned char>(letter);
    }
    std::array<char, 8> end{};
    std::snprintf(end.data(), end.size(), "*%02X\r\n", sum);
    return "$" + body + end.data();
}

std::size_t SimulatedL76k::Read(std::uint8_t* data, std::size_t max) {
    const std::size_t count = std::min(max, waiting_.size());
    std::copy_n(waiting_.begin(), count, data);
    waiting_.erase(0, count);
    return count;
}

void SimulatedL76k::Write(const std::uint8_t* data, std::size_t size) {
    for (std::size_t i = 0; i < size && is_there && has_power(); ++i) {
        const char letter = static_cast<char>(data[i]);
        if (letter == '\n') {
            const std::size_t star = command_.find('*');
            if (star == std::string::npos || Sentence(command_.substr(1, star - 1)) != command_ + "\n") {
                throw std::logic_error("damaged GPS command " + command_);
            }
            only_used_ = only_used_ || command_.rfind("$PCAS03,1,0,0,0,1,0,0,0,", 0) == 0;
            heard.push_back(command_.substr(0, star));
            command_.clear();
        } else {
            command_ += letter;
        }
    }
}

void SimulatedL76k::Report(std::uint32_t unix_seconds, const Fix* fix) {
    if (!is_there || !has_power()) {
        return;
    }
    std::string time;
    std::string date;
    if (unix_seconds != 0) {
        const std::time_t moment = unix_seconds;
        std::tm parts{};
        gmtime_r(&moment, &parts);
        std::array<char, 16> text{};
        std::strftime(text.data(), text.size(), "%H%M%S.000", &parts);
        time = text.data();
        std::strftime(text.data(), text.size(), "%d%m%y", &parts);
        date = text.data();
    }
    std::string place = ",,,";
    if (fix != nullptr) {
        const auto angle = [](std::int32_t value, int digits, char above, char below) {
            const std::int64_t size = std::abs(std::int64_t{value});
            const auto degrees = static_cast<int>(size / 10'000'000);
            const double minutes = static_cast<double>(size % 10'000'000) * 60 / 1e7;
            std::array<char, 32> text{};
            std::snprintf(text.data(), text.size(), "%0*d%08.5f,%c", digits, degrees, minutes,
                          value < 0 ? below : above);
            return std::string(text.data());
        };
        place = angle(fix->position.latitude, 2, 'N', 'S') + "," +
                angle(fix->position.longitude, 3, 'E', 'W');
    }
    const std::string satellites = fix != nullptr ? std::to_string(fix->satellites) : "00";
    Send(Sentence("GNGGA," + time + "," + place + "," + (fix != nullptr ? "1," : "0,") + satellites +
                  ",1.0," + (fix != nullptr ? "12.0,M,45.0,M" : ",,,") + ",,"));
    if (!only_used_) {
        Send(Sentence("GNGSA,A,3,03,14,17,19,22,,,,,,,,1.8,1.0,1.5,1"));
        Send(Sentence("GPTXT,01,01,01,ANTENNA OK"));
    }
    Send(Sentence("GNRMC," + time + "," + (fix != nullptr ? "A," : "V,") + place + "," +
                  (fix != nullptr ? "1.30,84.40," : ",,") + date + ",,," +
                  (fix != nullptr ? "A" : "N") + ",V"));
}
