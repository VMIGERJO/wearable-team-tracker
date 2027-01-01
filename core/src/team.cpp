#include "team_tracker/team.hpp"

#include <algorithm>

#include "device_kit/byte_order.hpp"

namespace team_tracker {
namespace {

constexpr std::uint64_t kSecond = SlotClock::kSecond;
// Later than this after the start of the turn, the message could reach into the next slot.
constexpr std::uint64_t kLate = 150'000;
static_assert(static_cast<std::size_t>(TeamSeal::Result::kSameNumber) == 3);

std::uint32_t SecondsSince(std::uint64_t then, std::uint64_t now) {
    return static_cast<std::uint32_t>((now - then) / kSecond);
}

}  // namespace

// Tells keys apart without showing them.
bool Team::KeyId(std::uint32_t& id) const {
    device_kit::Digest digest{};
    if (!sha256_(keys_.Key().data(), keys_.Key().size(), digest)) {
        return false;
    }
    id = device_kit::GetNumber<std::uint32_t>(digest, 0);
    return true;
}

bool Team::Boot() {
    duty_ = device_kit::DutyCycle(device_kit::kDutyCyclePermille, devices_.clock.NowMicros());
    return keys_.Load() && (!keys_.HasKey() || Start());
}

bool Team::Start() {
    std::uint32_t key_id = 0;
    setup_ = {};
    mates_ = {};
    if (!KeyId(key_id) || !memory_.Load(key_id)) {
        return false;
    }
    TeamSetup setup;
    if (!LoadSetup(store_, key_id, setup)) {
        return true;  // the power failed while the team was set up, so that has to be done again
    }
    if (!seal_.Start()) {
        return false;
    }
    setup_ = setup;
    sos_ = static_cast<SosState>(memory_.Sos());
    sos_id_ = memory_.SosId();
    calls_ = 0;
    confirmed_by_ = 0;
    has_news_ = sos_ == SosState::kCalling;
    has_sent_ = false;
    return true;
}

Team::SetupStatus Team::SetUp(const std::uint8_t* data, std::size_t size) {
    TeamSetup setup;
    device_kit::RadioKey key{};
    if (!ReadSetup(data, size, setup, key)) {
        return SetupStatus::kNotReadable;
    }
    std::uint32_t key_id = 0;
    setup_ = {};
    // The names belong to a key, so after a power cut in between there is no team.
    const bool is_stored = keys_.Change(key, false) && KeyId(key_id) &&
                           store_.Mount() == SafeStore::Status::kOk &&
                           StoreSetup(store_, setup, key_id) && Start();
    return is_stored ? SetupStatus::kOk : SetupStatus::kStorageError;
}

void Team::Here(const TrackPoint& here, std::uint32_t steps) {
    steps_ = steps;
    has_fix_ = here.has_position;
    if (has_fix_) {
        has_position_ = true;
        position_ = here.position;
        position_at_ = devices_.clock.NowMicros();
    }
}

void Team::Poll() {
    const std::uint64_t now = devices_.clock.NowMicros();
    if (devices_.buttons != nullptr &&
        button_.Update(devices_.buttons->IsDown(Button::kSos), now)) {
        if (sos_ == SosState::kCalling || sos_ == SosState::kConfirmed) {
            EndCall();
        } else {
            Call();
        }
    }
    Pulse pulse;
    if (devices_.pulse != nullptr && devices_.pulse->Read(pulse)) {
        slots_.FromGps(pulse.at, pulse.unix_seconds);
    }
    if (IsSetUp()) {
        Receive(now);
        Send(now);
    }
}

void Team::Call() {
    if (!IsSetUp() || sos_ == SosState::kCalling || sos_ == SosState::kConfirmed) {
        return;
    }
    // A confirmation of an older call must not stop this one, so each call has its own id.
    ++calls_;
    confirmed_by_ = 0;
    SetSos(SosState::kCalling,
           static_cast<std::uint16_t>((seal_.Session() << 4U | (calls_ & 0xFU)) & kMostSosId));
}

void Team::EndCall() {
    if (sos_ == SosState::kCalling || sos_ == SosState::kConfirmed) {
        SetSos(SosState::kEnded, sos_id_);
    }
}

// Goes out in the next slot, also when the flash fails.
void Team::SetSos(SosState state, std::uint16_t id) {
    sos_ = state;
    sos_id_ = id;
    has_news_ = true;
    memory_.StoreSos(static_cast<std::uint8_t>(state), id);
}

void Team::Receive(std::uint64_t now) {
    device_kit::Message sealed;
    while (devices_.radio.Receive(sealed, 0)) {
        TeamMessage message;
        std::uint8_t sender = 0;
        const TeamSeal::Result result = seal_.Open(setup_.own, sealed, sender, message);
        if (result != TeamSeal::Result::kOk || sender > setup_.count) {
            ++refused_[static_cast<std::size_t>(
                result == TeamSeal::Result::kOk ? TeamSeal::Result::kNotOurs : result)];
            continue;
        }
        if (now >= airtime_) {
            slots_.FromTeammate(now - airtime_, sender, airtime_, message.time, setup_.own, now);
        }
        Take(sender, message, now);
    }
}

void Team::Take(std::uint8_t sender, const TeamMessage& message, std::uint64_t now) {
    Teammate& mate = mates_[sender - 1U];
    mate.was_heard = true;
    mate.heard_at = now;
    // Without a position in the message, the last one still says something.
    if (message.has_position) {
        mate.has_position = true;
        mate.position = message.position;
        mate.position_at = now;
        mate.age_then = message.age;
    }
    // A device whose flash failed forgets its call. Only an end that was sent counts as one.
    if (message.sos != SosState::kNone) {
        mate.sos = message.sos;
        mate.sos_id = message.sos_id;
    }
    mate.is_owed = mate.sos == SosState::kCalling && message.sos == SosState::kCalling;
    if (message.confirms == setup_.own && message.confirms_id == sos_id_ &&
        sos_ == SosState::kCalling) {
        confirmed_by_ = sender;
        SetSos(SosState::kConfirmed, sos_id_);
    }
}

bool Team::HasMoved() const {
    if (steps_ - sent_steps_ >= kMovedSteps || has_position_ != sent_with_position_) {
        return true;
    }
    return has_position_ && DistanceMetres(sent_position_, position_) > kMovedMetres;
}

bool Team::MustSend(std::uint64_t now) {
    const bool is_calling = sos_ == SosState::kCalling;
    if (is_calling || has_news_ || !has_sent_) {
        return true;
    }
    // A position takes what it needs. A confirmation leaves enough for an own call for help.
    const bool owes = std::any_of(mates_.begin(), mates_.end(),
                                  [](const Teammate& mate) { return mate.is_owed; });
    if (owes && duty_.SavedMicros(now) >= 2 * airtime_) {
        return true;
    }
    const std::uint64_t since = now - sent_at_;
    return since >= kStillInterval ||
           (since >= kMovingInterval && (sos_ == SosState::kConfirmed || HasMoved()));
}

void Team::Send(std::uint64_t now) {
    const std::uint64_t phase = slots_.Phase(now);
    const std::uint64_t start = SlotClock::StartOf(setup_.own, airtime_);
    if (phase < start || phase >= start + kLate) {
        return;
    }
    // Once in each round, also when the clock was just corrected.
    if (has_tried_ && now - tried_at_ < SlotClock::kCycle / 2) {
        return;
    }
    if (!MustSend(now) || !duty_.Take(airtime_, now)) {
        return;
    }
    has_tried_ = true;
    tried_at_ = now;
    device_kit::Message sealed;
    const TeamMessage message = Compose(now);
    if (!seal_.Seal(setup_.own, message, sealed) || !devices_.radio.Send(sealed)) {
        return;  // again in the next round
    }
    if (message.confirms != 0) {
        mates_[message.confirms - 1U].is_owed = false;
    }
    ++sent_;
    has_sent_ = true;
    has_news_ = false;
    sent_at_ = now;
    sent_with_position_ = has_position_;
    sent_position_ = position_;
    sent_steps_ = steps_;
}

TeamMessage Team::Compose(std::uint64_t now) {
    TeamMessage message;
    message.has_position = has_position_;
    message.position = position_;
    message.age = static_cast<std::uint16_t>(
        std::min<std::uint32_t>(SecondsSince(position_at_, now), TeamMessage::kMostAge));
    message.time = slots_.Level(now);
    message.sos = sos_;
    message.sos_id = sos_id_;
    for (std::size_t i = 0; i < mates_.size(); ++i) {
        if (mates_[i].is_owed) {
            message.confirms = static_cast<std::uint8_t>(i + 1);
            message.confirms_id = mates_[i].sos_id;
            break;
        }
    }
    return message;
}

TeamRow Team::Row(std::uint8_t number) const {
    TeamRow row;
    if (number < 1 || number > setup_.count) {
        return row;
    }
    const std::uint64_t now = devices_.clock.NowMicros();
    row.name = setup_.names[number - 1U].data();
    if (number == setup_.own) {
        row.was_heard = true;
        row.has_position = has_position_;
        row.position = position_;
        row.age = has_position_ ? SecondsSince(position_at_, now) : 0;
        row.sos = sos_;
        return row;
    }
    const Teammate& mate = mates_[number - 1U];
    row.was_heard = mate.was_heard;
    row.heard_ago = mate.was_heard ? SecondsSince(mate.heard_at, now) : 0;
    row.sos = mate.sos;
    row.has_position = mate.has_position;
    if (mate.has_position) {
        row.position = mate.position;
        row.age = mate.age_then + SecondsSince(mate.position_at, now);
        // An own position from before GPS was lost would give a wrong direction.
        row.has_distance = has_fix_;
    }
    if (row.has_distance) {
        const Spot offset = OffsetMetres(position_, mate.position);
        row.distance = Distance({}, offset);
        row.direction = Direction({}, offset);
    }
    return row;
}

}  // namespace team_tracker
