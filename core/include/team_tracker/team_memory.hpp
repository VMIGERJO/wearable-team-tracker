#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

#include "device_kit/flash_device.hpp"
#include "device_kit/radio_keys.hpp"

namespace team_tracker {

// This device and eight teammates.
inline constexpr std::uint8_t kMostMembers = 9;

// What the team code must still know after a power cut: the number of the last message of each
// teammate, and the own call for help (TT-02, TT-04). Without the numbers, a message that was
// recorded earlier and sent again after a restart would count as new.
//
// Each change adds a record of 16 bytes to one of two sectors. When that is full, the other one
// gets the newest values, and its header last. Twelve hours with eight teammates take about 35
// erases, and a flash chip can do 100,000.
class TeamMemory {
public:
    // The flash must outlive this. It has two sectors.
    explicit TeamMemory(device_kit::FlashDevice& flash) : flash_(flash) {}

    // Call after every start and every new key. What belongs to another key is forgotten, because
    // the numbers may begin again with a new one. Returns false if the flash fails.
    bool Load(std::uint32_t key_id);

    bool IsNew(std::uint8_t sender, const device_kit::MessageNumber& number) const {
        return heard_[sender - 1U] < number;
    }
    // Both return true once the value is safe in flash. It counts from then on in any case.
    bool Heard(std::uint8_t sender, const device_kit::MessageNumber& number);
    bool StoreSos(std::uint8_t state, std::uint16_t id);

    std::uint8_t Sos() const { return static_cast<std::uint8_t>(sos_.session); }
    std::uint16_t SosId() const { return static_cast<std::uint16_t>(sos_.counter); }

private:
    static constexpr std::size_t kRecordSize = 16;
    static constexpr std::size_t kRecords = device_kit::kSectorSize / kRecordSize;
    using Record = std::array<std::uint8_t, kRecordSize>;

    bool LoadSector(std::size_t sector);
    bool Add(std::uint8_t subject, const device_kit::MessageNumber& value);
    bool MoveToOther();
    bool Write(std::size_t sector, std::size_t record, const Record& bytes);

    device_kit::FlashDevice& flash_;
    std::uint32_t key_id_ = 0;
    std::uint32_t order_ = 0;       // of the newest sector, whatever its key
    std::size_t sector_ = 1;        // in use
    std::size_t next_ = kRecords;   // the first free record. Full means: take the other sector
    std::array<device_kit::MessageNumber, kMostMembers> heard_{};
    device_kit::MessageNumber sos_;  // the state and the id
};

}  // namespace team_tracker
