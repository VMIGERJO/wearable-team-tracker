#pragma once

#include <cstddef>
#include <cstdint>

namespace team_tracker {

// The checksum of zip files and Ethernet. It finds accidental damage and is no protection against
// someone who changes data on purpose. Give it the result of the part before to go on.
std::uint32_t Crc32(const std::uint8_t* data, std::size_t size, std::uint32_t before = 0);

}  // namespace team_tracker
