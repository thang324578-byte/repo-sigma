// src/formats/slc_codec.hpp
// C++23 / portable core / Silicate (.slc v2 & v3) binary macro codec / AetherBot

#pragma once

#include "formats/gdr2_codec.hpp"
#include "macro/macro_types.hpp"

#include <cstdint>
#include <span>

namespace aether::formats {

CodecResult<ExportOutput>      encodeSlc(const aether::MacroData& macro, const ExportOptions& opts = {});
CodecResult<aether::MacroData> decodeSlc(std::span<const uint8_t> bytes);

} // namespace aether::formats
