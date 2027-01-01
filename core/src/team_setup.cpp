#include "team_tracker/team_setup.hpp"

#include <algorithm>

#include "device_kit/byte_order.hpp"
#include "team_tracker/crc32.hpp"

namespace team_tracker {
namespace {

using device_kit::GetNumber;
using device_kit::PutNumber;
using device_kit::RadioKey;

constexpr std::size_t kKeyId = 2;
constexpr std::size_t kNames = 6;
using Stored = std::array<std::uint8_t, kNames + kMostMembers * sizeof(Name)>;

bool IsNumbered(std::uint8_t own, std::uint8_t count) {
    return count >= 2 && count <= kMostMembers && own >= 1 && own <= count;
}

}  // namespace

bool ReadSetup(const std::uint8_t* data, std::size_t size, TeamSetup& setup, RadioKey& key) {
    setup = {};
    if (size < 2 + key.size() || size > kMostSetupBytes) {
        return false;
    }
    setup.own = data[0];
    std::copy_n(data + 1, key.size(), key.begin());
    setup.count = data[1 + key.size()];
    const bool has_key =
        std::any_of(key.begin(), key.end(), [&key](std::uint8_t byte) { return byte != key[0]; });
    if (!has_key || !IsNumbered(setup.own, setup.count)) {
        return false;
    }
    std::size_t at = 2 + key.size();
    for (std::size_t i = 0; i < setup.count; ++i) {
        const std::size_t length = at < size ? data[at] : 0;
        ++at;
        if (length == 0 || length > kMostNameBytes || length > size - at) {
            return false;
        }
        for (std::size_t j = 0; j < length; ++j) {
            if (data[at + j] < 0x20 || data[at + j] == 0x7F) {
                return false;  // nothing that a screen could show
            }
            setup.names[i][j] = static_cast<char>(data[at + j]);
        }
        at += length;
    }
    return at == size;
}

bool StoreSetup(SafeStore& store, const TeamSetup& setup, std::uint32_t key_id) {
    Stored bytes{setup.own, setup.count};
    PutNumber(bytes, kKeyId, key_id);
    for (std::size_t i = 0; i < setup.names.size(); ++i) {
        std::transform(setup.names[i].begin(), setup.names[i].end(),
                       bytes.begin() + static_cast<std::ptrdiff_t>(kNames + i * sizeof(Name)),
                       [](char letter) { return static_cast<std::uint8_t>(letter); });
    }
    using Status = SafeStore::Status;
    return store.Begin(bytes.size(), Crc32(bytes.data(), bytes.size())) == Status::kOk &&
           store.Add(bytes.data(), bytes.size()) == Status::kOk && store.Check() == Status::kOk &&
           store.Commit() == Status::kOk;
}

bool LoadSetup(SafeStore& store, std::uint32_t key_id, TeamSetup& setup) {
    setup = {};
    Stored bytes{};
    if (store.Mount() != SafeStore::Status::kOk ||
        store.Read(0, bytes.data(), bytes.size()) != bytes.size() ||
        GetNumber<std::uint32_t>(bytes, kKeyId) != key_id || !IsNumbered(bytes[0], bytes[1])) {
        return false;
    }
    setup.own = bytes[0];
    setup.count = bytes[1];
    for (std::size_t i = 0; i < setup.names.size(); ++i) {
        for (std::size_t j = 0; j < kMostNameBytes; ++j) {
            setup.names[i][j] = static_cast<char>(bytes[kNames + i * sizeof(Name) + j]);
        }
    }
    return true;
}

}  // namespace team_tracker
