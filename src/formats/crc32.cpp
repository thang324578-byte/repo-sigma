// src/formats/crc32.cpp
// C++23 / portable core / IEEE 802.3 CRC32 checksum / AetherBot

#include "formats/crc32.hpp"

#include <array>

namespace aether::formats {

namespace {
constexpr std::array<uint32_t, 256> makeCrcTable() noexcept {
    std::array<uint32_t, 256> table{};
    for (uint32_t i = 0; i < 256; ++i) {
        uint32_t c = i;
        for (int b = 0; b < 8; ++b) {
            c = (c & 1u) ? (0xEDB88320u ^ (c >> 1u)) : (c >> 1u);
        }
        table[i] = c;
    }
    return table;
}

constexpr auto kCrcTable = makeCrcTable();
} // namespace

uint32_t computeCrc32(std::span<const uint8_t> data) noexcept {
    uint32_t crc = 0xFFFFFFFFu;
    for (uint8_t b : data) {
        crc = kCrcTable[(crc ^ b) & 0xFFu] ^ (crc >> 8u);
    }
    return crc ^ 0xFFFFFFFFu;
}

} // namespace aether::formats
