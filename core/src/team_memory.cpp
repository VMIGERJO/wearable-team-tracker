#include "team_tracker/team_memory.hpp"

#include <algorithm>

#include "device_kit/byte_order.hpp"
#include "team_tracker/crc32.hpp"

namespace team_tracker {
namespace {

using device_kit::GetNumber;
using device_kit::MessageNumber;
using device_kit::PutNumber;

// A record: what it is about, a marker, the session, the counter and the CRC-32 of these. The
// header of a sector has the same shape, with the order and the key.
constexpr std::uint8_t kMarker = 0x6D;
constexpr std::uint8_t kAboutSos = 0;  // 1 to 9 are the teammates
constexpr std::uint8_t kAboutSector = 0x80;
constexpr std::size_t kSession = 4;
constexpr std::size_t kCounter = 8;
constexpr std::size_t kCrc = 12;

std::array<std::uint8_t, 16> RecordOf(std::uint8_t subject, const MessageNumber& value) {
    std::array<std::uint8_t, 16> bytes{subject, kMarker};
    PutNumber(bytes, kSession, value.session);
    PutNumber(bytes, kCounter, value.counter);
    PutNumber(bytes, kCrc, Crc32(bytes.data(), kCrc));
    return bytes;
}

bool IsWhole(const std::array<std::uint8_t, 16>& bytes) {
    return bytes[1] == kMarker && GetNumber<std::uint32_t>(bytes, kCrc) == Crc32(bytes.data(), kCrc);
}

}  // namespace

bool TeamMemory::Load(std::uint32_t key_id) {
    key_id_ = key_id;
    order_ = 0;
    sector_ = 1;
    next_ = kRecords;
    heard_ = {};
    sos_ = {};
    std::array<std::uint32_t, 2> orders{};
    std::array<bool, 2> is_ours{};
    for (std::size_t sector = 0; sector < 2; ++sector) {
        Record header{};
        if (!flash_.Read(sector * device_kit::kSectorSize, header.data(), header.size())) {
            return false;
        }
        if (IsWhole(header) && header[0] == kAboutSector) {
            orders[sector] = GetNumber<std::uint32_t>(header, kSession);
            is_ours[sector] = GetNumber<std::uint32_t>(header, kCounter) == key_id;
        }
    }
    sector_ = orders[1] > orders[0] ? 1 : 0;
    order_ = orders[sector_];
    return !is_ours[sector_] || LoadSector(sector_);
}

bool TeamMemory::LoadSector(std::size_t sector) {
    std::size_t end = 1;
    for (std::size_t record = 1; record < kRecords; ++record) {
        Record bytes{};
        if (!flash_.Read(sector * device_kit::kSectorSize + record * kRecordSize, bytes.data(),
                         bytes.size())) {
            return false;
        }
        if (std::all_of(bytes.begin(), bytes.end(), [](std::uint8_t b) { return b == 0xFF; })) {
            continue;
        }
        end = record + 1;
        if (!IsWhole(bytes)) {
            continue;  // cut off by a power cut, before the message was used
        }
        const MessageNumber value{GetNumber<std::uint32_t>(bytes, kSession),
                                  GetNumber<std::uint32_t>(bytes, kCounter)};
        if (bytes[0] == kAboutSos) {
            sos_ = value;
        } else if (bytes[0] <= kMostMembers) {
            heard_[bytes[0] - 1U] = value;
        }
    }
    next_ = end;
    return true;
}

bool TeamMemory::Heard(std::uint8_t sender, const MessageNumber& number) {
    heard_[sender - 1U] = number;
    return Add(sender, number);
}

bool TeamMemory::StoreSos(std::uint8_t state, std::uint16_t id) {
    sos_ = {state, id};
    return Add(kAboutSos, sos_);
}

bool TeamMemory::Add(std::uint8_t subject, const MessageNumber& value) {
    if (next_ == kRecords) {
        return MoveToOther();  // which has this value already
    }
    return Write(sector_, next_++, RecordOf(subject, value));
}

bool TeamMemory::MoveToOther() {
    const std::size_t other = 1 - sector_;
    if (!flash_.EraseSector(other * device_kit::kSectorSize)) {
        return false;
    }
    bool is_written = Write(other, 1, RecordOf(kAboutSos, sos_));
    for (std::uint8_t sender = 1; sender <= kMostMembers; ++sender) {
        is_written =
            is_written && Write(other, sender + 1U, RecordOf(sender, heard_[sender - 1U]));
    }
    // Only now does it replace the old one.
    if (!is_written || !Write(other, 0, RecordOf(kAboutSector, {order_ + 1, key_id_}))) {
        return false;
    }
    ++order_;
    sector_ = other;
    next_ = kMostMembers + 2U;
    return true;
}

bool TeamMemory::Write(std::size_t sector, std::size_t record, const Record& bytes) {
    const std::size_t at = sector * device_kit::kSectorSize + record * kRecordSize;
    Record stored{};
    return flash_.Write(at, bytes.data(), bytes.size()) &&
           flash_.Read(at, stored.data(), stored.size()) && stored == bytes;
}

}  // namespace team_tracker
