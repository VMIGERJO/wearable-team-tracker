#include "team_tracker/exchange.hpp"

namespace team_tracker {
namespace {

using device_kit::Digest;
using device_kit::HashLog;
using device_kit::LogStatus;
using device_kit::SlotBytes;

constexpr std::uint8_t kReply = 0x80;     // added to the code of the question
constexpr std::uint8_t kRefused = 0xFF;
constexpr std::size_t kHeader = 2;        // code and number
constexpr std::uint8_t kHasEnded = 1;
constexpr std::uint8_t kClockWasSet = 2;
constexpr unsigned kWasHeard = 1;
constexpr unsigned kHasPosition = 2;
constexpr unsigned kIsEstimated = 4;

std::uint16_t WalkOf(const SlotBytes& slot) {
    return static_cast<std::uint16_t>(slot[30] | slot[31] << 8U);
}

Refusal RefusalOf(RecordStatus status) {
    return status == RecordStatus::kRefused ? Refusal::kChanged : Refusal::kStorage;
}

Refusal RefusalOf(SafeStore::Status status) {
    switch (status) {
        case SafeStore::Status::kTooLong:
            return Refusal::kTooLong;
        case SafeStore::Status::kDamaged:
            return Refusal::kDamaged;
        default:
            return Refusal::kStorage;
    }
}

class StoredText : public TextSource {
public:
    StoredText(SafeStore& store, bool is_new) : store_(store), is_new_(is_new) {}
    std::size_t Read(std::size_t offset, char* text, std::size_t most) override {
        // Bytes and characters are the same here.
        auto* const bytes = reinterpret_cast<std::uint8_t*>(text);
        return is_new_ ? store_.ReadNew(offset, bytes, most) : store_.Read(offset, bytes, most);
    }

private:
    SafeStore& store_;
    bool is_new_;
};

struct WalkEntry {
    std::uint16_t walk = 0;
    std::uint8_t flags = 0;
    std::uint32_t first = 0;  // slot
    std::uint32_t end = 0;    // the slot after the last
    std::uint32_t time = 0;
    std::uint32_t slots = 0;  // that are whole
};

}  // namespace

struct Exchange::Question {
    std::uint8_t code = 0;
    const std::uint8_t* data = nullptr;  // behind the header
    std::size_t size = 0;

