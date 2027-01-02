#include "team_tracker/track.hpp"

#include <algorithm>
#include <cmath>

#include "device_kit/byte_order.hpp"

namespace team_tracker {
namespace {

using device_kit::GetNumber;
using device_kit::PutNumber;
using device_kit::SlotBytes;

constexpr std::uint8_t kMarker = 0x7A;
constexpr std::uint8_t kVersion = 1;
enum Kind : std::uint8_t { kStart = 1, kEnd = 2, kPoints = 3, kSavedPoint = 4, kEstimates = 5, kMessages = 6 };

constexpr std::uint8_t kClockWasSet = 1U << 5U;  // the bits below it say which points have a position
constexpr std::uint8_t kHasHeading = 1U << 6U;

// Stored positions are in 1e-6 of a degree, about 11 cm. Then the difference with the first one
// fits in 12 bits up to 227 metres.
constexpr std::int32_t kStep = 10;
constexpr std::int32_t kMost = 2047;
constexpr std::uint32_t kSignBit = 0x800;
constexpr std::int32_t kTwelveBits = 0x1000;
constexpr float kRadiusStep = 5.0F;  // metres

constexpr std::size_t kLatitude = 8;
constexpr std::size_t kLongitude = 12;
constexpr std::size_t kDifferences = 16;
constexpr std::size_t kSteps = 28;
constexpr std::size_t kHeading = 29;
constexpr std::size_t kRadius = 29;  // of estimates, which are stored without a heading
constexpr std::size_t kWalk = 30;

// Heard messages take 11 bytes each.
constexpr std::size_t kMessageSize = 11;
constexpr std::uint8_t kCountBits = 0x1F;
constexpr std::uint8_t kSenderBits = 0xF;
constexpr std::uint8_t kSettingBits = 0x3;
constexpr std::uint8_t kEstimated = 1U << 6U;
constexpr std::uint8_t kHasPosition = 1U << 7U;
constexpr std::uint8_t kHasSignal = 1U << 7U;  // in the byte with the number of missed ones
// A position in 1e-5 of a degree, about a metre: 25 bits for the latitude from the south pole, and
// 26 for the longitude.
constexpr std::int32_t kMetre = 100;
constexpr std::int64_t kPole = 900'000'000;
constexpr std::int64_t kHalfWorld = 1'800'000'000;
constexpr unsigned kLatitudeBits = 25;
constexpr unsigned kLongitudeBits = 26;
constexpr unsigned kPowerBits = 5;  // up to 31 dBm, and the European limit is 27

std::int32_t Rounded(std::int32_t value) {
    return (value >= 0 ? value + kStep / 2 : value - kStep / 2) / kStep;
}

SlotBytes Begin(Kind kind, std::uint32_t time, std::uint16_t walk) {
    SlotBytes slot{};
    slot[0] = kMarker;
    slot[1] = static_cast<std::uint8_t>(kVersion << 4U | kind);
    PutNumber(slot, 4, time);
    PutNumber(slot, kWalk, walk);
    return slot;
}

bool Fits(std::int32_t difference) { return difference >= -kMost && difference <= kMost; }

// Two numbers of 12 bits in three bytes.
void PutPair(SlotBytes& slot, std::size_t offset, std::int32_t first, std::int32_t second) {
    const std::uint32_t both = (static_cast<std::uint32_t>(first) & 0xFFFU) |
                               (static_cast<std::uint32_t>(second) & 0xFFFU) << 12U;
    for (std::size_t i = 0; i < 3; ++i) {
        slot[offset + i] = static_cast<std::uint8_t>(both >> (8U * i));
    }
}

std::int32_t Signed(std::uint32_t twelve_bits) {
    const auto value = static_cast<std::int32_t>(twelve_bits);
    return (twelve_bits & kSignBit) != 0 ? value - kTwelveBits : value;
}

void PutMessage(SlotBytes& slot, std::size_t at, const HeardMessage& message) {
    slot[at] = static_cast<std::uint8_t>((message.sender & kSenderBits) |
                                         (message.setting & kSettingBits) << 4U |
                                         (message.is_estimated ? kEstimated : 0U) |
                                         (message.has_position ? kHasPosition : 0U));
    slot[at + 1] = static_cast<std::uint8_t>(
        std::clamp<std::int32_t>(-message.signal.strength_dbm, 0, 255));
    slot[at + 2] = static_cast<std::uint8_t>(message.signal.to_noise);
    slot[at + 3] = static_cast<std::uint8_t>(message.missed | (message.has_signal ? kHasSignal : 0U));
    std::uint64_t bits = message.power_dbm;
    if (message.has_position) {
        const auto latitude = static_cast<std::uint64_t>(
            (message.position.latitude + kPole + kMetre / 2) / kMetre);
        const auto longitude = static_cast<std::uint64_t>(
            (message.position.longitude + kHalfWorld + kMetre / 2) / kMetre);
        bits |= latitude << kPowerBits | longitude << (kPowerBits + kLatitudeBits);
    }
    for (std::size_t i = 0; i < 7; ++i) {
        slot[at + 4 + i] = static_cast<std::uint8_t>(bits >> (8U * i));
    }
}

HeardMessage GetMessage(const SlotBytes& slot, std::size_t at) {
    const auto field = [](std::uint64_t bits, unsigned from, unsigned count) {
        return static_cast<std::int64_t>(bits >> from & ((std::uint64_t{1} << count) - 1U));
    };
    HeardMessage message;
    message.sender = slot[at] & kSenderBits;
    message.setting = slot[at] >> 4U & kSettingBits;
    message.is_estimated = (slot[at] & kEstimated) != 0;
    message.has_position = (slot[at] & kHasPosition) != 0;
    message.signal.strength_dbm = static_cast<std::int16_t>(-slot[at + 1]);
    message.signal.to_noise = static_cast<std::int8_t>(slot[at + 2]);
    message.has_signal = (slot[at + 3] & kHasSignal) != 0;
    message.missed = slot[at + 3] & 0x7FU;
    std::uint64_t bits = 0;
    for (std::size_t i = 0; i < 7; ++i) {
        bits |= std::uint64_t{slot[at + 4 + i]} << (8U * i);
    }
    message.power_dbm = static_cast<std::uint8_t>(field(bits, 0, kPowerBits));
    if (message.has_position) {
        message.position = {
            static_cast<std::int32_t>(field(bits, kPowerBits, kLatitudeBits) * kMetre - kPole),
            static_cast<std::int32_t>(
                field(bits, kPowerBits + kLatitudeBits, kLongitudeBits) * kMetre - kHalfWorld)};
    }
    return message;
}

}  // namespace

SlotBytes Encode(const HeardPair& pair) {
    SlotBytes slot = Begin(kMessages, pair.time, pair.walk);
    slot[2] = static_cast<std::uint8_t>(pair.count | (pair.clock_was_set ? kClockWasSet : 0U));
    slot[3] = static_cast<std::uint8_t>(pair.between);
    for (std::size_t i = 0; i < pair.count; ++i) {
        PutMessage(slot, 8 + kMessageSize * i, pair.messages[i]);
    }
    return slot;
}

SlotBytes Encode(const WalkMark& mark) {
    SlotBytes slot = Begin(mark.is_start ? kStart : kEnd, mark.time, mark.walk);
    slot[2] = mark.clock_was_set ? kClockWasSet : 0;
    PutNumber(slot, 8, mark.device_id);
    return slot;
}

SlotBytes Encode(const SavedPoint& saved) {
    SlotBytes slot = Begin(kSavedPoint, saved.time, saved.walk);
    slot[2] = saved.clock_was_set ? kClockWasSet : 0;
    slot[3] = saved.number;
    PutNumber(slot, kLatitude, static_cast<std::uint32_t>(Rounded(saved.position.latitude)));
    PutNumber(slot, kLongitude, static_cast<std::uint32_t>(Rounded(saved.position.longitude)));
    return slot;
}

bool Encode(const TrackPart& part, SlotBytes& slot) {
    slot = Begin(part.is_estimated ? kEstimates : kPoints, part.time, part.walk);
    std::uint8_t flags = 0;
    Position first;
    for (std::size_t i = 0; i < part.count; ++i) {
        if (!part.points[i].has_position) {
            continue;
        }
        const Position here{Rounded(part.points[i].position.latitude),
                            Rounded(part.points[i].position.longitude)};
        if (flags == 0) {
            first = here;
        }
        flags = static_cast<std::uint8_t>(flags | 1U << i);
        const std::int32_t north = here.latitude - first.latitude;
        const std::int32_t east = here.longitude - first.longitude;
        if (!Fits(north) || !Fits(east)) {
            return false;
        }
        // The first point of a slot has no room for a difference. If it has no position, the base
        // is that of a later point, which then has a difference of 0.
        if (i > 0) {
            PutPair(slot, kDifferences + 3 * (i - 1), north, east);
        }
    }
    PutNumber(slot, kLatitude, static_cast<std::uint32_t>(first.latitude));
    PutNumber(slot, kLongitude, static_cast<std::uint32_t>(first.longitude));
    if (part.clock_was_set) {
        flags |= kClockWasSet;
    }
    if (part.is_estimated) {
        // Rounded up, because too small a circle would promise too much.
        slot[kRadius] = static_cast<std::uint8_t>(
            std::min(std::ceil(part.radius / kRadiusStep), 255.0F));
    } else if (part.has_heading) {
        flags |= kHasHeading;
        // 256 steps for a full circle.
        slot[kHeading] = static_cast<std::uint8_t>((part.heading * 256U + 18000U) / 36000U);
    }
    slot[2] = flags;
    slot[3] = static_cast<std::uint8_t>(part.count);
    slot[kSteps] = part.steps;
    return true;
}

SlotKind KindOf(const SlotBytes& slot) {
    if (slot[0] != kMarker || slot[1] >> 4U != kVersion) {
        return SlotKind::kUnknown;
    }
    switch (slot[1] & 0xFU) {
        case kStart:
        case kEnd:
            return SlotKind::kMark;
        case kPoints:
        case kEstimates:
            return slot[3] >= 1 && slot[3] <= kPointsPerSlot ? SlotKind::kPart : SlotKind::kUnknown;
        case kSavedPoint:
            return slot[3] >= 1 ? SlotKind::kSaved : SlotKind::kUnknown;
        case kMessages: {
            const std::size_t count = slot[2] & kCountBits;
            return count >= 1 && count <= HeardPair::kMost ? SlotKind::kHeard : SlotKind::kUnknown;
        }
        default:
            return SlotKind::kUnknown;
    }
}

bool IsKnownSlot(const SlotBytes& slot) { return KindOf(slot) != SlotKind::kUnknown; }

WalkMark DecodeMark(const SlotBytes& slot) {
    WalkMark mark;
    mark.is_start = (slot[1] & 0xFU) == kStart;
    mark.walk = GetNumber<std::uint16_t>(slot, kWalk);
    mark.time = GetNumber<std::uint32_t>(slot, 4);
    mark.clock_was_set = (slot[2] & kClockWasSet) != 0;
    mark.device_id = GetNumber<std::uint64_t>(slot, 8);
    return mark;
}

SavedPoint DecodeSaved(const SlotBytes& slot) {
    SavedPoint saved;
    saved.walk = GetNumber<std::uint16_t>(slot, kWalk);
    saved.number = slot[3];
    saved.time = GetNumber<std::uint32_t>(slot, 4);
    saved.clock_was_set = (slot[2] & kClockWasSet) != 0;
    saved.position = {
        static_cast<std::int32_t>(GetNumber<std::uint32_t>(slot, kLatitude)) * kStep,
        static_cast<std::int32_t>(GetNumber<std::uint32_t>(slot, kLongitude)) * kStep};
    return saved;
}

HeardPair DecodeHeard(const SlotBytes& slot) {
    HeardPair pair;
    pair.walk = GetNumber<std::uint16_t>(slot, kWalk);
    pair.time = GetNumber<std::uint32_t>(slot, 4);
    pair.clock_was_set = (slot[2] & kClockWasSet) != 0;
    pair.count = slot[2] & kCountBits;
    pair.between = slot[3];
    for (std::size_t i = 0; i < pair.count; ++i) {
        pair.messages[i] = GetMessage(slot, 8 + kMessageSize * i);
    }
    return pair;
}

TrackPart DecodePart(const SlotBytes& slot) {
    TrackPart part;
    part.walk = GetNumber<std::uint16_t>(slot, kWalk);
    part.time = GetNumber<std::uint32_t>(slot, 4);
    part.clock_was_set = (slot[2] & kClockWasSet) != 0;
    part.count = slot[3];
    part.is_estimated = (slot[1] & 0xFU) == kEstimates;
    part.radius = part.is_estimated ? static_cast<float>(slot[kRadius]) * kRadiusStep : 0.0F;
    const auto latitude = static_cast<std::int32_t>(GetNumber<std::uint32_t>(slot, kLatitude));
    const auto longitude = static_cast<std::int32_t>(GetNumber<std::uint32_t>(slot, kLongitude));
    for (std::size_t i = 0; i < part.count; ++i) {
        if ((std::uint32_t{slot[2]} >> i & 1U) == 0) {
            continue;
        }
        std::uint32_t both = 0;
        if (i > 0) {
            for (std::size_t byte = 0; byte < 3; ++byte) {
                both |= std::uint32_t{slot[kDifferences + 3 * (i - 1) + byte]} << (8U * byte);
            }
        }
        part.points[i].has_position = true;
        part.points[i].is_estimated = part.is_estimated;
        part.points[i].radius = part.radius;
        part.points[i].position = {(latitude + Signed(both & 0xFFFU)) * kStep,
                                   (longitude + Signed(both >> 12U)) * kStep};
    }
    part.steps = slot[kSteps];
    part.has_heading = (slot[2] & kHasHeading) != 0;
    if (part.has_heading) {
        part.heading = static_cast<std::uint16_t>(slot[kHeading] * 36000U / 256U);
    }
    return part;
}

}  // namespace team_tracker
