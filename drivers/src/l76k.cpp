#include "team_tracker/drivers/l76k.hpp"

#include <algorithm>

namespace team_tracker {
namespace {

constexpr std::uint64_t kSecond = 1'000'000;
// Older than this is no position of this moment. One lost sentence is no reason to give up yet.
constexpr std::uint64_t kFresh = 2'500'000;
constexpr std::uint64_t kSetWithin = 950'000;  // after the pulse

bool IsDigit(char letter) { return letter >= '0' && letter <= '9'; }

int HexOf(char letter) {
    return IsDigit(letter)                    ? letter - '0'
           : letter >= 'A' && letter <= 'F' ? letter - 'A' + 10
                                            : -1;
}

// From the first digits of a text. Returns false when one of them is no digit.
bool Digits(const char* text, int count, std::uint32_t& out) {
    out = 0;
    for (int i = 0; i < count; ++i) {
        if (!IsDigit(text[i])) {
            return false;
        }
        out = 10 * out + static_cast<std::uint32_t>(text[i] - '0');
    }
    return true;
}

// Degrees and minutes, such as 5130.12345 for 51 degrees and 30.12345 minutes, in 1e-7 of a degree.
bool ReadAngle(const char* text, int degree_digits, char side, std::int32_t& angle) {
    std::uint32_t degrees = 0;
    std::uint32_t minutes = 0;
    if (!Digits(text, degree_digits, degrees) || !Digits(text + degree_digits, 2, minutes) ||
        minutes >= 60 || degrees > 180) {
        return false;
    }
    const char* at = text + degree_digits + 2;
    std::uint64_t parts = minutes;  // in 1e-7 of a minute
    int left = 7;
    if (*at == '.') {
        ++at;
        for (; IsDigit(*at) && left > 0; ++at, --left) {
            parts = 10 * parts + static_cast<std::uint64_t>(*at - '0');
        }
    }
    for (; left > 0; --left) {
        parts *= 10;
    }
    const auto value =
        static_cast<std::int32_t>(std::uint64_t{degrees} * 10'000'000U + (parts + 30) / 60);
    if (side != 'N' && side != 'S' && side != 'E' && side != 'W') {
        return false;
    }
    angle = side == 'S' || side == 'W' ? -value : value;
    return true;
}

// Seconds since 1970. Counts the years from March, so that the leap day is the last one.
std::uint32_t UnixSeconds(std::uint32_t year, std::uint32_t month, std::uint32_t day,
                          std::uint32_t second_of_day) {
    const std::uint32_t y = month > 2 ? year : year - 1;
    const std::uint32_t m = month > 2 ? month - 3 : month + 9;
    const std::uint32_t days = 365 * y + y / 4 - y / 100 + y / 400 + (153 * m + 2) / 5 + day - 1;
    return (days - 719'468U) * 86'400U + second_of_day;
}

}  // namespace

struct L76k::Fields {
    std::array<const char*, kMostFields> text{};
    std::size_t count = 0;
};

void L76k::Begin() {
    // GGA and RMC in every second, and nothing else. At 9,600 baud these two take 0.15 seconds.
    constexpr char kSentences[] = "$PCAS03,1,0,0,0,1,0,0,0,0,0,,,0,0*02\r\n";
    constexpr char kSatellites[] = "$PCAS04,5*1C\r\n";
    const auto send = [this](const char* text, std::size_t size) {
        std::array<std::uint8_t, 48> bytes{};
        std::copy_n(text, size, bytes.begin());
        port_.Write(bytes.data(), size);
    };
    send(kSentences, sizeof kSentences - 1);
    send(kSatellites, sizeof kSatellites - 1);
}

void L76k::OnPulse(std::uint64_t at) {
    pulse_high_ = static_cast<std::uint32_t>(at >> 32U);
    pulse_low_ = static_cast<std::uint32_t>(at);
    pulses_ = pulses_ + 1;
}

void L76k::Poll() {
    std::array<std::uint8_t, 64> bytes{};
    std::size_t count = 0;
    while ((count = port_.Read(bytes.data(), bytes.size())) > 0) {
        for (std::size_t i = 0; i < count; ++i) {
            Add(static_cast<char>(bytes[i]));
        }
    }
}

void L76k::Add(char letter) {
    if (letter == '$') {
        length_ = 0;
    }
    if (letter == '\r' || letter == '\n') {
        if (length_ > 0) {
            Take();
        }
        length_ = 0;
    } else if (length_ < kMostLetters - 1) {
        line_[length_] = letter;
        ++length_;
    } else {
        length_ = 0;  // no sentence is this long
    }
}

// Such as $GNRMC,...*5A, where the last two are the other letters combined with "exclusive or".
void L76k::Take() {
    std::uint8_t sum = 0;
    std::size_t star = 1;
    for (; star < length_ && line_[star] != '*'; ++star) {
        sum = static_cast<std::uint8_t>(sum ^ static_cast<std::uint8_t>(line_[star]));
    }
    if (line_[0] != '$' || star + 3 != length_ ||
        HexOf(line_[star + 1]) * 16 + HexOf(line_[star + 2]) != sum) {
        ++damaged_;
        return;
    }
    ++sentences_;
    line_[star] = '\0';
    Fields fields;
    fields.text[0] = line_.data() + 1;
    fields.count = 1;
    for (std::size_t i = 1; i < star; ++i) {
        if (line_[i] == ',') {
            line_[i] = '\0';
            if (fields.count == kMostFields) {
                break;
            }
            fields.text[fields.count] = line_.data() + i + 1;
            ++fields.count;
        }
    }
    // GP, GL or GN stands in front, for the satellites that were used.
    const char* name = fields.text[0];
    const auto is = [name](char a, char b, char c) {
        return name[0] == 'G' && name[1] != '\0' && name[2] == a && name[3] == b && name[4] == c;
    };
    if (is('R', 'M', 'C') && fields.count > 9) {
        TakeRmc(fields);
    } else if (is('G', 'G', 'A') && fields.count > 7) {
        TakeGga(fields);
    }
}

void L76k::TakeGga(const Fields& fields) {
    std::uint32_t satellites = 0;
    for (const char* at = fields.text[7]; IsDigit(*at); ++at) {
        satellites = std::min<std::uint32_t>(10 * satellites + static_cast<std::uint32_t>(*at - '0'), 99);
    }
    fix_.satellites = static_cast<std::uint8_t>(satellites);
}

// Time, state, latitude, N or S, longitude, E or W, speed, direction, date.
void L76k::TakeRmc(const Fields& fields) {
    Position position;
    if (fields.text[2][0] != 'A' ||
        !ReadAngle(fields.text[3], 2, fields.text[4][0], position.latitude) ||
        !ReadAngle(fields.text[5], 3, fields.text[6][0], position.longitude)) {
        has_fix_ = false;
        return;
    }
    const std::uint64_t now = clock_.NowMicros();
    has_fix_ = true;
    fix_at_ = now;
    fix_.position = position;

    const char* time = fields.text[1];
    const char* date = fields.text[9];
    std::uint32_t hour = 0;
    std::uint32_t minute = 0;
    std::uint32_t second = 0;
    std::uint32_t day = 0;
    std::uint32_t month = 0;
    std::uint32_t year = 0;
    if (!Digits(time, 2, hour) || !Digits(time + 2, 2, minute) || !Digits(time + 4, 2, second) ||
        !Digits(date, 2, day) || !Digits(date + 2, 2, month) || !Digits(date + 4, 2, year) ||
        month < 1 || month > 12 || day < 1) {
        return;
    }
    const std::uint32_t unix_seconds =
        UnixSeconds(2000 + year, month, day, hour * 3600 + minute * 60 + second);
    std::uint32_t number = 0;
    std::uint64_t at = 0;
    do {
        number = pulses_;
        at = std::uint64_t{pulse_high_} << 32U | pulse_low_;
    } while (number != pulses_);
    if (number != pulse_number_ && now >= at && now - at < kSetWithin) {
        pulse_number_ = number;
        pulse_ = {at, unix_seconds};
    }
}

bool L76k::Read(Fix& fix) {
    if (!has_fix_ || clock_.NowMicros() - fix_at_ > kFresh) {
        return false;
    }
    fix = fix_;
    return true;
}

bool L76k::Read(Pulse& pulse) {
    if (pulse_number_ == 0 || clock_.NowMicros() - pulse_.at > kFresh) {
        return false;
    }
    pulse = pulse_;
    return true;
}

std::uint32_t L76k::Uptime() { return static_cast<std::uint32_t>(clock_.NowMicros() / kSecond); }

bool L76k::Now(std::uint32_t& seconds) {
    if (pulse_number_ == 0) {
        return false;
    }
    seconds = pulse_.unix_seconds +
              static_cast<std::uint32_t>((clock_.NowMicros() - pulse_.at) / kSecond);
    return true;
}

}  // namespace team_tracker
