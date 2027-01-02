#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

#include "device_kit/radio_keys.hpp"
#include "device_kit/sealed_message.hpp"
#include "team_tracker/position.hpp"
#include "team_tracker/radio_choice.hpp"
#include "team_tracker/spare_pieces.hpp"
#include "team_tracker/team_memory.hpp"

namespace team_tracker {

enum class SosState : std::uint8_t {
    kNone,
    kCalling,    // repeats until someone confirms
    kConfirmed,  // still needs help, and someone knows
    kEnded,      // told from then on, so that nobody keeps showing an old call
};

// How sure a device is of the time, which decides who follows whom. See SlotClock.
enum class TimeLevel : std::uint8_t {
    kNone,  // never had it
    kKept,  // had it once, and counts on from there
    kGps,   // had it from GPS a short while ago
};

// Rounds of ten seconds in which everyone has a turn. They are counted from 0 to 23. See SlotClock.
inline constexpr std::uint8_t kRounds = 24;

// Calls for help are told apart by a number of 12 bits.
inline constexpr std::uint16_t kMostSosId = 0xFFF;

// Where the sender was in one of the messages before this one (TT-06).
struct EarlierPosition {
    bool is_known = false;
    Position position;         // exact to half a metre
    std::uint16_t older = 0;   // than the position of this message, in seconds, exact to two
    bool is_estimated = false;
};

// What one device tells the others. docs/team.md has the layout.
struct TeamMessage {
    bool has_position = false;
    Position position;
    std::uint16_t age = 0;  // of the position, in seconds. Stops at kMostAge
    // From steps and compass (TT-10). Such a position is always one of this moment, so the message
    // has the radius of its circle in the place of the age.
    bool is_estimated = false;
    std::uint16_t radius = 0;  // metres. Stops at kMostRadius
    TimeLevel time = TimeLevel::kNone;
    SosState sos = SosState::kNone;
    std::uint16_t sos_id = 0;
    std::uint8_t confirms = 0;  // the number of the teammate whose call arrived here, or 0
    std::uint16_t confirms_id = 0;
    std::uint8_t sequence = 0;  // one higher with each of these messages, and 0 after 255
    Choice agreed;              // about the radio setting (TT-05)
    bool misses_some = false;   // messages of a teammate
    std::uint8_t round = 0;     // in which this is sent
    // From the last message and the one before that.
    std::array<EarlierPosition, 2> earlier{};

    std::uint16_t session = 0;  // of the sender. Comes from the head when a message is opened

    static constexpr std::uint16_t kMostAge = 0x7FFF;
    static constexpr std::uint16_t kMostRadius = 0x7FFE;
};

// A piece of a route, or a spare piece (TT-07).
struct RoutePiece {
    std::uint8_t to = 0;  // the number of a teammate, or 0 for everyone
    std::uint8_t index = 0;
    std::uint16_t size = 0;  // of the whole route
    std::uint32_t crc = 0;
    PieceBytes bytes{};
};

inline constexpr std::size_t kTeamPlainSize = 25;
inline constexpr std::size_t kTeamHeadSize = 9;
// What goes through the air: the head, the hidden part and the tag.
inline constexpr std::size_t kTeamMessageSize =
    kTeamHeadSize + kTeamPlainSize + device_kit::kSealTagSize;

inline constexpr std::size_t kPiecePlainSize = 8 + kPieceBytes;
inline constexpr std::size_t kPieceMessageSize =
    kTeamHeadSize + kPiecePlainSize + device_kit::kSealTagSize;
static_assert(kPieceMessageSize <= device_kit::kMaxMessageSize);

using TeamPlain = std::array<std::uint8_t, kTeamPlainSize>;
TeamPlain Encode(const TeamMessage& message);
// Returns false when it holds something that no device sends.
bool Decode(const TeamPlain& bytes, TeamMessage& message);
using PiecePlain = std::array<std::uint8_t, kPiecePlainSize>;
PiecePlain Encode(const RoutePiece& piece);
bool Decode(const PiecePlain& bytes, RoutePiece& piece);

// Encrypts messages to the whole team with the one key that they share, and refuses a message that
// was changed or that was heard before, also after a restart (TT-02).
//
// Nobody may ever encrypt two messages with the same key and number. Each device therefore puts
// three bytes of its own chip number in front of the session and the counter, so that two devices
// that got the same team number by mistake still differ.
class TeamSeal {
public:
    enum class Result : std::uint8_t {
        kOk,
        kNotOurs,     // changed on the way, or made with another key
        kRepeated,    // heard before, or older than one that was
        kSameNumber,  // real, and from another device that has our number
    };

    // All of them must outlive this.
    TeamSeal(device_kit::RadioKeys& keys, TeamMemory& memory, const device_kit::Aes256Gcm& cipher,
             std::uint64_t device_id)
        : keys_(keys),
          memory_(memory),
          cipher_(cipher),
          device_{static_cast<std::uint8_t>(device_id), static_cast<std::uint8_t>(device_id >> 8U),
                  static_cast<std::uint8_t>(device_id >> 16U)} {}

    // Call after every start and every new key. Takes a session that was never used, so without
    // flash or a key there are no messages.
    bool Start();
    std::uint32_t Session() const { return number_.session; }

    // `own` is the number of this device in the team, from 1.
    bool Seal(std::uint8_t own, const TeamMessage& message, device_kit::Message& out);
    bool Seal(std::uint8_t own, const RoutePiece& piece, device_kit::Message& out);
    // Whether to open it as a piece of a route. Anyone can write this, and then it does not open.
    static bool IsPiece(const device_kit::Message& sealed);
    Result Open(std::uint8_t own, const device_kit::Message& sealed, std::uint8_t& sender,
                TeamMessage& message);
    Result Open(std::uint8_t own, const device_kit::Message& sealed, std::uint8_t& sender,
                RoutePiece& piece);

private:
    bool SealBytes(std::uint8_t first, const std::uint8_t* plain, std::size_t size,
                   device_kit::Message& out);
    Result OpenBytes(std::uint8_t own, const device_kit::Message& sealed, std::uint8_t kind,
                     std::uint8_t* plain, std::size_t size, std::uint8_t& sender,
                     device_kit::MessageNumber& number);

    device_kit::RadioKeys& keys_;
    TeamMemory& memory_;
    device_kit::Aes256Gcm cipher_;
    std::array<std::uint8_t, 3> device_;
    bool is_started_ = false;
    device_kit::MessageNumber number_;
};

}  // namespace team_tracker
