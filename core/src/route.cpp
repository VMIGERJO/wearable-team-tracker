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

// The name of a field. `size` counts everything, also what did not fit in `text`.
struct Key {
    std::array<char, 8> text{};
    std::size_t size = 0;
};

// Takes JSON apart, one piece at a time. After the first mistake nothing matches any more. Keeps only
// a small part of the text in memory, because a long route takes more than some chips can spare.
class Json {
public:
    explicit Json(TextSource& source) : source_(source) {}

    bool Take(char wanted) {
        SkipSpace();
        if (AtLast() || Next() != wanted) {
            return false;
        }
        ++at_;
        return true;
    }

    bool AtEnd() {
        SkipSpace();
        return AtLast();
    }

    // A whole number. Others don't occur in the parts that are used.
    bool Number(std::int32_t& value) {
        SkipSpace();
        const bool negative = !AtLast() && Next() == '-';
        if (negative) {
            ++at_;
        }
        if (AtLast() || !IsDigit(Next())) {
            return false;
        }
        value = 0;
        for (; !AtLast() && IsDigit(Next()); ++at_) {
            value = value * 10 + (Next() - '0');
            if (value > kMostNumber) {
                return false;
            }
        }
        if (negative) {
            value = -value;
        }
        return AtLast() || (Next() != '.' && Next() != 'e' && Next() != 'E');
    }

    // The text between the quotes, as it is written. What does not fit in `key` is dropped, because
    // the names that matter are short.
    bool Text(Key& key) {
        key = {};
        if (!Take('"')) {
            return false;
        }
        for (; !AtLast(); ++at_) {
            if (Next() == '"') {
                ++at_;
                return true;
            }
            if (key.size < key.text.size()) {
                key.text[key.size] = Next();
            }
            ++key.size;
            if (Next() == '\\') {
                ++at_;
                if (AtLast()) {
                    return false;
                }
            }
        }
        return false;
    }

    // Any value, also a list or object with others in it.
    bool Skip() {
        std::size_t depth = 0;
        do {
            SkipSpace();
            if (AtLast()) {
                return false;
            }
            const char next = Next();
            if (next == '"') {
                Key ignored;
                if (!Text(ignored)) {
                    return false;
                }
            } else if (next == '[' || next == '{') {
                ++depth;
                ++at_;
            } else if (depth > 0 && (next == ']' || next == '}')) {
                --depth;
                ++at_;
            } else if (depth > 0 && (next == ',' || next == ':')) {
                ++at_;
            } else if (!Word()) {
                return false;
            }
        } while (depth > 0);
        return true;
    }

private:
    static bool IsDigit(char c) { return c >= '0' && c <= '9'; }

    bool AtLast() {
        if (at_ == size_) {
            offset_ += size_;
            size_ = source_.Read(offset_, part_.data(), part_.size());
            at_ = 0;
        }
        return size_ == 0;
    }
    char Next() const { return part_[at_]; }

    void SkipSpace() {
        while (!AtLast() && (Next() == ' ' || Next() == '\n' || Next() == '\r' || Next() == '\t')) {
            ++at_;
        }
    }

    // A number, true, false or null.
    bool Word() {
        bool any = false;
        while (!AtLast() && (IsDigit(Next()) || (Next() >= 'a' && Next() <= 'z') || Next() == '-' ||
                             Next() == '+' || Next() == '.' || Next() == 'E')) {
            ++at_;
            any = true;
        }
        return any;
    }

    TextSource& source_;
    std::array<char, 64> part_{};
    std::size_t offset_ = 0;  // of this part in the text
    std::size_t size_ = 0;
    std::size_t at_ = 0;
};

bool IsKey(const Key& key, const char* name) {
    std::size_t i = 0;
    while (i < key.size && i < key.text.size() && name[i] != '\0' && key.text[i] == name[i]) {
        ++i;
    }
    return i == key.size && name[i] == '\0';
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

RouteStatus ReadValue(Json& json, const Key& key, Route& route, std::int32_t& version) {
    if (IsKey(key, "v")) {
        if (!json.Number(version)) {
            return RouteStatus::kNotReadable;
        }
        return version == kVersion ? RouteStatus::kOk : RouteStatus::kOtherVersion;
    }
    if (IsKey(key, "pts")) {
        return ReadPoints(json, route.line);
    }
    if (IsKey(key, "cues")) {
        return ReadCues(json, route);
    }
    if (IsKey(key, "err")) {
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

std::size_t TextInMemory::Read(std::size_t offset, char* text, std::size_t most) {
    const std::size_t count = offset < size_ ? std::min(most, size_ - offset) : 0;
    std::copy_n(text_ + (count > 0 ? offset : 0), count, text);
    return count;
}

RouteStatus ReadRoute(const char* text, std::size_t size, Route& route) {
    TextInMemory source(text, size);
    return ReadRoute(source, route);
}

RouteStatus ReadRoute(TextSource& text, Route& route) {
    route.line.Start({});
    route.cue_count = 0;
    route.margin = 0.0F;
    std::int32_t version = 0;
    Json json(text);
    if (!json.Take('{')) {
        return RouteStatus::kNotReadable;
    }
    do {
        Key key;
        if (!json.Text(key) || !json.Take(':')) {
            return RouteStatus::kNotReadable;
        }
        const RouteStatus status = ReadValue(json, key, route, version);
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
