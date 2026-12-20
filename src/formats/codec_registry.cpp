// src/formats/codec_registry.cpp
// C++23 / portable core / Format registry handling asp::fs dotless extensions / AetherBot

#include "formats/codec_registry.hpp"

#include <string>

namespace aether::formats {

std::optional<MacroFormat> formatFromExtension(std::string_view extNoDot) noexcept {
    if (!extNoDot.empty() && extNoDot.front() == '.') {
        extNoDot.remove_prefix(1);
    }
    if (extNoDot.empty() || extNoDot.size() > 8) return std::nullopt;

    char lower[8];
    for (size_t i = 0; i < extNoDot.size(); ++i) {
        char c = extNoDot[i];
        lower[i] = (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c;
    }
    std::string_view sv(lower, extNoDot.size());
    if (sv == "abm")  return MacroFormat::Abm;
    if (sv == "gdr2") return MacroFormat::Gdr2;
    if (sv == "slc")  return MacroFormat::Slc;
    return std::nullopt;
}

const char* extensionForFormat(MacroFormat fmt) noexcept {
    switch (fmt) {
        case MacroFormat::Abm:  return "abm";
        case MacroFormat::Gdr2: return "gdr2";
        case MacroFormat::Slc:  return "slc";
    }
    return "abm";
}

CodecResult<ExportOutput> encodeByFormat(MacroFormat fmt, const MacroData& macro, const ExportOptions& opts) {
    switch (fmt) {
        case MacroFormat::Abm: {
            auto bytes = encodeAbm(macro);
            if (!bytes) return std::unexpected(bytes.error());
            return ExportOutput{std::move(*bytes), {}};
        }
        case MacroFormat::Gdr2:
            return encodeGdr2(macro, opts);
        case MacroFormat::Slc:
            return encodeSlc(macro, opts);
    }
    return std::unexpected("unknown macro format");
}

CodecResult<MacroData> decodeByFormat(MacroFormat fmt, std::span<const uint8_t> bytes) {
    switch (fmt) {
        case MacroFormat::Abm:  return decodeAbm(bytes);
        case MacroFormat::Gdr2: return decodeGdr2(bytes);
        case MacroFormat::Slc:  return decodeSlc(bytes);
    }
    return std::unexpected("unknown macro format");
}

} // namespace aether::formats
