// src/formats/gdr2_codec.hpp
// C++23 / portable core / GDReplayFormat v2 (.gdr2) binary codec / AetherBot

#pragma once

#include "formats/abm_codec.hpp"
#include "macro/macro_types.hpp"

#include <cstdint>
#include <span>
#include <string>
#include <vector>

namespace aether::formats {

struct ExportOptions {
    bool    expandSubTicksToEffectiveTPS = true;
    bool    includePhysicsFixes = true;
    uint8_t slcVersion = 3; // 2 or 3
};

struct ExportOutput {
    std::vector<uint8_t> bytes;
    std::string          warning;
};

CodecResult<ExportOutput>      encodeGdr2(const aether::MacroData& macro, const ExportOptions& opts = {});
CodecResult<aether::MacroData> decodeGdr2(std::span<const uint8_t> bytes);

} // namespace aether::formats
