#include "team_tracker/route.hpp"

#include <algorithm>

namespace team_tracker {
namespace {

constexpr std::int32_t kVersion = 1;
// The format counts in 1e-5 of a degree, a Position in 1e-7.
constexpr std::int32_t kStep = 100;
constexpr std::int32_t kMostLatitude = 90 * 100000;
constexpr std::int32_t kMostLongitude = 180 * 100000;
constexpr std::int32_t kMostNumber = 2 * kMostLongitude;
// With more, the warning would come far too late.
constexpr std::int32_t kMostMargin = 100;

// Takes JSON apart, one piece at a time. After the first mistake nothing matches any more.
class Json {
public:
    Json(const char* text, std::size_t size) : next_(text), end_(text + size) {}

    bool Take(char wanted) {
        SkipSpace();
        if (next_ == end_ || *next_ != wanted) {
            return false;
        }
        ++next_;
        return true;
    }

    bool AtEnd() {
        SkipSpace();
        return next_ == end_;
    }

    // A whole number. Others don't occur in the parts that are used.
    bool Number(std::int32_t& value) {
        SkipSpace();
        const bool negative = next_ != end_ && *next_ == '-';
        if (negative) {
            ++next_;
        }
        if (next_ == end_ || !IsDigit(*next_)) {
            return false;
        }
        value = 0;
        for (; next_ != end_ && IsDigit(*next_); ++next_) {
            value = value * 10 + (*next_ - '0');
            if (value > kMostNumber) {
                return false;
            }
        }
        if (negative) {
            value = -value;
        }
        return next_ == end_ || (*next_ != '.' && *next_ != 'e' && *next_ != 'E');
    }

    // The text between the quotes, as it is written.
    bool Text(const char*& begin, std::size_t& size) {
        if (!Take('"')) {
            return false;
        }
        begin = next_;
        for (; next_ != end_; ++next_) {
            if (*next_ == '"') {
                size = static_cast<std::size_t>(next_ - begin);
                ++next_;
                return true;
            }
            if (*next_ == '\\' && ++next_ == end_) {
                return false;
            }
        }
        return false;
    }

    // Any value, also a list or object with others in it.
    bool Skip() {
        std::size_t depth = 0;
        do {
            SkipSpace();
            if (next_ == end_) {
                return false;
            }
            const char* text = nullptr;
            std::size_t size = 0;
            if (*next_ == '"') {
                if (!Text(text, size)) {
                    return false;
                }
            } else if (*next_ == '[' || *next_ == '{') {
                ++depth;
                ++next_;
            } else if (depth > 0 && (*next_ == ']' || *next_ == '}')) {
                --depth;
                ++next_;
            } else if (depth > 0 && (*next_ == ',' || *next_ == ':')) {
                ++next_;
            } else if (!Word()) {
                return false;
            }
        } while (depth > 0);
        return true;
    }

private:
    static bool IsDigit(char c) { return c >= '0' && c <= '9'; }

    void SkipSpace() {
        while (next_ != end_ && (*next_ == ' ' || *next_ == '\n' || *next_ == '\r' || *next_ == '\t')) {
            ++next_;
        }
    }

    // A number, true, false or null.
    bool Word() {
        const char* const begin = next_;
        while (next_ != end_ && (IsDigit(*next_) || (*next_ >= 'a' && *next_ <= 'z') ||
                                 *next_ == '-' || *next_ == '+' || *next_ == '.' || *next_ == 'E')) {
            ++next_;
        }
        return next_ != begin;
    }

