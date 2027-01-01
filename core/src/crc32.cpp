#include "team_tracker/crc32.hpp"

#include <array>

namespace team_tracker {

// Four bits at a time. That needs a table of 64 bytes instead of 1 kB.
std::uint32_t Crc32(const std::uint8_t* data, std::size_t size, std::uint32_t before) {
    constexpr std::array<std::uint32_t, 16> kTable{
        0x00000000, 0x1DB71064, 0x3B6E20C8, 0x26D930AC, 0x76DC4190, 0x6B6B51F4,
        0x4DB26158, 0x5005713C, 0xEDB88320, 0xF00F9344, 0xD6D6A3E8, 0xCB61B38C,
        0x9B64C2B0, 0x86D3D2D4, 0xA00AE278, 0xBDBDF21C};
    std::uint32_t crc = ~before;
    for (std::size_t i = 0; i < size; ++i) {
        crc ^= data[i];
        crc = (crc >> 4U) ^ kTable[crc & 0xFU];
        crc = (crc >> 4U) ^ kTable[crc & 0xFU];
    }
    return ~crc;
}

}  // namespace team_tracker
