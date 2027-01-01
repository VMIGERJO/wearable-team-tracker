#include "team_tracker/safe_store.hpp"

#include <algorithm>

#include "device_kit/byte_order.hpp"
#include "team_tracker/crc32.hpp"

namespace team_tracker {
namespace {

using device_kit::GetNumber;
using device_kit::PutNumber;

constexpr std::uint32_t kMarker = 0x3153547A;
constexpr std::size_t kNumber = 4;
constexpr std::size_t kSize = 8;
constexpr std::size_t kDataCrc = 12;
constexpr std::size_t kHeaderCrc = 16;

}  // namespace

bool SafeStore::ReadHeader(std::size_t half, Half& found) {
    found = {};
    std::array<std::uint8_t, kHeaderSize> header{};
    if (!flash_.Read(StartOf(half), header.data(), header.size())) {
        return false;
    }
    if (GetNumber<std::uint32_t>(header, 0) == kMarker &&
        GetNumber<std::uint32_t>(header, kHeaderCrc) == Crc32(header.data(), kHeaderCrc) &&
        GetNumber<std::uint32_t>(header, kSize) <= MostBytes()) {
        found.number = GetNumber<std::uint32_t>(header, kNumber);
        found.size = GetNumber<std::uint32_t>(header, kSize);
        found.crc = GetNumber<std::uint32_t>(header, kDataCrc);
    }
    return true;
}

bool SafeStore::IsWhole(std::size_t half, const Half& header, bool& whole) {
    std::array<std::uint8_t, 64> part{};
    std::uint32_t crc = 0;
    for (std::size_t offset = 0; offset < header.size;) {
        const std::size_t count = ReadFrom(half, header.size, offset, part.data(), part.size());
        if (count == 0) {
            return false;
        }
        crc = Crc32(part.data(), count, crc);
        offset += count;
    }
    whole = header.size > 0 && crc == header.crc;
    return true;
}

SafeStore::Status SafeStore::Mount() {
    Abandon();
    current_ = {};
    in_use_ = 1;
    for (std::size_t half = 0; half < 2; ++half) {
        Half found;
        bool whole = false;
        if (!ReadHeader(half, found) || !IsWhole(half, found, whole)) {
            return Status::kFlashError;
        }
        if (whole && (!HasData() || found.number > current_.number)) {
            current_ = found;
            in_use_ = half;
        }
    }
    return Status::kOk;
}

std::size_t SafeStore::ReadFrom(std::size_t half, std::size_t size, std::size_t offset,
                                std::uint8_t* data, std::size_t most) {
    const std::size_t count = offset < size ? std::min(most, size - offset) : 0;
    const std::size_t start = StartOf(half) + kHeaderSize + offset;
    return count > 0 && flash_.Read(start, data, count) ? count : 0;
}

std::size_t SafeStore::Read(std::size_t offset, std::uint8_t* data, std::size_t most) {
    return ReadFrom(in_use_, current_.size, offset, data, most);
}

std::size_t SafeStore::ReadNew(std::size_t offset, std::uint8_t* data, std::size_t most) {
    return ReadFrom(1 - in_use_, new_.size, offset, data, most);
}

SafeStore::Status SafeStore::Begin(std::size_t size, std::uint32_t crc) {
    Abandon();
    if (size == 0 || size > MostBytes()) {
        return Status::kTooLong;
    }
    const std::size_t start = StartOf(1 - in_use_);
    for (std::size_t at = 0; at < kHeaderSize + size; at += device_kit::kSectorSize) {
        if (!flash_.EraseSector(start + at)) {
            return Status::kFlashError;
        }
    }
    new_ = {size, crc, current_.number + 1};
    return Status::kOk;
}

SafeStore::Status SafeStore::Add(const std::uint8_t* data, std::size_t size) {
    if (size > new_.size - received_) {
        return Status::kTooLong;
    }
    for (std::size_t i = 0; i < size; ++i) {
        block_[received_ % kBlock] = data[i];
        ++received_;
        if (received_ % kBlock == 0 || received_ == new_.size) {
            if (const Status status = WriteBlock(); status != Status::kOk) {
                Abandon();
                return status;
            }
        }
    }
    return Status::kOk;
}

// Blocks are written whole, so the last one is filled up with what empty flash holds.
SafeStore::Status SafeStore::WriteBlock() {
    const std::size_t at = (received_ - 1) / kBlock * kBlock;
    const bool ok =
        flash_.Write(StartOf(1 - in_use_) + kHeaderSize + at, block_.data(), block_.size());
    block_.fill(0xFF);
    return ok ? Status::kOk : Status::kFlashError;
}

SafeStore::Status SafeStore::Check() {
    bool whole = false;
    if (received_ == new_.size && !IsWhole(1 - in_use_, new_, whole)) {
        return Status::kFlashError;
    }
    return whole ? Status::kOk : Status::kDamaged;
}

SafeStore::Status SafeStore::Commit() {
    std::array<std::uint8_t, kHeaderSize> header{};
    PutNumber(header, 0, kMarker);
    PutNumber(header, kNumber, new_.number);
    PutNumber(header, kSize, static_cast<std::uint32_t>(new_.size));
    PutNumber(header, kDataCrc, new_.crc);
    PutNumber(header, kHeaderCrc, Crc32(header.data(), kHeaderCrc));
    const std::size_t half = 1 - in_use_;
    Half stored;
    if (!flash_.Write(StartOf(half), header.data(), header.size()) || !ReadHeader(half, stored) ||
        stored.number != new_.number || stored.size != new_.size || stored.crc != new_.crc) {
        Abandon();
        return Status::kFlashError;
    }
    in_use_ = half;
    current_ = new_;
    Abandon();
    return Status::kOk;
}

void SafeStore::Abandon() {
    new_ = {};
    received_ = 0;
    block_.fill(0xFF);
}

}  // namespace team_tracker
