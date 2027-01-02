#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

#include "device_kit/duty_cycle.hpp"
#include "device_kit/hash.hpp"
#include "device_kit/radio.hpp"
#include "device_kit/radio_keys.hpp"
#include "device_kit/sealed_message.hpp"
#include "team_tracker/devices.hpp"
#include "team_tracker/heard.hpp"
#include "team_tracker/radio_choice.hpp"
#include "team_tracker/route_share.hpp"
#include "team_tracker/safe_store.hpp"
#include "team_tracker/slot_clock.hpp"
#include "team_tracker/sos_button.hpp"
#include "team_tracker/team_memory.hpp"
#include "team_tracker/team_message.hpp"
#include "team_tracker/team_radio.hpp"
#include "team_tracker/team_setup.hpp"
#include "team_tracker/track.hpp"

namespace team_tracker {

// The parts of a board that sharing positions needs. A part that the board doesn't have is null.
struct TeamDevices {
    device_kit::Clock& clock;
    TeamRadio& radio;
    // Two sectors each: the key, the numbers of the messages, and the names.
    device_kit::FlashDevice& keys;
    device_kit::FlashDevice& memory;
    device_kit::FlashDevice& setup;
    SecondPulse* pulse = nullptr;
    Buttons* buttons = nullptr;
    HeardSink* heard = nullptr;
};

// One line of the list of teammates on the screen (TT-01).
struct TeamRow {
    const char* name = "";
    bool was_heard = false;
    std::uint32_t heard_ago = 0;  // seconds since the last message
    bool has_position = false;
    Position position;
    std::uint32_t age = 0;  // of the position, in seconds
    // Whether it was an estimate, and the radius of its circle in metres then (TT-10).
    bool is_estimated = false;
    std::uint16_t radius = 0;
    // Only when this device has a position too.
    bool has_distance = false;
    float distance = 0.0F;   // metres
    float direction = 0.0F;  // degrees from true north
    SosState sos = SosState::kNone;
    // Positions of this teammate since this device started (TT-06).
    std::uint32_t direct = 0;    // in their own message
    std::uint32_t repaired = 0;  // that message was lost, and a later one had it too
    std::uint32_t missing = 0;
};

// Where a teammate was, for the line behind them on the map.
struct TrailPoint {
    Position position;
    std::uint64_t at = 0;  // microseconds on the clock of this device
    bool is_repaired = false;
    bool is_estimated = false;
};

// Shares the position with the team, keeps those of the others, and calls for help (TT-01 to
// TT-04). Messages go out only in the time slot of this device and within the airtime limit. The
// team changes its radio setting together when messages get lost (TT-05), and a route can go to
// the others in pieces (TT-07).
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
    // The first rounds of every 24. Everyone then uses the setting that reaches furthest, and
    // sends, so that a device that lost the others finds them again (TT-05).
    static constexpr std::uint8_t kCommonRounds = 2;
    static constexpr std::size_t kTrailPoints = 8;
    // Airtime that the pieces of a route leave for calls, in microseconds. About eight calls.
    static constexpr std::uint32_t kKeptForCalls = 5'000'000;

    Team(const TeamDevices& devices, device_kit::Sha256 sha256,
         const device_kit::Aes256Gcm& cipher, std::uint64_t device_id)
        : devices_(devices),
          sha256_(sha256),
          keys_(devices.keys, sha256),
          memory_(devices.memory),
          store_(devices.setup),
          seal_(keys_, memory_, cipher, device_id),
          duty_{device_kit::DutyCycle(kPermille[0], 0), device_kit::DutyCycle(kPermille[1], 0)} {}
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
    // The last positions of a teammate, oldest first. Returns how many there are.
    std::size_t Trail(std::uint8_t number, std::array<TrailPoint, kTrailPoints>& points) const;
    SosState Sos() const { return sos_; }
    std::uint8_t ConfirmedBy() const { return confirmed_by_; }  // 0 after a restart
    // False when the chip refused its settings.
    bool RadioWorks() const { return !IsSetUp() || tuned_ != kNotTuned; }
    TimeLevel Time() const { return slots_.Level(devices_.clock.NowMicros()); }

    // The index in kRadioSettings that the team uses now, apart from the common rounds.
    std::uint8_t Setting() const { return is_kept_ ? kept_ : choice_.Current(); }
    // What it changes to after the next common rounds. The same as Setting() when nothing changes.
    std::uint8_t NextSetting() const { return choice_.Agreed().setting; }
    // Keeps one setting and never changes, to compare with. All devices need the same one.
    void KeepSetting(std::uint8_t setting);

