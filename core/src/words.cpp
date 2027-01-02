#include "team_tracker/words.hpp"

#include <algorithm>
#include <cmath>

namespace team_tracker {

Words& Words::Add(char letter) {
    if (length_ < kMost) {
        letters_[length_] = letter;
        ++length_;
    }
    return *this;
}

Words& Words::Add(const char* text) {
    for (; *text != '\0'; ++text) {
        Add(*text);
    }
    return *this;
}

Words& Words::Number(std::uint32_t number) {
    std::array<char, 10> digits{};
    std::size_t count = 0;
    do {
        digits[count] = static_cast<char>('0' + number % 10);
        number /= 10;
        ++count;
    } while (number > 0);
    while (count > 0) {
        --count;
        Add(digits[count]);
    }
    return *this;
}

Words& Words::Metres(float metres) {
    const auto whole = static_cast<std::uint32_t>(std::lround(std::clamp(metres, 0.0F, 9e8F)));
    if (whole < 1000) {
        return Number(whole).Add('m');
    }
    const std::uint32_t tenths = (whole + 50) / 100;
    if (tenths >= 100) {
        return Number((whole + 500) / 1000).Add("km");
    }
    return Number(tenths / 10).Add('.').Number(tenths % 10).Add("km");
}

Words& Words::Age(std::uint32_t seconds) {
    constexpr std::uint32_t kMinute = 60;
    constexpr std::uint32_t kHour = 3600;
    constexpr std::uint32_t kDay = 86400;
    if (seconds < 100) {
        return Number(seconds).Add('s');
    }
    if (seconds < 100 * kMinute) {
        return Number(seconds / kMinute).Add('m');
    }
    return seconds < 100 * kHour ? Number(seconds / kHour).Add('h') : Number(seconds / kDay).Add('d');
}

Words& Words::Direction(float degrees) {
    constexpr std::array<const char*, 8> kNames{"N", "NE", "E", "SE", "S", "SW", "W", "NW"};
    const auto part = static_cast<std::size_t>(std::lround(std::fmod(degrees, 360.0F) / 45.0F + 8.0F));
    return Add(kNames[part % 8]);
}

Words& Words::To(std::size_t length) {
    length = std::min(length, kMost);
    while (length_ < length) {
        Add(' ');
    }
    length_ = length;
    letters_[length_] = '\0';
    return *this;
}

Words& Words::EndAt(std::size_t from, std::size_t length) {
    length = std::min(length, kMost);
    if (from > length_ || length_ >= length) {
        return *this;
    }
    const std::size_t spaces = length - length_;
    std::copy_backward(letters_.begin() + static_cast<std::ptrdiff_t>(from),
                       letters_.begin() + static_cast<std::ptrdiff_t>(length_),
                       letters_.begin() + static_cast<std::ptrdiff_t>(length));
    std::fill_n(letters_.begin() + static_cast<std::ptrdiff_t>(from), spaces, ' ');
    length_ = length;
    letters_[length_] = '\0';
    return *this;
}

const char* NameOf(Turn turn) {
    switch (turn) {
        case Turn::kStart:
            return "start";
        case Turn::kStraight:
            return "straight on";
        case Turn::kSlightRight:
            return "half right";
        case Turn::kRight:
            return "right";
        case Turn::kSharpRight:
            return "sharp right";
        case Turn::kAround:
            return "turn around";
        case Turn::kSharpLeft:
            return "sharp left";
        case Turn::kLeft:
            return "left";
        case Turn::kSlightLeft:
            return "half left";
        case Turn::kFinish:
            return "finish";
    }
    return "";
}

Words Plain(const char* utf8) {
    // For U+00C0 to U+00FF, where almost all accents of western Europe are.
    constexpr char kBase[] =
        "AAAAAAACEEEEIIIIDNOOOOOxOUUUUYTsaaaaaaaceeeeiiiidnooooo/ouuuuyty";
    Words out;
    for (const char* at = utf8; *at != '\0'; ++at) {
        const auto byte = static_cast<std::uint8_t>(*at);
        if (byte < 0x80) {
            out.Add(byte < 0x20 || byte == 0x7F ? '?' : *at);
        } else if (byte == 0xC3 && (static_cast<std::uint8_t>(at[1]) & 0xC0U) == 0x80U) {
            ++at;
            out.Add(kBase[static_cast<std::uint8_t>(*at) & 0x3FU]);
        } else if (byte >= 0xC0) {
            out.Add('?');  // once for the whole letter
        }
    }
    return out;
}

}  // namespace team_tracker
