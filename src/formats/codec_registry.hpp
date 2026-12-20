// src/formats/codec_registry.hpp
// C++23 / portable core / Format registry handling asp::fs dotless extensions / AetherBot

#pragma once

#include "formats/abm_codec.hpp"
#include "formats/gdr2_codec.hpp"
#include "formats/slc_codec.hpp"

#include <optional>
#include <span>
#include <string_view>

namespace aether::formats {

enum class MacroFormat : uint8_t {
    Abm = 0,
    Gdr2 = 1,
    Slc = 2,
};

std::optional<MacroFormat>     formatFromExtension(std::string_view extNoDot) noexcept;
const char*                    extensionForFormat(MacroFormat fmt) noexcept;
CodecResult<ExportOutput>      encodeByFormat(MacroFormat fmt, const aether::MacroData& macro, const ExportOptions& opts = {});
CodecResult<aether::MacroData> decodeByFormat(MacroFormat fmt, std::span<const uint8_t> bytes);

} // namespace aether::formats
