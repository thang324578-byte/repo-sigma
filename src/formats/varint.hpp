// src/formats/varint.hpp
// C++23 / portable core / unsigned LEB128 varint encoder & bounds-checked decoder / AetherBot

#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace aether::formats {

inline void writeVarint64(std::vector<uint8_t>& out, uint64_t value) {
    while (value >= 0x80u) {
        out.push_back(static_cast<uint8_t>((value & 0x7Fu) | 0x80u));
        value >>= 7u;
    }
    out.push_back(static_cast<uint8_t>(value));
}

inline void writeVarint32(std::vector<uint8_t>& out, uint32_t value) {
    writeVarint64(out, static_cast<uint64_t>(value));
}

inline bool readVarint64(std::span<const uint8_t> data, size_t& offset, uint64_t& out) noexcept {
    uint64_t result = 0;
    unsigned shift = 0;
    for (int i = 0; i < 10; ++i) {
        if (offset >= data.size()) return false;
        uint8_t byte = data[offset++];
        if (i == 9 && (byte > 1u)) return false; // overflow past 64 bits
        result |= static_cast<uint64_t>(byte & 0x7Fu) << shift;
        if ((byte & 0x80u) == 0u) {
            out = result;
            return true;
        }
        shift += 7u;
    }
    return false;
}

inline bool readVarint32(std::span<const uint8_t> data, size_t& offset, uint32_t& out) noexcept {
    uint64_t tmp = 0;
    if (!readVarint64(data, offset, tmp) || tmp > UINT32_MAX) return false;
    out = static_cast<uint32_t>(tmp);
    return true;
}

} // namespace aether::formats
