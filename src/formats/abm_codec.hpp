// src/formats/abm_codec.hpp
// C++23 / portable core / Native .abm v1 binary macro codec / AetherBot

#pragma once

#include "macro/macro_types.hpp"

#include <cstdint>
#include <expected>
#include <span>
#include <string>
#include <vector>

namespace aether::formats {

template <typename T>
using CodecResult = std::expected<T, std::string>;

CodecResult<std::vector<uint8_t>> encodeAbm(const aether::MacroData& macro);
CodecResult<aether::MacroData>    decodeAbm(std::span<const uint8_t> bytes);

} // namespace aether::formats