    std::uint32_t Number(std::size_t at) const {
        return static_cast<std::uint32_t>(data[at]) | static_cast<std::uint32_t>(data[at + 1]) << 8U |
               static_cast<std::uint32_t>(data[at + 2]) << 16U |
               static_cast<std::uint32_t>(data[at + 3]) << 24U;
    }
};

RouteStatus Exchange::Boot() {
    if (routes_.Mount() != SafeStore::Status::kOk || !routes_.HasData()) {
        return RouteStatus::kNotReadable;
    }
    return LoadStored();
}

RouteStatus Exchange::LoadStored() {
    StoredText text(routes_, false);
    return guide_.Load(text);
}

void Exchange::Poll(std::uint32_t now) {
    std::array<std::uint8_t, 64> received{};
    std::size_t count = 0;
    do {
        count = link_.Read(received.data(), received.size());
        for (std::size_t i = 0; i < count; ++i) {
            if (reader_.Add(received[i]) && reader_.Size() >= kHeader) {
                last_message_ = now;
                Answer();
            }
        }
    } while (count > 0);
    if (now - last_message_ >= kQuiet) {
        tracker_.StartWalk();  // does nothing during a walk
    }
}

// The reply carries the number of the question. A computer that stopped waiting for a reply can
// tell it from the reply to its next question.
void Exchange::Answer() {
    const std::uint8_t* const message = reader_.Message();
    const Question question{message[0], message + kHeader, reader_.Size() - kHeader};
    reply_.Clear();
    reply_.Put(static_cast<std::uint8_t>(question.code | kReply));
    reply_.Put(message[1]);
    Refusal refusal = Refusal::kUnknown;
    if (!Fill(question, refusal)) {
        reply_.Clear();
        reply_.Put(kRefused);
        reply_.Put(message[1]);
        reply_.Put(static_cast<std::uint8_t>(refusal));
    }
    SendFrame(link_, reply_.Data(), reply_.Size());
}

bool Exchange::Fill(const Question& question, Refusal& refusal) {
    const auto has = [&question](Ask code, std::size_t size) {
        return question.code == static_cast<std::uint8_t>(code) && question.size == size;
    };
    if (has(Ask::kHello, 0)) {
        Hello();
        return true;
    }
    if (has(Ask::kWalks, 4)) {
        refusal = Refusal::kStorage;
        return Walks(question.Number(0));
    }
    if (has(Ask::kSlots, 8)) {
        refusal = Refusal::kStorage;
        return Slots(question.Number(0), question.Number(4));
    }
    if (has(Ask::kBeginRoute, 8)) {
        return BeginRoute(question.Number(0), question.Number(4), refusal);
    }
    if (question.code == static_cast<std::uint8_t>(Ask::kRoutePart) && question.size > 4) {
        return RoutePart(question.Number(0), question.data + 4, question.size - 4, refusal);
    }
    if (has(Ask::kEndWalk, 4)) {
        if (tracker_.Recorder().IsRecording() &&
            question.Number(0) != tracker_.Recorder().Walk()) {
            refusal = Refusal::kChanged;
            return false;
        }
        const RecordStatus status = tracker_.EndWalk();
        refusal = RefusalOf(status);
        return status == RecordStatus::kOk;
    }
    if (has(Ask::kEraseWalks, 8) && question.Number(4) <= 0xFFFF) {
        const RecordStatus status = tracker_.EraseWalks(
            question.Number(0), static_cast<std::uint16_t>(question.Number(4)));
        cursor_ = tracker_.Recorder().Log().Begin();
        refusal = RefusalOf(status);
        return status == RecordStatus::kOk;
    }
    if (team_ != nullptr && question.code == static_cast<std::uint8_t>(Ask::kSetUpTeam)) {
        return SetUpTeam(question, refusal);
    }
    if (team_ != nullptr && has(Ask::kTeam, 0)) {
        ShowTeam();
        return true;
    }
    return false;
}

bool Exchange::SetUpTeam(const Question& question, Refusal& refusal) {
    const Team::SetupStatus status = team_->SetUp(question.data, question.size);
    refusal = status == Team::SetupStatus::kNotReadable ? Refusal::kNoTeam : Refusal::kStorage;
    return status == Team::SetupStatus::kOk;
}

// The key never leaves the device.
void Exchange::ShowTeam() {
    reply_.Put(team_->Own());
    reply_.Put(team_->Count());
    reply_.Put(team_->ConfirmedBy());
    reply_.Put(static_cast<std::uint8_t>(team_->Time()));
    for (std::uint8_t number = 1; number <= team_->Count(); ++number) {
        const TeamRow row = team_->Row(number);
        reply_.Put(static_cast<std::uint8_t>((row.was_heard ? kWasHeard : 0U) |
                                             (row.has_position ? kHasPosition : 0U) |
                                             (row.is_estimated ? kIsEstimated : 0U)));
        reply_.Put(static_cast<std::uint8_t>(row.sos));
        reply_.Put(row.heard_ago);
        reply_.Put(row.age);
        reply_.Put(static_cast<std::uint32_t>(row.position.latitude));
        reply_.Put(static_cast<std::uint32_t>(row.position.longitude));
        reply_.Put(row.radius);
        std::uint8_t length = 0;
        while (row.name[length] != '\0') {
            ++length;
        }
        reply_.Put(length);
        for (std::uint8_t i = 0; i < length; ++i) {
            reply_.Put(static_cast<std::uint8_t>(row.name[i]));
        }
    }
}

void Exchange::Hello() {
    const HashLog& log = tracker_.Recorder().Log();
    reply_.Put(kVersion);
    reply_.Put(static_cast<std::uint8_t>(tracker_.Recorder().IsRecording()));
    reply_.Put(tracker_.Recorder().Walk());
    reply_.Put(device_id_);
    reply_.Put(static_cast<std::uint32_t>(tracker_.UsedSlots()));
    reply_.Put(static_cast<std::uint32_t>(log.CapacitySlots()));
    reply_.Put(static_cast<std::uint32_t>(routes_.Size()));
    reply_.Put(routes_.HasData() ? routes_.Crc() : 0U);
    reply_.Put(static_cast<std::uint32_t>(routes_.MostBytes()));
}

// Puts the cursor just before the first whole slot from this number on.
bool Exchange::MoveTo(std::uint32_t slot) {
    HashLog& log = tracker_.Recorder().Log();
    if (cursor_.next_slot > slot) {
        cursor_ = log.Begin();
    }
    while (cursor_.next_slot < slot) {
        HashLog::Cursor next = cursor_;
        SlotBytes bytes;
        Digest previous;
        bool found = false;
        if (log.ReadNext(next, bytes, previous, found) != LogStatus::kOk) {
            return false;
        }
        if (!found || next.next_slot > slot) {
            return true;
        }
        cursor_ = next;
    }
    return true;
}

// Every slot holds the number of its walk, so a walk also shows when its start was damaged.
bool Exchange::Walks(std::uint32_t from) {
    if (!MoveTo(from)) {
        return false;
    }
    HashLog::Cursor cursor = cursor_;
    std::uint32_t count = 0;
    bool found = false;
    WalkEntry entry;
    const auto put = [this, &entry, &count] {
        reply_.Put(entry.walk);
        reply_.Put(entry.flags);
        reply_.Put(std::uint8_t{0});
        reply_.Put(entry.first);
        reply_.Put(entry.end);
        reply_.Put(entry.time);
        reply_.Put(entry.slots);
        ++count;
    };
    const std::size_t next_at = reply_.Size();
    reply_.Put(std::uint32_t{0});
    while (true) {
        SlotBytes slot;
        Digest previous;
        if (tracker_.Recorder().Log().ReadNext(cursor, slot, previous, found) != LogStatus::kOk) {
            return false;
        }
        if (entry.slots > 0 && (!found || WalkOf(slot) != entry.walk)) {
            put();
            entry = {};
        }
        if (!found || count == kWalksPerReply) {
            break;
        }
        const SlotKind kind = KindOf(slot);
        const bool is_mark = kind == SlotKind::kMark;
        if (entry.slots == 0) {
            entry.walk = WalkOf(slot);
            entry.first = static_cast<std::uint32_t>(cursor.next_slot - 1);
            entry.time = is_mark                   ? DecodeMark(slot).time
                         : kind == SlotKind::kPart ? DecodePart(slot).time
                                                   : DecodeSaved(slot).time;
            const bool was_set = is_mark                   ? DecodeMark(slot).clock_was_set
                                 : kind == SlotKind::kPart ? DecodePart(slot).clock_was_set
                                                           : DecodeSaved(slot).clock_was_set;
            entry.flags = was_set ? kClockWasSet : std::uint8_t{0};
        }
        if (is_mark && !DecodeMark(slot).is_start) {
            entry.flags = static_cast<std::uint8_t>(entry.flags | kHasEnded);
        }
        entry.end = static_cast<std::uint32_t>(cursor.next_slot);
        ++entry.slots;
    }
    // The place to ask for next, or 0 when this was the last. The slot just read starts a walk.
    reply_.PutAt(next_at, found ? static_cast<std::uint32_t>(cursor.next_slot - 1) : 0U);
    return true;
}

bool Exchange::Slots(std::uint32_t from, std::uint32_t to) {
    if (!MoveTo(from)) {
        return false;
    }
    const std::size_t next_at = reply_.Size();
    reply_.Put(from);
    for (std::size_t count = 0; count < kSlotsPerReply; ++count) {
        HashLog::Cursor next = cursor_;
        SlotBytes slot;
        Digest previous;
        bool found = false;
        if (tracker_.Recorder().Log().ReadNext(next, slot, previous, found) != LogStatus::kOk) {
            return false;
        }
        if (!found || next.next_slot > to) {
            reply_.PutAt(next_at, to);
            break;
        }
        cursor_ = next;
        reply_.PutAt(next_at, static_cast<std::uint32_t>(next.next_slot));
        for (std::size_t i = 0; i < device_kit::kHashOffset; ++i) {
            reply_.Put(slot[i]);
        }
    }
    return true;
}

// Replies with how much is already here, so that a transfer that was cut off goes on there.
bool Exchange::BeginRoute(std::uint32_t size, std::uint32_t crc, Refusal& refusal) {
    const bool is_stored = routes_.HasData() && routes_.Size() == size && routes_.Crc() == crc;
    if (!is_stored && !(routes_.IsReceiving() && routes_.IsNew(size, crc))) {
        const SafeStore::Status status = routes_.Begin(size, crc);
        if (status != SafeStore::Status::kOk) {
            refusal = RefusalOf(status);
            return false;
        }
    }
    reply_.Put(is_stored ? size : static_cast<std::uint32_t>(routes_.Received()));
    return true;
}

// A part that does not follow on what is here is left out. The reply tells what should come.
bool Exchange::RoutePart(std::uint32_t offset, const std::uint8_t* data, std::size_t size,
                         Refusal& refusal) {
    if (!routes_.IsReceiving()) {
        // The last part came twice, because its reply was lost.
        const bool is_stored = routes_.HasData() && offset + size == routes_.Size();
        refusal = Refusal::kDamaged;
        reply_.Put(static_cast<std::uint32_t>(routes_.Size()));
        return is_stored;
    }
    if (offset == routes_.Received()) {
        const SafeStore::Status status = routes_.Add(data, size);
        if (status != SafeStore::Status::kOk) {
            refusal = RefusalOf(status);
            return false;
        }
    }
    reply_.Put(static_cast<std::uint32_t>(routes_.Received()));
    return !routes_.IsNewComplete() || FinishRoute(refusal);
}

bool Exchange::TakeOffer(const RouteReceiver& offer) {
    if (!offer.IsComplete() ||
        routes_.Begin(offer.Size(), offer.Crc()) != SafeStore::Status::kOk) {
        return false;
    }
    std::array<std::uint8_t, 64> bytes{};
    std::size_t count = 0;
    while ((count = offer.Read(routes_.Received(), bytes.data(), bytes.size())) > 0) {
        if (routes_.Add(bytes.data(), count) != SafeStore::Status::kOk) {
            return false;
        }
    }
    Refusal refusal = Refusal::kDamaged;
    return routes_.IsNewComplete() && FinishRoute(refusal);
}

// The new route replaces the stored one only when it can be read.
bool Exchange::FinishRoute(Refusal& refusal) {
    SafeStore::Status status = routes_.Check();
    if (status == SafeStore::Status::kOk) {
        StoredText text(routes_, true);
        if (guide_.Load(text) == RouteStatus::kOk) {
            status = routes_.Commit();
        } else {
            routes_.Abandon();
            LoadStored();
            refusal = Refusal::kNoRoute;
            return false;
        }
    }
    if (status != SafeStore::Status::kOk) {
        routes_.Abandon();
        refusal = RefusalOf(status);
        return false;
    }
    return true;
}

}  // namespace team_tracker
