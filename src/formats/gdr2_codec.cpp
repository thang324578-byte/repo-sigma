// src/formats/gdr2_codec.cpp
// C++23 / portable core / GDReplayFormat v2 (.gdr2) binary codec / AetherBot

#include "formats/gdr2_codec.hpp"
#include "formats/varint.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace aether::formats {

namespace {
constexpr uint8_t  kGdr2Magic[4] = {'G', 'D', 'R', '2'};
constexpr uint16_t kGdr2Version = 2u;
constexpr uint8_t  kGdr2FlagPlatformer = 1u << 0;
constexpr uint8_t  kGdr2FlagPhysicsExt = 1u << 1;

template <typename T>
void writeLE(std::vector<uint8_t>& out, T val) {
    uint8_t b[sizeof(T)];
    std::memcpy(b, &val, sizeof(T));
    out.insert(out.end(), b, b + sizeof(T));
}

template <typename T>
bool readLE(std::span<const uint8_t> data, size_t& off, T& out) noexcept {
    if (off > data.size() || data.size() - off < sizeof(T)) return false;
    std::memcpy(&out, data.data() + off, sizeof(T));
    off += sizeof(T);
    return true;
}

void writeStr(std::vector<uint8_t>& out, const std::string& s) {
    writeVarint32(out, static_cast<uint32_t>(s.size()));
    out.insert(out.end(), s.begin(), s.end());
}

bool readStr(std::span<const uint8_t> data, size_t& off, std::string& out) {
    uint32_t len = 0;
    if (!readVarint32(data, off, len)) return false;
    if (off > data.size() || data.size() - off < len) return false;
    out.assign(reinterpret_cast<const char*>(data.data() + off), len);
    off += len;
    return true;
}

void writePlayerFixLE(std::vector<uint8_t>& out, const PlayerStateFix& p) {
    writeLE<double>(out, p.x);
    writeLE<double>(out, p.y);
    writeLE<double>(out, p.yVelocity);
    writeLE<float>(out, p.xVelocity);
    writeLE<float>(out, p.rotation);
    writeLE<uint16_t>(out, p.flags);
}

bool readPlayerFixLE(std::span<const uint8_t> data, size_t& off, PlayerStateFix& p) noexcept {
    return readLE<double>(data, off, p.x) &&
           readLE<double>(data, off, p.y) &&
           readLE<double>(data, off, p.yVelocity) &&
           readLE<float>(data, off, p.xVelocity) &&
           readLE<float>(data, off, p.rotation) &&
           readLE<uint16_t>(data, off, p.flags);
}
} // namespace

CodecResult<ExportOutput> encodeGdr2(const MacroData& macro, const ExportOptions& opts) {
    if (!std::isfinite(macro.metadata.initialTPS) || macro.metadata.initialTPS < 60.0) {
        return std::unexpected("invalid initialTPS for GDR2 export");
    }

    ExportOutput result{};
    bool hasSubTicks = (macro.metadata.initialTpsMode == TPSMode::InputPrecision &&
                        macro.metadata.initialSubTickDivisor > 1);
    uint64_t scale = 1;
    double exportFramerate = macro.metadata.initialTPS;

    if (hasSubTicks) {
        bool anyNonZeroSub = std::any_of(macro.actions.begin(), macro.actions.end(),
                                         [](const InputAction& a) { return a.subOffset != 0; });
        if (opts.expandSubTicksToEffectiveTPS) {
            scale = macro.metadata.initialSubTickDivisor;
            exportFramerate = 240.0 * static_cast<double>(scale);
        } else if (anyNonZeroSub) {
            result.warning = "Sub-tick offsets were snapped to 240Hz ticks during GDR2 export.";
        }
    }

    if (!macro.tpsChanges.empty()) {
        if (!result.warning.empty()) result.warning += " ";
        result.warning += "Mid-level TPS changes are flattened to initial framerate in GDR2.";
    }

    auto& out = result.bytes;
    out.reserve(64 + macro.actions.size() * 4);
    out.insert(out.end(), kGdr2Magic, kGdr2Magic + 4);
    writeLE<uint16_t>(out, kGdr2Version);

    bool emitFixes = opts.includePhysicsFixes && !macro.fixes.empty();
    uint8_t flags = 0;
    if (macro.metadata.platformer) flags |= kGdr2FlagPlatformer;
    if (emitFixes) flags |= kGdr2FlagPhysicsExt;
    out.push_back(flags);

    writeLE<double>(out, exportFramerate);
    writeLE<int64_t>(out, macro.metadata.levelId);
    writeLE<uint64_t>(out, macro.metadata.totalTicks * scale);
    writeLE<uint32_t>(out, macro.metadata.rngSeed);
    writeStr(out, macro.metadata.levelName);
    writeStr(out, macro.metadata.author);
    writeStr(out, macro.metadata.botVersion);

    writeVarint32(out, static_cast<uint32_t>(macro.actions.size()));
    uint64_t prevTick = 0;
    for (const auto& act : macro.actions) {
        uint64_t mappedTick = (scale > 1)
            ? (act.tick * scale + static_cast<uint64_t>(act.subOffset))
            : act.tick;
        if (mappedTick < prevTick) {
            return std::unexpected("mapped GDR2 ticks are not monotonically non-decreasing");
        }
        writeVarint64(out, mappedTick - prevTick);
        prevTick = mappedTick;
        uint8_t packed = static_cast<uint8_t>(
            (act.down ? 1u : 0u) |
            ((act.player & 1u) << 1u) |
            ((static_cast<uint8_t>(act.button) & 0x7u) << 2u)
        );
        out.push_back(packed);
    }

    if (emitFixes) {
        writeVarint32(out, static_cast<uint32_t>(macro.fixes.size()));
        uint64_t prevFix = 0;
        for (const auto& fx : macro.fixes) {
            uint64_t mappedFix = fx.tick * scale;
            if (mappedFix < prevFix) {
                return std::unexpected("mapped GDR2 physics fix ticks are unsorted");
            }
            writeVarint64(out, mappedFix - prevFix);
            prevFix = mappedFix;
            out.push_back(fx.hasP2 ? 1u : 0u);
            writePlayerFixLE(out, fx.p1);
            if (fx.hasP2) writePlayerFixLE(out, fx.p2);
        }
    }

    return result;
}

