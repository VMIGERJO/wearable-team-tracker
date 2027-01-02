#include "team_tracker/team_message.hpp"

#include <algorithm>

#include "device_kit/byte_order.hpp"

namespace team_tracker {
namespace {

using device_kit::GetNumber;
using device_kit::Message;
using device_kit::MessageNumber;
using device_kit::Nonce;
using device_kit::PutNumber;

// The high half of the first byte is the kind of message. The cold chain has 3 and milestone 4 had
// 4, so none takes the other for its own. The low half is the number of the sender.
constexpr std::uint8_t kPositionKind = 0x50;
constexpr std::uint8_t kPieceKind = 0x60;
constexpr std::size_t kDevice = 1;
constexpr std::size_t kSession = 4;
constexpr std::size_t kCounter = 6;
constexpr std::uint32_t kMostSession = 0xFFFF;
constexpr std::uint32_t kMostCounter = 0xFFFFFF;

constexpr std::size_t kLatitude = 0;
constexpr std::size_t kLongitude = 4;
constexpr std::size_t kAge = 8;
constexpr std::size_t kSos = 10;       // state in 2 bits, time in 2 bits, id in 12 bits
constexpr std::size_t kConfirms = 12;  // teammate in 4 bits, id in 12 bits
constexpr std::size_t kSequence = 14;
constexpr std::size_t kAgreed = 15;
constexpr std::size_t kPlan = 16;      // setting in 2 bits, misses in 1 bit, round in 5 bits
constexpr std::size_t kEarlier = 17;   // north and east in 12 bits each, and the time in 8
constexpr std::size_t kEarlierSize = 4;
constexpr std::uint16_t kNoPosition = 0xFFFF;
constexpr std::uint16_t kEstimated = 0x8000;  // the other bits are then the radius
constexpr std::size_t kPieceHead = kPiecePlainSize - kPieceBytes;
constexpr std::int32_t kMostLatitude = 900'000'000;
constexpr std::int32_t kMostLongitude = 1'800'000'000;

std::uint16_t Packed(unsigned high, unsigned id) {
    return static_cast<std::uint16_t>(high << 12U | (id & kMostSosId));
}

// Steps of 1e-5 of a degree, which is at most 1.1 m, and of four seconds.
constexpr std::int64_t kShortStep = 100;
constexpr std::int64_t kMostShort = 2047;
constexpr std::uint32_t kNotKnown = 0x800;  // north, which is otherwise at least -2047
constexpr std::uint16_t kTimeStep = 4;
constexpr std::uint16_t kMostOlder = 127 * kTimeStep;
constexpr std::uint32_t kEarlierEstimated = 1U << 31U;

std::int64_t ShortOf(std::int32_t from, std::int32_t to) {
    const std::int64_t difference = std::int64_t{to} - from;
    return (difference + (difference < 0 ? -kShortStep / 2 : kShortStep / 2)) / kShortStep;
}

// A position too far away to fit is left out. Nobody walks that far between two messages.
std::uint32_t Packed(const TeamMessage& message, const EarlierPosition& earlier) {
    const std::int64_t north = ShortOf(message.position.latitude, earlier.position.latitude);
    const std::int64_t east = ShortOf(message.position.longitude, earlier.position.longitude);
    const auto fits = [](std::int64_t value) {
        return value >= -kMostShort && value <= kMostShort;
    };
    if (!message.has_position || !earlier.is_known || !fits(north) || !fits(east) ||
        earlier.older > kMostOlder) {
        return kNotKnown;
    }
    return (static_cast<std::uint32_t>(north) & 0xFFFU) |
           (static_cast<std::uint32_t>(east) & 0xFFFU) << 12U |
           static_cast<std::uint32_t>((earlier.older + kTimeStep / 2) / kTimeStep) << 24U |
           (earlier.is_estimated ? kEarlierEstimated : 0U);
}

std::int32_t Signed12(std::uint32_t value) {
    value &= 0xFFFU;
    return static_cast<std::int32_t>(value) - (value >= 0x800U ? 0x1000 : 0);
}

EarlierPosition Unpacked(const Position& position, std::uint32_t packed) {
    EarlierPosition earlier;
    if ((packed & 0xFFFU) != kNotKnown) {
        earlier.is_known = true;
        constexpr auto kStep = static_cast<std::int32_t>(kShortStep);
        earlier.position = {position.latitude + Signed12(packed) * kStep,
                            position.longitude + Signed12(packed >> 12U) * kStep};
        earlier.older = static_cast<std::uint16_t>((packed >> 24U & 0x7FU) * kTimeStep);
        earlier.is_estimated = (packed & kEarlierEstimated) != 0;
    }
    return earlier;
}

// The head of the message, filled up with zeros.
Nonce NonceOf(const Message& message) {
    Nonce nonce{};
    std::copy_n(message.bytes.begin(), kTeamHeadSize, nonce.begin());
    return nonce;
}

}  // namespace

TeamPlain Encode(const TeamMessage& message) {
    TeamPlain bytes{};
    PutNumber(bytes, kAge, kNoPosition);
    if (message.has_position) {
        PutNumber(bytes, kLatitude, static_cast<std::uint32_t>(message.position.latitude));
        PutNumber(bytes, kLongitude, static_cast<std::uint32_t>(message.position.longitude));
        PutNumber(bytes, kAge,
                  message.is_estimated
                      ? static_cast<std::uint16_t>(
                            kEstimated | std::min(message.radius, TeamMessage::kMostRadius))
                      : std::min(message.age, TeamMessage::kMostAge));
    }
    PutNumber(bytes, kSos,
              Packed(static_cast<unsigned>(message.sos) << 2U | static_cast<unsigned>(message.time),
                     message.sos_id));
    PutNumber(bytes, kConfirms, Packed(message.confirms, message.confirms_id));
    bytes[kSequence] = message.sequence;
    bytes[kAgreed] = message.agreed.number;
    bytes[kPlan] = static_cast<std::uint8_t>(static_cast<unsigned>(message.agreed.setting) << 6U |
                                             (message.misses_some ? 0x20U : 0U) | message.round);
    for (std::size_t i = 0; i < message.earlier.size(); ++i) {
        PutNumber(bytes, kEarlier + i * kEarlierSize, Packed(message, message.earlier[i]));
    }
    return bytes;
}

bool Decode(const TeamPlain& bytes, TeamMessage& message) {
    message = {};
    const auto age = GetNumber<std::uint16_t>(bytes, kAge);
    if (age != kNoPosition) {
        message.has_position = true;
        message.is_estimated = (age & kEstimated) != 0;
        (message.is_estimated ? message.radius : message.age) = age & 0x7FFFU;
        message.position = {static_cast<std::int32_t>(GetNumber<std::uint32_t>(bytes, kLatitude)),
                            static_cast<std::int32_t>(GetNumber<std::uint32_t>(bytes, kLongitude))};
    }
    const auto sos = GetNumber<std::uint16_t>(bytes, kSos);
    const auto confirms = GetNumber<std::uint16_t>(bytes, kConfirms);
    const unsigned time = sos >> 12U & 3U;
    message.sos = static_cast<SosState>(sos >> 14U);
    message.time = static_cast<TimeLevel>(time);
    message.sos_id = sos & kMostSosId;
    message.confirms = static_cast<std::uint8_t>(confirms >> 12U);
    message.confirms_id = confirms & kMostSosId;
    message.sequence = bytes[kSequence];
    message.agreed = {bytes[kAgreed], static_cast<std::uint8_t>(bytes[kPlan] >> 6U)};
    message.misses_some = (bytes[kPlan] & 0x20U) != 0;
    message.round = bytes[kPlan] & 0x1FU;
    const auto within = [](std::int32_t value, std::int32_t most) {
        return value >= -most && value <= most;
    };
    if (time > static_cast<unsigned>(TimeLevel::kGps) || message.confirms > kMostMembers ||
        message.agreed.setting >= kSettings || message.round >= kRounds ||
        !within(message.position.latitude, kMostLatitude) ||
        !within(message.position.longitude, kMostLongitude)) {
        return false;
    }
    for (std::size_t i = 0; message.has_position && i < message.earlier.size(); ++i) {
        message.earlier[i] = Unpacked(
            message.position, GetNumber<std::uint32_t>(bytes, kEarlier + i * kEarlierSize));
    }
    return true;
}

PiecePlain Encode(const RoutePiece& piece) {
    PiecePlain bytes{};
    bytes[0] = piece.to;
    bytes[1] = piece.index;
    PutNumber(bytes, 2, piece.size);
    PutNumber(bytes, 4, piece.crc);
    std::copy(piece.bytes.begin(), piece.bytes.end(), bytes.begin() + kPieceHead);
    return bytes;
}

bool Decode(const PiecePlain& bytes, RoutePiece& piece) {
    piece.to = bytes[0];
    piece.index = bytes[1];
    piece.size = GetNumber<std::uint16_t>(bytes, 2);
    piece.crc = GetNumber<std::uint32_t>(bytes, 4);
    std::copy(bytes.begin() + kPieceHead, bytes.end(), piece.bytes.begin());
    const std::size_t pieces = PiecesFor(piece.size);
    return piece.to <= kMostMembers && piece.size > 0 && piece.size <= kMostShared &&
           piece.index < pieces + SparesFor(pieces);
}

bool TeamSeal::Start() {
    number_ = {};
    is_started_ =
        keys_.HasKey() && keys_.NextSession(number_.session) && number_.session <= kMostSession;
    return is_started_;
}

bool TeamSeal::Seal(std::uint8_t own, const TeamMessage& message, Message& out) {
    const TeamPlain plain = Encode(message);
    return SealBytes(static_cast<std::uint8_t>(kPositionKind | own), plain.data(), plain.size(),
                     out);
}

bool TeamSeal::Seal(std::uint8_t own, const RoutePiece& piece, Message& out) {
    const PiecePlain plain = Encode(piece);
    return SealBytes(static_cast<std::uint8_t>(kPieceKind | own), plain.data(), plain.size(), out);
}

bool TeamSeal::SealBytes(std::uint8_t first, const std::uint8_t* plain, std::size_t size,
                         Message& out) {
    if (!is_started_ || number_.counter == kMostCounter) {
        return false;
    }
    ++number_.counter;
    out.bytes[0] = first;
    std::copy(device_.begin(), device_.end(), out.bytes.begin() + kDevice);
    PutNumber(out.bytes, kSession, static_cast<std::uint16_t>(number_.session));
    PutNumber(out.bytes, kCounter, static_cast<std::uint16_t>(number_.counter));
    out.bytes[kCounter + 2] = static_cast<std::uint8_t>(number_.counter >> 16U);
    out.size = kTeamHeadSize + size + device_kit::kSealTagSize;
    return cipher_.seal(keys_.Key(), NonceOf(out), out.bytes.data(), kTeamHeadSize, plain, size,
                        out.bytes.data() + kTeamHeadSize);
}

bool TeamSeal::IsPiece(const Message& sealed) { return (sealed.bytes[0] & 0xF0U) == kPieceKind; }

TeamSeal::Result TeamSeal::Open(std::uint8_t own, const Message& sealed, std::uint8_t& sender,
                                TeamMessage& message) {
    TeamPlain plain{};
    MessageNumber number;
    const Result result =
        OpenBytes(own, sealed, kPositionKind, plain.data(), plain.size(), sender, number);
    if (result != Result::kOk) {
        return result;
    }
    const bool is_readable = Decode(plain, message);
    message.session = static_cast<std::uint16_t>(number.session);
    return is_readable ? Result::kOk : Result::kNotOurs;
}

TeamSeal::Result TeamSeal::Open(std::uint8_t own, const Message& sealed, std::uint8_t& sender,
                                RoutePiece& piece) {
    PiecePlain plain{};
    MessageNumber number;
    const Result result =
        OpenBytes(own, sealed, kPieceKind, plain.data(), plain.size(), sender, number);
    return result == Result::kOk && !Decode(plain, piece) ? Result::kNotOurs : result;
}

TeamSeal::Result TeamSeal::OpenBytes(std::uint8_t own, const Message& sealed, std::uint8_t kind,
                                     std::uint8_t* plain, std::size_t size, std::uint8_t& sender,
                                     MessageNumber& number) {
    sender = sealed.bytes[0] & 0x0FU;
    if (!keys_.HasKey() || sealed.size != kTeamHeadSize + size + device_kit::kSealTagSize ||
        (sealed.bytes[0] & 0xF0U) != kind || sender == 0 || sender > kMostMembers) {
        return Result::kNotOurs;
    }
    // Room for the tag as well, which some libraries use while they work.
    std::array<std::uint8_t, kPiecePlainSize + device_kit::kSealTagSize> opened{};
    if (!cipher_.open(keys_.Key(), NonceOf(sealed), sealed.bytes.data(), kTeamHeadSize,
                      sealed.bytes.data() + kTeamHeadSize, sealed.size - kTeamHeadSize,
                      opened.data())) {
        return Result::kNotOurs;
    }
    if (sender == own) {
        return std::equal(device_.begin(), device_.end(), sealed.bytes.begin() + kDevice)
                   ? Result::kRepeated
                   : Result::kSameNumber;
    }
    number = {GetNumber<std::uint16_t>(sealed.bytes, kSession),
              GetNumber<std::uint16_t>(sealed.bytes, kCounter) |
                  static_cast<std::uint32_t>(sealed.bytes[kCounter + 2]) << 16U};
    if (!memory_.IsNew(sender, number)) {
        return Result::kRepeated;
    }
    // Stored before it is used. When the flash fails, hearing teammates matters more.
    memory_.Heard(sender, number);
    std::copy_n(opened.begin(), size, plain);
    return Result::kOk;
}

}  // namespace team_tracker