    const char* next_;
    const char* end_;
};

bool IsKey(const char* text, std::size_t size, const char* key) {
    std::size_t i = 0;
    while (i < size && key[i] != '\0' && text[i] == key[i]) {
        ++i;
    }
    return i == size && key[i] == '\0';
}

// Where the wearer has nothing to do. A code from a newer version of the app counts as such too.
bool IsNoTurn(std::int32_t code) {
    return code <= static_cast<std::int32_t>(Turn::kStraight) || code == 9 ||
           code > static_cast<std::int32_t>(Turn::kFinish);
}

// Latitude and longitude after each other. The first pair is a position, and each next one the
// difference with the pair before.
RouteStatus ReadPoints(Json& json, Line& line) {
    if (!json.Take('[')) {
        return RouteStatus::kNotReadable;
    }
    line.Start({});
    std::int32_t latitude = 0;
    std::int32_t longitude = 0;
    do {
        std::int32_t north = 0;
        std::int32_t east = 0;
        if (!json.Number(north) || !json.Take(',') || !json.Number(east)) {
            return RouteStatus::kNotReadable;
        }
        latitude += north;
        longitude += east;
        if (latitude < -kMostLatitude || latitude > kMostLatitude || longitude < -kMostLongitude ||
            longitude > kMostLongitude) {
            return RouteStatus::kWrong;
        }
        const Position position{latitude * kStep, longitude * kStep};
        if (line.Count() == 0) {
            line.Start(position);
        }
        if (!line.Add(line.ToSpot(position))) {
            return RouteStatus::kTooLong;
        }
    } while (json.Take(','));
    return json.Take(']') ? RouteStatus::kOk : RouteStatus::kNotReadable;
}

// Each turn is a list with the number of its point, its code and a text.
RouteStatus ReadCues(Json& json, Route& route) {
    if (!json.Take('[')) {
        return RouteStatus::kNotReadable;
    }
    route.cue_count = 0;
    if (json.Take(']')) {
        return RouteStatus::kOk;
    }
    std::int32_t before = 0;
    do {
        std::int32_t point = 0;
        std::int32_t code = 0;
        if (!json.Take('[') || !json.Number(point) || !json.Take(',') || !json.Number(code)) {
            return RouteStatus::kNotReadable;
        }
        while (json.Take(',')) {
            if (!json.Skip()) {
                return RouteStatus::kNotReadable;
            }
        }
        if (!json.Take(']')) {
            return RouteStatus::kNotReadable;
        }
        if (point < before || point >= static_cast<std::int32_t>(Line::kMostPoints)) {
            return RouteStatus::kWrong;
        }
        before = point;
        if (IsNoTurn(code)) {
            continue;
        }
        if (route.cue_count == Route::kMostCues) {
            return RouteStatus::kTooLong;
        }
        route.cues[route.cue_count++] = {static_cast<std::uint16_t>(point), static_cast<Turn>(code)};
    } while (json.Take(','));
    return json.Take(']') ? RouteStatus::kOk : RouteStatus::kNotReadable;
}

RouteStatus ReadMargin(Json& json, float& margin) {
    std::int32_t metres = 0;
    if (!json.Number(metres)) {
        return RouteStatus::kNotReadable;
    }
    margin = static_cast<float>(metres);
    return metres >= 0 && metres <= kMostMargin ? RouteStatus::kOk : RouteStatus::kWrong;
}

RouteStatus ReadValue(Json& json, const char* key, std::size_t size, Route& route,
                      std::int32_t& version) {
    if (IsKey(key, size, "v")) {
        if (!json.Number(version)) {
            return RouteStatus::kNotReadable;
        }
        return version == kVersion ? RouteStatus::kOk : RouteStatus::kOtherVersion;
    }
    if (IsKey(key, size, "pts")) {
        return ReadPoints(json, route.line);
    }
    if (IsKey(key, size, "cues")) {
        return ReadCues(json, route);
    }
    if (IsKey(key, size, "err")) {
        return ReadMargin(json, route.margin);
    }
    return json.Skip() ? RouteStatus::kOk : RouteStatus::kNotReadable;
}

// The parts can come in any order, so only now the turns can be compared with the points.
RouteStatus Complete(Route& route) {
    const std::size_t points = route.line.Count();
    if (points < 2) {
        return RouteStatus::kWrong;
    }
    if (route.cue_count > 0 && route.cues[route.cue_count - 1].point >= points) {
        return RouteStatus::kWrong;
    }
    if (route.cue_count == 0 || route.cues[route.cue_count - 1].turn != Turn::kFinish) {
        if (route.cue_count == Route::kMostCues) {
            return RouteStatus::kTooLong;
        }
        route.cues[route.cue_count++] = {static_cast<std::uint16_t>(points - 1), Turn::kFinish};
    }
    return RouteStatus::kOk;
}

}  // namespace

RouteStatus ReadRoute(const char* text, std::size_t size, Route& route) {
    route.line.Start({});
    route.cue_count = 0;
    route.margin = 0.0F;
    std::int32_t version = 0;
    Json json(text, size);
    if (!json.Take('{')) {
        return RouteStatus::kNotReadable;
    }
    do {
        const char* key = nullptr;
        std::size_t key_size = 0;
        if (!json.Text(key, key_size) || !json.Take(':')) {
            return RouteStatus::kNotReadable;
        }
        const RouteStatus status = ReadValue(json, key, key_size, route, version);
        if (status != RouteStatus::kOk) {
            return status;
        }
    } while (json.Take(','));
    if (!json.Take('}') || !json.AtEnd()) {
        return RouteStatus::kNotReadable;
    }
    return version == kVersion ? Complete(route) : RouteStatus::kOtherVersion;
}

}  // namespace team_tracker
