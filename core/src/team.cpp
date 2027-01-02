#include "team_tracker/team.hpp"

#include <algorithm>
#include <cmath>

#include "device_kit/byte_order.hpp"

namespace team_tracker {
namespace {

constexpr std::uint64_t kSecond = SlotClock::kSecond;
// Later than this after the start of the turn, the message could reach into the next slot.
constexpr std::uint64_t kLate = 150'000;
// Nothing heard for longer than this means nothing about the setting.
constexpr std::uint64_t kAlone = 300 * kSecond;
// Everyone who moves sends at least once in this time.
constexpr std::uint64_t kLook = 75 * kSecond;
// Of silence on the last second of each round before a device begins to send its route.
constexpr std::uint64_t kPiecePause = 3;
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
    for (std::size_t band = 0; band < duty_.size(); ++band) {
        duty_[band] = device_kit::DutyCycle(kPermille[band], devices_.clock.NowMicros());
    }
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
    has_news_ = false;
    has_sent_ = false;
    started_at_ = devices_.clock.NowMicros();
    choice_.Restart(started_at_);
    earlier_ = {};
    sender_.Stop();
    receiver_.Clear();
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
    has_position_now_ = here.has_position;
    if (has_position_now_) {
        has_position_ = true;
        position_ = here.position;
        position_at_ = devices_.clock.NowMicros();
        is_estimated_ = here.is_estimated;
        radius_ = static_cast<std::uint16_t>(
            std::min(std::ceil(here.radius), static_cast<float>(TeamMessage::kMostRadius)));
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
        if (tuned_ == kNotTuned) {
            Tune(now);
        }
        Receive(now);
        Tune(now);
        Send(now);
        SendPiece(now);
    }
}

void Team::KeepSetting(std::uint8_t setting) {
    is_kept_ = true;
    kept_ = setting;
}

// Without the time, a device can't tell which round it is.
bool Team::IsCommonRound(std::uint64_t now) const {
    return !is_kept_ && slots_.Level(now) != TimeLevel::kNone &&
           slots_.Round(now) < kCommonRounds;
}

std::uint8_t Team::SettingFor(std::uint64_t now) const {
    if (slots_.Level(now) == TimeLevel::kNone) {
        // Looks for the team at its usual setting, and then waits where everyone comes by.
        const bool is_looking = now - started_at_ < kLook;
        return is_kept_ ? kept_ : is_looking ? kUsualSetting : kFarSetting;
    }
    if (slots_.Phase(now) >= kMostMembers * kSecond) {
        return kRouteSetting;
    }
    return is_kept_ ? kept_ : IsCommonRound(now) ? kFarSetting : choice_.Current();
}

void Team::Tune(std::uint64_t now) {
    const bool is_common = IsCommonRound(now);
    if (was_common_ && !is_common && choice_.Start(now)) {
        // The losses of the old setting say nothing about the new one.
        for (Teammate& mate : mates_) {
            mate.losses.Clear();
            mate.is_from_before = true;
        }
    }
    was_common_ = is_common;
    const std::uint8_t setting = SettingFor(now);
    if (setting != tuned_ && devices_.radio.Use(kRadioSettings[setting])) {
        tuned_ = setting;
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
        if (TeamSeal::IsPiece(sealed)) {
            TakePiece(sealed, now);
            continue;
        }
        TeamMessage message;
        std::uint8_t sender = 0;
        const TeamSeal::Result result = seal_.Open(setup_.own, sealed, sender, message);
        if (result != TeamSeal::Result::kOk || sender > setup_.count) {
            ++refused_[static_cast<std::size_t>(
                result == TeamSeal::Result::kOk ? TeamSeal::Result::kNotOurs : result)];
            continue;
        }
        // The radio was never tuned if the chip failed. The clock then has nothing to go by.
        const std::uint32_t airtime = AirtimeOf(tuned_ == kNotTuned ? kUsualSetting : tuned_,
                                                sealed.size);
        if (now >= airtime) {
            slots_.FromTeammate(now - airtime, sender, airtime, message.round, message.time,
                                setup_.own, now);
        }
        Report(sender, &message, Take(sender, message, now));
    }
}

// The power follows from the setting, because the whole team has the same table (TT-18).
void Team::Report(std::uint8_t sender, const TeamMessage* message, std::uint8_t missed) {
    if (devices_.heard == nullptr || tuned_ == kNotTuned) {
        return;
    }
    HeardMessage heard;
    heard.sender = sender;
    heard.setting = tuned_;
    heard.power_dbm = static_cast<std::uint8_t>(kRadioSettings[tuned_].power_dbm);
    heard.has_signal = devices_.radio.ReadSignal(heard.signal);
    heard.missed = missed;
    if (message != nullptr && message->has_position) {
        heard.has_position = true;
        heard.is_estimated = message->is_estimated;
        heard.position = message->position;
    }
    devices_.heard->OnHeard(heard);
}

void Team::TakePiece(const device_kit::Message& sealed, std::uint64_t now) {
    RoutePiece piece;
    std::uint8_t sender = 0;
    const TeamSeal::Result result = seal_.Open(setup_.own, sealed, sender, piece);
    if (result != TeamSeal::Result::kOk || sender > setup_.count) {
        ++refused_[static_cast<std::size_t>(
            result == TeamSeal::Result::kOk ? TeamSeal::Result::kNotOurs : result)];
        return;
    }
    others_pieces_at_ = now;
    Report(sender, nullptr, HeardMessage::kNotKnown);
    if (piece.to == kEveryone || piece.to == setup_.own) {
        receiver_.Take(sender, piece);
    }
}

void Team::AddToTrail(Teammate& mate, const TrailPoint& point) {
    // Someone without GPS sends the same position again.
    if (mate.trail_count > 0 && point.at < mate.trail[mate.trail_count - 1].at + 2 * kSecond) {
        return;
    }
    if (mate.trail_count == kTrailPoints) {
        std::copy(mate.trail.begin() + 1, mate.trail.end(), mate.trail.begin());
        --mate.trail_count;
    }
    mate.trail[mate.trail_count++] = point;
}

// The numbers of the messages tell which ones were lost. Their positions may be in this one.
std::uint8_t Team::CountPositions(Teammate& mate, const TeamMessage& message, std::uint64_t now) {
    std::uint8_t missed = 0;
    // After a restart the numbers say nothing, and after half an hour they may have gone round.
    const bool goes_on = mate.was_heard && mate.session == message.session &&
                         now - mate.heard_at < 1800 * kSecond;
    if (goes_on) {
        missed = static_cast<std::uint8_t>(message.sequence - mate.sequence - 1);
        // What was lost before the setting changed can only show in the first message after it.
        mate.losses.Heard(mate.is_from_before ? 0 : missed);
    }
    mate.is_from_before = false;
    mate.session = message.session;
    mate.sequence = message.sequence;
    const std::uint8_t known =
        goes_on ? std::min(missed, HeardMessage::kMostMissed) : HeardMessage::kNotKnown;
    if (!message.has_position) {
        return known;
    }
    const auto before = [](std::uint64_t moment, std::uint32_t seconds) {
        return moment - std::min<std::uint64_t>(moment, seconds * kSecond);
    };
    const std::uint64_t at = before(now, message.age);
    std::uint32_t repaired = 0;
    for (std::size_t i = message.earlier.size(); i > 0; --i) {
        const EarlierPosition& earlier = message.earlier[i - 1];
        if (!earlier.is_known || (goes_on && i > missed)) {
            continue;
        }
        AddToTrail(mate,
                   {earlier.position, before(at, earlier.older), true, earlier.is_estimated});
        ++repaired;
    }
    AddToTrail(mate, {message.position, at, false, message.is_estimated});
    ++mate.direct;
    if (goes_on) {
        mate.repaired += repaired;
        mate.missing += missed - repaired;
    }
    return known;
}

std::uint8_t Team::Take(std::uint8_t sender, const TeamMessage& message, std::uint64_t now) {
    Teammate& mate = mates_[sender - 1U];
    const std::uint8_t missed = CountPositions(mate, message, now);
    heard_any_at_ = now;
    if (message.misses_some) {
        choice_.SomeoneMisses(now);
    }
    choice_.Heard(message.agreed);
    mate.was_heard = true;
    mate.heard_at = now;
    // Without a position in the message, the last one still says something.
    if (message.has_position) {
        mate.has_position = true;
        mate.position = message.position;
        mate.position_at = now;
        mate.age_then = message.age;
        mate.is_estimated = message.is_estimated;
        mate.radius = message.radius;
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
    return missed;
}

bool Team::HasMoved() const {
    if (steps_ - sent_steps_ >= kMovedSteps || has_position_ != sent_with_position_) {
        return true;
    }
    return has_position_ && DistanceMetres(sent_position_, position_) > kMovedMetres;
}

bool Team::MustSend(std::uint64_t now) {
    const bool is_calling = sos_ == SosState::kCalling;
    if (is_calling || has_news_ || !has_sent_ || IsCommonRound(now)) {
        return true;
    }
    // A position takes what it needs. A confirmation leaves enough for an own call for help.
    const bool owes = std::any_of(mates_.begin(), mates_.end(),
                                  [](const Teammate& mate) { return mate.is_owed; });
    if (owes &&
        DutyOf(tuned_).SavedMicros(now) >= 2 * AirtimeOf(tuned_, kTeamMessageSize)) {
        return true;
    }
    const std::uint64_t since = now - sent_at_;
    return since >= kStillInterval ||
           (since >= kMovingInterval && (sos_ == SosState::kConfirmed || HasMoved()));
}

void Team::Send(std::uint64_t now) {
    if (tuned_ >= kSettings) {
        return;
    }
    const std::uint32_t airtime = AirtimeOf(tuned_, kTeamMessageSize);
    const std::uint64_t phase = slots_.Phase(now);
    const std::uint64_t start = SlotClock::StartOf(setup_.own, airtime);
    if (phase < start || phase >= start + kLate) {
        return;
    }
    // Once in each round, also when the clock was just corrected.
    if (has_tried_ && now - tried_at_ < SlotClock::kCycle / 2) {
        return;
    }
    if (!MustSend(now) || !DutyOf(tuned_).Take(airtime, now)) {
        return;
    }
    has_tried_ = true;
    tried_at_ = now;
    ReviewSetting(now);
    device_kit::Message sealed;
    const TeamMessage message = Compose(now);
    if (!seal_.Seal(setup_.own, message, sealed) || !devices_.radio.Send(sealed)) {
        return;  // again in the next round
    }
    if (message.confirms != 0) {
        mates_[message.confirms - 1U].is_owed = false;
    }
    ++sent_;
    ++sequence_;
    earlier_ = {SentPosition{has_position_, position_, position_at_, is_estimated_}, earlier_[0]};
    has_sent_ = true;
    has_news_ = false;
    sent_at_ = now;
    sent_with_position_ = has_position_;
    sent_position_ = position_;
    sent_steps_ = steps_;
}

// A proposal goes out with the message that follows.
void Team::ReviewSetting(std::uint64_t now) {
    if (is_kept_) {
        return;
    }
    int most = 0;
    for (const Teammate& mate : mates_) {
        most = std::max(most, mate.losses.Lost());
    }
    misses_some_ = most >= RadioChoice::kSome;
    choice_.Review(most, heard_any_at_ != 0 && now - heard_any_at_ < kAlone, now);
}

// The tenth second of each round belongs to whoever shares a route. The one who waits begins only
// after some silence, and a higher number waits longer, so that two don't begin together.
void Team::SendPiece(std::uint64_t now) {
    if (!sender_.IsSending() || tuned_ != kRouteSetting) {
        return;
    }
    const std::uint32_t airtime = AirtimeOf(kRouteSetting, kPieceMessageSize);
    const std::uint64_t phase = slots_.Phase(now);
    const std::uint64_t start = SlotClock::StartOf(kMostMembers + 1, airtime);
    if (phase < start || phase >= start + kLate ||
        (has_sent_piece_ && now - piece_sent_at_ < SlotClock::kCycle / 2) ||
        now - others_pieces_at_ < (kPiecePause + setup_.own) * SlotClock::kCycle) {
        return;
    }
    device_kit::DutyCycle& duty = DutyOf(kRouteSetting);
    RoutePiece piece;
    if (duty.SavedMicros(now) < airtime + kKeptForCalls || !sender_.Get(piece)) {
        return;
    }
    duty.Take(airtime, now);
    has_sent_piece_ = true;
    piece_sent_at_ = now;
    device_kit::Message sealed;
    if (seal_.Seal(setup_.own, piece, sealed) && devices_.radio.Send(sealed)) {
        sender_.Next();
    }
}

bool Team::ShareRoute(SafeStore& route, std::uint8_t to) {
    if (!IsSetUp() || to > setup_.count || to == setup_.own || !sender_.Begin(route, to)) {
        return false;
    }
    // Waits as if someone else had just sent one.
    others_pieces_at_ = std::max(others_pieces_at_, devices_.clock.NowMicros());
    return true;
}

TeamMessage Team::Compose(std::uint64_t now) {
    TeamMessage message;
    message.sequence = sequence_;
    message.round = slots_.Round(now);
    message.agreed = choice_.Agreed();
    message.misses_some = misses_some_;
    for (std::size_t i = 0; i < earlier_.size(); ++i) {
        const SentPosition& sent = earlier_[i];
        const std::uint64_t older = sent.is_known ? SecondsSince(sent.at, position_at_) : 0;
        message.earlier[i] = {sent.is_known && older <= 0xFFFF, sent.position,
                              static_cast<std::uint16_t>(older), sent.is_estimated};
    }
    message.has_position = has_position_;
    message.position = position_;
    message.age = static_cast<std::uint16_t>(
        std::min<std::uint32_t>(SecondsSince(position_at_, now), TeamMessage::kMostAge));
    message.is_estimated = is_estimated_;
    message.radius = radius_;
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
        row.is_estimated = is_estimated_;
        row.radius = radius_;
        row.sos = sos_;
        return row;
    }
    const Teammate& mate = mates_[number - 1U];
    row.was_heard = mate.was_heard;
    row.heard_ago = mate.was_heard ? SecondsSince(mate.heard_at, now) : 0;
    row.sos = mate.sos;
    row.direct = mate.direct;
    row.repaired = mate.repaired;
    row.missing = mate.missing;
    row.has_position = mate.has_position;
    if (mate.has_position) {
        row.position = mate.position;
        row.is_estimated = mate.is_estimated;
        row.radius = mate.radius;
        row.age = mate.age_then + SecondsSince(mate.position_at, now);
        // An own position from before GPS was lost would give a wrong direction.
        row.has_distance = has_position_now_;
    }
    if (row.has_distance) {
        const Spot offset = OffsetMetres(position_, mate.position);
        row.distance = Distance({}, offset);
        row.direction = Direction({}, offset);
    }
    return row;
}

std::size_t Team::Trail(std::uint8_t number,
                        std::array<TrailPoint, kTrailPoints>& points) const {
    if (number < 1 || number > setup_.count) {
        return 0;
    }
    points = mates_[number - 1U].trail;
    return mates_[number - 1U].trail_count;
}

}  // namespace team_tracker
