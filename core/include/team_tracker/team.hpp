#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

#include "device_kit/duty_cycle.hpp"
#include "device_kit/hash.hpp"
#include "device_kit/lora.hpp"
#include "device_kit/radio.hpp"
#include "device_kit/radio_keys.hpp"
#include "device_kit/sealed_message.hpp"
#include "team_tracker/devices.hpp"
#include "team_tracker/safe_store.hpp"
#include "team_tracker/slot_clock.hpp"
#include "team_tracker/sos_button.hpp"
#include "team_tracker/team_memory.hpp"
#include "team_tracker/team_message.hpp"
#include "team_tracker/team_setup.hpp"
#include "team_tracker/track.hpp"

namespace team_tracker {

// The settings that everyone in a team has. Spreading factor 9 is between reach and airtime.
inline constexpr device_kit::LoraSettings kTeamRadio{};

// The parts of a board that sharing positions needs. A part that the board doesn't have is null.
struct TeamDevices {
    device_kit::Clock& clock;
    device_kit::Radio& radio;
    // Two sectors each: the key, the numbers of the messages, and the names.
    device_kit::FlashDevice& keys;
    device_kit::FlashDevice& memory;
    device_kit::FlashDevice& setup;
    SecondPulse* pulse = nullptr;
    Buttons* buttons = nullptr;
};

// One line of the list of teammates on the screen (TT-01).
struct TeamRow {
    const char* name = "";
    bool was_heard = false;
    std::uint32_t heard_ago = 0;  // seconds since the last message
    bool has_position = false;
    Position position;
    std::uint32_t age = 0;  // of the position, in seconds
    // Only when this device has a position too.
    bool has_distance = false;
    float distance = 0.0F;   // metres
    float direction = 0.0F;  // degrees from true north
    SosState sos = SosState::kNone;
};

// Shares the position with the team, keeps those of the others, and calls for help (TT-01 to
// TT-04). Messages go out only in the time slot of this device and within the airtime limit.
class Team {
public:
    // A moving device sends every 50 seconds and a still one every 280, which leaves some room
    // below the 60 seconds and 5 minutes of TT-03. Slots come every 10 seconds, so the code looks
    // for the first one after 45 or 275.
    static constexpr std::uint64_t kMovingInterval = 45 * SlotClock::kSecond;
    static constexpr std::uint64_t kStillInterval = 275 * SlotClock::kSecond;
    // Since the last message. GPS wanders a few metres for someone who stands still.
    static constexpr float kMovedMetres = 25.0F;
    static constexpr std::uint32_t kMovedSteps = 20;

    Team(const TeamDevices& devices, device_kit::Sha256 sha256,
         const device_kit::Aes256Gcm& cipher, std::uint64_t device_id)
        : devices_(devices),
          sha256_(sha256),
          keys_(devices.keys, sha256),
          memory_(devices.memory),
          store_(devices.setup),
          seal_(keys_, memory_, cipher, device_id),
          airtime_(device_kit::AirtimeMicros(kTeamRadio, kTeamMessageSize)),
          duty_(device_kit::kDutyCyclePermille, 0) {}
    // The parts point to each other.
    Team(const Team&) = delete;
    Team& operator=(const Team&) = delete;

    // Call once after the power comes on. Goes on with a call for help that was not ended. Returns
    // false if the flash fails. Without a team it returns true and does nothing further.
    bool Boot();
    // Makes this device part of a team, or of another one. Everyone in it needs a new key.
    enum class SetupStatus : std::uint8_t { kOk, kNotReadable, kStorageError };
    SetupStatus SetUp(const std::uint8_t* data, std::size_t size);

    // The position of this moment, or none, and the steps since power-on. Call every second.
    void Here(const TrackPoint& here, std::uint32_t steps);
    // Call at least 20 times a second. It sends, which takes 0.27 seconds on a real radio.
    void Poll();

    // What the button does as well. `Call` does nothing without a team or during a call.
    void Call();
    void EndCall();

    bool IsSetUp() const { return setup_.count > 0; }
    std::uint8_t Own() const { return setup_.own; }
    std::uint8_t Count() const { return setup_.count; }
    // `number` is from 1 to Count(). That of this device gives its own last position.
    TeamRow Row(std::uint8_t number) const;
    SosState Sos() const { return sos_; }
    std::uint8_t ConfirmedBy() const { return confirmed_by_; }  // 0 after a restart
    TimeLevel Time() const { return slots_.Level(devices_.clock.NowMicros()); }

    std::uint32_t Airtime() const { return airtime_; }  // of one message, in microseconds
    std::uint32_t SavedAirtime() { return duty_.SavedMicros(devices_.clock.NowMicros()); }
    std::uint32_t Sent() const { return sent_; }
    std::uint32_t Refused(TeamSeal::Result reason) const {
        return refused_[static_cast<std::size_t>(reason)];
    }

private:
    struct Teammate {
        bool was_heard = false;
        std::uint64_t heard_at = 0;
        bool has_position = false;
        Position position;
        std::uint64_t position_at = 0;
        std::uint16_t age_then = 0;
        SosState sos = SosState::kNone;
        std::uint16_t sos_id = 0;
        bool is_owed = false;  // a confirmation that their call arrived
    };

    bool KeyId(std::uint32_t& id) const;
    bool Start();
    void SetSos(SosState state, std::uint16_t id);
    void Receive(std::uint64_t now);
    void Take(std::uint8_t sender, const TeamMessage& message, std::uint64_t now);
    bool HasMoved() const;
    bool MustSend(std::uint64_t now);
    void Send(std::uint64_t now);
    TeamMessage Compose(std::uint64_t now);

    TeamDevices devices_;
    device_kit::Sha256 sha256_;
    device_kit::RadioKeys keys_;
    TeamMemory memory_;
    SafeStore store_;
    TeamSeal seal_;
    SlotClock slots_;
    SosButton button_;
    std::uint32_t airtime_;
    device_kit::DutyCycle duty_;
    TeamSetup setup_;
    std::array<Teammate, kMostMembers> mates_{};

    bool has_position_ = false;  // once
    bool has_fix_ = false;       // now
    Position position_;
    std::uint64_t position_at_ = 0;
    std::uint32_t steps_ = 0;

    SosState sos_ = SosState::kNone;
    std::uint16_t sos_id_ = 0;
    std::uint32_t calls_ = 0;
    std::uint8_t confirmed_by_ = 0;
    bool has_news_ = false;  // about the own call

    bool has_tried_ = false;
    std::uint64_t tried_at_ = 0;
    bool has_sent_ = false;
    std::uint64_t sent_at_ = 0;
    bool sent_with_position_ = false;
    Position sent_position_;
    std::uint32_t sent_steps_ = 0;
    std::uint32_t sent_ = 0;
    std::array<std::uint32_t, 4> refused_{};
};

}  // namespace team_tracker