    // Sends the stored route to a teammate, or to kEveryone. It takes ten seconds for each piece.
    // Returns false when there is no route, when it is too long, or without a team.
    bool ShareRoute(SafeStore& route, std::uint8_t to);
    const RouteSender& Sharing() const { return sender_; }
    // The route that someone sent. The wearer decides what to do with it.
    const RouteReceiver& Offered() const { return receiver_; }
    void ForgetOffer() { receiver_.Clear(); }

    // Of one position message in the usual setting, in microseconds.
    std::uint32_t Airtime() const { return AirtimeOf(kUsualSetting, kTeamMessageSize); }
    // In the band of the setting that the team uses now.
    std::uint32_t SavedAirtime() {
        return DutyOf(Setting()).SavedMicros(devices_.clock.NowMicros());
    }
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
        bool is_estimated = false;
        std::uint16_t radius = 0;
        SosState sos = SosState::kNone;
        std::uint16_t sos_id = 0;
        bool is_owed = false;  // a confirmation that their call arrived
        std::uint16_t session = 0;
        std::uint8_t sequence = 0;
        LossHistory losses;
        bool is_from_before = false;  // the last message, before the setting changed
        std::uint32_t direct = 0;
        std::uint32_t repaired = 0;
        std::uint32_t missing = 0;
        std::array<TrailPoint, kTrailPoints> trail{};
        std::size_t trail_count = 0;
    };
    // A position that was sent, for the repair data in the next messages.
    struct SentPosition {
        bool is_known = false;
        Position position;
        std::uint64_t at = 0;
        bool is_estimated = false;
    };

    bool KeyId(std::uint32_t& id) const;
    bool Start();
    void SetSos(SosState state, std::uint16_t id);
    static std::uint32_t AirtimeOf(std::uint8_t setting, std::size_t size) {
        return device_kit::AirtimeMicros(kRadioSettings[setting].lora, size);
    }
    device_kit::DutyCycle& DutyOf(std::uint8_t setting) {
        return duty_[static_cast<std::size_t>(kRadioSettings[setting].band)];
    }
    bool IsCommonRound(std::uint64_t now) const;
    std::uint8_t SettingFor(std::uint64_t now) const;
    void Tune(std::uint64_t now);
    void Receive(std::uint64_t now);
    void TakePiece(const device_kit::Message& sealed, std::uint64_t now);
    static void AddToTrail(Teammate& mate, const TrailPoint& point);
    void Report(std::uint8_t sender, const TeamMessage* message, std::uint8_t missed);
    // Returns how many messages were lost before this one, as in HeardMessage.
    std::uint8_t CountPositions(Teammate& mate, const TeamMessage& message, std::uint64_t now);
    std::uint8_t Take(std::uint8_t sender, const TeamMessage& message, std::uint64_t now);
    bool HasMoved() const;
    bool MustSend(std::uint64_t now);
    void Send(std::uint64_t now);
    void SendPiece(std::uint64_t now);
    void ReviewSetting(std::uint64_t now);
    TeamMessage Compose(std::uint64_t now);

    TeamDevices devices_;
    device_kit::Sha256 sha256_;
    device_kit::RadioKeys keys_;
    TeamMemory memory_;
    SafeStore store_;
    TeamSeal seal_;
    SlotClock slots_;
    SosButton button_;
    std::array<device_kit::DutyCycle, kBands> duty_;
    TeamSetup setup_;
    std::array<Teammate, kMostMembers> mates_{};

    static constexpr std::uint8_t kNotTuned = 0xFF;
    std::uint8_t tuned_ = kNotTuned;
    std::uint64_t started_at_ = 0;
    bool was_common_ = false;
    bool is_kept_ = false;
    std::uint8_t kept_ = kUsualSetting;
    RadioChoice choice_;
    bool misses_some_ = false;
    std::uint64_t heard_any_at_ = 0;

    RouteSender sender_;
    RouteReceiver receiver_;
    bool has_sent_piece_ = false;
    std::uint64_t piece_sent_at_ = 0;
    std::uint64_t others_pieces_at_ = 0;  // or when sharing began

    bool has_position_ = false;  // once
    bool has_position_now_ = false;
    Position position_;
    std::uint64_t position_at_ = 0;
    bool is_estimated_ = false;
    std::uint16_t radius_ = 0;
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
    std::uint8_t sequence_ = 0;  // of the next message
    std::array<SentPosition, 2> earlier_{};
    std::uint32_t sent_ = 0;
    std::array<std::uint32_t, 4> refused_{};
};

}  // namespace team_tracker
