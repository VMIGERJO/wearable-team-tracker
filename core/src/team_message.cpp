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

// The high half of the first byte is the version of the messages. The cold chain has 3, so neither
// takes the other for its own. The low half is the number of the sender.
constexpr std::uint8_t kVersion = 0x40;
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
constexpr std::uint16_t kNoPosition = 0xFFFF;
constexpr std::int32_t kMostLatitude = 900'000'000;
constexpr std::int32_t kMostLongitude = 1'800'000'000;

std::uint16_t Packed(unsigned high, unsigned id) {
    return static_cast<std::uint16_t>(high << 12U | (id & kMostSosId));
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
        PutNumber(bytes, kAge, std::min(message.age, TeamMessage::kMostAge));
    }
    PutNumber(bytes, kSos,
              Packed(static_cast<unsigned>(message.sos) << 2U | static_cast<unsigned>(message.time),
                     message.sos_id));
    PutNumber(bytes, kConfirms, Packed(message.confirms, message.confirms_id));
    return bytes;
}

bool Decode(const TeamPlain& bytes, TeamMessage& message) {
    message = {};
    const auto age = GetNumber<std::uint16_t>(bytes, kAge);
    if (age != kNoPosition) {
        message.has_position = true;
        message.age = age;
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
    const auto within = [](std::int32_t value, std::int32_t most) {
        return value >= -most && value <= most;
    };
    return time <= static_cast<unsigned>(TimeLevel::kGps) && message.confirms <= kMostMembers &&
           within(message.position.latitude, kMostLatitude) &&
           within(message.position.longitude, kMostLongitude);
}

bool TeamSeal::Start() {
    number_ = {};
    is_started_ =
        keys_.HasKey() && keys_.NextSession(number_.session) && number_.session <= kMostSession;
    return is_started_;
}

bool TeamSeal::Seal(std::uint8_t own, const TeamMessage& message, Message& out) {
    if (!is_started_ || number_.counter == kMostCounter) {
        return false;
    }
    ++number_.counter;
    out.bytes[0] = static_cast<std::uint8_t>(kVersion | own);
    std::copy(device_.begin(), device_.end(), out.bytes.begin() + kDevice);
    PutNumber(out.bytes, kSession, static_cast<std::uint16_t>(number_.session));
    PutNumber(out.bytes, kCounter, static_cast<std::uint16_t>(number_.counter));
    out.bytes[kCounter + 2] = static_cast<std::uint8_t>(number_.counter >> 16U);
    out.size = kTeamMessageSize;
    const TeamPlain plain = Encode(message);
    return cipher_.seal(keys_.Key(), NonceOf(out), out.bytes.data(), kTeamHeadSize, plain.data(),
                        plain.size(), out.bytes.data() + kTeamHeadSize);
}

TeamSeal::Result TeamSeal::Open(std::uint8_t own, const Message& sealed, std::uint8_t& sender,
                                TeamMessage& message) {
    sender = sealed.bytes[0] & 0x0FU;
    if (!keys_.HasKey() || sealed.size != kTeamMessageSize ||
        (sealed.bytes[0] & 0xF0U) != kVersion || sender == 0 || sender > kMostMembers) {
        return Result::kNotOurs;
    }
    // Room for the tag as well, which some libraries use while they work.
    std::array<std::uint8_t, kTeamPlainSize + device_kit::kSealTagSize> opened{};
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
    const MessageNumber number{
        GetNumber<std::uint16_t>(sealed.bytes, kSession),
        GetNumber<std::uint16_t>(sealed.bytes, kCounter) |
            static_cast<std::uint32_t>(sealed.bytes[kCounter + 2]) << 16U};
    if (!memory_.IsNew(sender, number)) {
        return Result::kRepeated;
    }
    // Stored before it is used. When the flash fails, hearing teammates matters more.
    memory_.Heard(sender, number);
    TeamPlain plain{};
    std::copy_n(opened.begin(), plain.size(), plain.begin());
    return Decode(plain, message) ? Result::kOk : Result::kNotOurs;
}

}  // namespace team_tracker