CodecResult<MacroData> decodeGdr2(std::span<const uint8_t> bytes) {
    if (bytes.size() < 35) {
        return std::unexpected("GDR2 buffer too small");
    }
    if (std::memcmp(bytes.data(), kGdr2Magic, 4) != 0) {
        return std::unexpected("invalid GDR2 magic");
    }
    size_t off = 4;
    uint16_t ver = 0;
    uint8_t flags = 0;
    double framerate = 240.0;
    int64_t levelId = 0;
    uint64_t totalTicks = 0;
    uint32_t seed = 0;

    if (!readLE<uint16_t>(bytes, off, ver) ||
        !readLE<uint8_t>(bytes, off, flags) ||
        !readLE<double>(bytes, off, framerate) ||
        !readLE<int64_t>(bytes, off, levelId) ||
        !readLE<uint64_t>(bytes, off, totalTicks) ||
        !readLE<uint32_t>(bytes, off, seed)) {
        return std::unexpected("truncated GDR2 header");
    }
    if (ver != kGdr2Version) return std::unexpected("unsupported GDR2 version");
    if (!std::isfinite(framerate) || framerate < 60.0) {
        return std::unexpected("invalid GDR2 framerate");
    }

    MacroData m{};
    m.metadata.initialTPS = framerate;
    m.metadata.initialTpsMode = (std::fabs(framerate - 240.0) < 1e-6)
        ? TPSMode::InputPrecision
        : TPSMode::TrueHighTPS;
    m.metadata.initialSubTickDivisor = 1;
    m.metadata.platformer = (flags & kGdr2FlagPlatformer) != 0;
    m.metadata.levelId = levelId;
    m.metadata.totalTicks = totalTicks;
    m.metadata.rngSeed = seed;

    if (!readStr(bytes, off, m.metadata.levelName) ||
        !readStr(bytes, off, m.metadata.author) ||
        !readStr(bytes, off, m.metadata.botVersion)) {
        return std::unexpected("truncated GDR2 metadata strings");
    }

    uint32_t inputCount = 0;
    if (!readVarint32(bytes, off, inputCount)) {
        return std::unexpected("truncated GDR2 input count");
    }
    if (static_cast<size_t>(inputCount) > (bytes.size() - off) / 2u) {
        return std::unexpected("forged or impossible GDR2 input count");
    }

    m.actions.reserve(inputCount);
    uint64_t tick = 0;
    for (uint32_t i = 0; i < inputCount; ++i) {
        uint64_t delta = 0;
        uint8_t packed = 0;
        if (!readVarint64(bytes, off, delta) || !readLE<uint8_t>(bytes, off, packed)) {
            return std::unexpected("truncated GDR2 input stream");
        }
        if (tick > UINT64_MAX - delta) return std::unexpected("GDR2 tick overflow");
        tick += delta;
        uint8_t btnRaw = static_cast<uint8_t>((packed >> 2u) & 0x7u);
        if (btnRaw < 1 || btnRaw > 3) return std::unexpected("invalid GDR2 button id");
        m.actions.push_back(InputAction{
            .tick = tick,
            .subOffset = 0,
            .player = static_cast<uint8_t>((packed >> 1u) & 1u),
            .button = static_cast<PlayerButton>(btnRaw),
            .down = (packed & 1u) != 0u,
        });
    }

    if (flags & kGdr2FlagPhysicsExt) {
        uint32_t fixCount = 0;
        if (!readVarint32(bytes, off, fixCount)) {
            return std::unexpected("truncated GDR2 physics fix count");
        }
        if (static_cast<size_t>(fixCount) > (bytes.size() - off) / 36u) {
            return std::unexpected("forged or impossible GDR2 physics fix count");
        }
        m.fixes.reserve(fixCount);
        uint64_t fTick = 0;
        for (uint32_t i = 0; i < fixCount; ++i) {
            uint64_t delta = 0;
            uint8_t hasP2 = 0;
            if (!readVarint64(bytes, off, delta) || !readLE<uint8_t>(bytes, off, hasP2)) {
                return std::unexpected("truncated GDR2 physics fix entry");
            }
            if (fTick > UINT64_MAX - delta) return std::unexpected("GDR2 fix tick overflow");
            fTick += delta;
            PhysicsFix fx{};
            fx.tick = fTick;
            fx.hasP2 = (hasP2 != 0u);
            if (!readPlayerFixLE(bytes, off, fx.p1)) return std::unexpected("truncated GDR2 p1 fix");
            if (fx.hasP2 && !readPlayerFixLE(bytes, off, fx.p2)) return std::unexpected("truncated GDR2 p2 fix");
            m.fixes.push_back(fx);
        }
    }

    if (off != bytes.size()) {
        return std::unexpected("trailing bytes in GDR2 payload");
    }
    return m;
}

} // namespace aether::formats
