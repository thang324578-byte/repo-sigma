// src/formats/crc32.hpp
// C++23 / portable core / IEEE 802.3 CRC32 checksum / AetherBot

#pragma once

#include <cstdint>
#include <span>

namespace aether::formats {

uint32_t computeCrc32(std::span<const uint8_t> data) noexcept;

} // namespace aether::formats
