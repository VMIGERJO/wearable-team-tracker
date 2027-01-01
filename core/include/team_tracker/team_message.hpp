#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

#include "device_kit/radio_keys.hpp"
#include "device_kit/sealed_message.hpp"
#include "team_tracker/position.hpp"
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

// Calls for help are told apart by a number of 12 bits.
inline constexpr std::uint16_t kMostSosId = 0xFFF;

// What one device tells the others. docs/team.md has the layout.
struct TeamMessage {
    bool has_position = false;
    Position position;
    std::uint16_t age = 0;  // of the position, in seconds. Stops at kMostAge
    TimeLevel time = TimeLevel::kNone;
    SosState sos = SosState::kNone;
    std::uint16_t sos_id = 0;
    std::uint8_t confirms = 0;  // the number of the teammate whose call arrived here, or 0
    std::uint16_t confirms_id = 0;

    static constexpr std::uint16_t kMostAge = 0xFFFE;
};

inline constexpr std::size_t kTeamPlainSize = 14;
inline constexpr std::size_t kTeamHeadSize = 9;
// What goes through the air: the head, the hidden part and the tag.
inline constexpr std::size_t kTeamMessageSize =
    kTeamHeadSize + kTeamPlainSize + device_kit::kSealTagSize;

using TeamPlain = std::array<std::uint8_t, kTeamPlainSize>;
TeamPlain Encode(const TeamMessage& message);
// Returns false when it holds something that no device sends.
bool Decode(const TeamPlain& bytes, TeamMessage& message);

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
    Result Open(std::uint8_t own, const device_kit::Message& sealed, std::uint8_t& sender,
                TeamMessage& message);

private:
    device_kit::RadioKeys& keys_;
    TeamMemory& memory_;
    device_kit::Aes256Gcm cipher_;
    std::array<std::uint8_t, 3> device_;
    bool is_started_ = false;
    device_kit::MessageNumber number_;
};

}  // namespace team_tracker
