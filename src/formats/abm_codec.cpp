// src/formats/abm_codec.cpp
// C++23 / portable core / Native .abm v1 binary macro codec / AetherBot

#include "formats/abm_codec.hpp"
#include "formats/crc32.hpp"
#include "formats/varint.hpp"

#include <cmath>
#include <cstring>

namespace aether::formats {

namespace {
constexpr uint8_t  kMagic[4] = {'A', 'B', 'M', '1'};
constexpr uint16_t kFormatVersion = 1u;
constexpr size_t   kFixedHeaderBytes = 72u;
constexpr size_t   kCrcBytes = 4u;

constexpr uint16_t kFlagHasFixes     = 1u << 0;
constexpr uint16_t kFlagHasBookmarks = 1u << 1;
constexpr uint16_t kFlagPlatformer   = 1u << 2;
constexpr uint16_t kFlagHasTPSChange = 1u << 3;

template <typename T>
void writePodLE(std::vector<uint8_t>& out, T val) {
    uint8_t buf[sizeof(T)];
    std::memcpy(buf, &val, sizeof(T));
    out.insert(out.end(), buf, buf + sizeof(T));
}

template <typename T>
bool readPodLE(std::span<const uint8_t> data, size_t& off, T& out) noexcept {
    if (off > data.size() || data.size() - off < sizeof(T)) return false;
    std::memcpy(&out, data.data() + off, sizeof(T));
    off += sizeof(T);
    return true;
}

bool writeStr16(std::vector<uint8_t>& out, const std::string& s) {
    if (s.size() > UINT16_MAX) return false;
    writePodLE<uint16_t>(out, static_cast<uint16_t>(s.size()));
    out.insert(out.end(), s.begin(), s.end());
    return true;
}

bool readStr16(std::span<const uint8_t> data, size_t& off, std::string& out) {
    uint16_t len = 0;
    if (!readPodLE<uint16_t>(data, off, len)) return false;
    if (off > data.size() || data.size() - off < len) return false;
    out.assign(reinterpret_cast<const char*>(data.data() + off), len);
    off += len;
    return true;
}

void writePlayerFix(std::vector<uint8_t>& out, const PlayerStateFix& p) {
    writePodLE<double>(out, p.x);
    writePodLE<double>(out, p.y);
    writePodLE<double>(out, p.yVelocity);
    writePodLE<float>(out, p.xVelocity);
    writePodLE<float>(out, p.rotation);
    writePodLE<uint16_t>(out, p.flags);
}

bool readPlayerFix(std::span<const uint8_t> data, size_t& off, PlayerStateFix& p) noexcept {
    return readPodLE<double>(data, off, p.x) &&
           readPodLE<double>(data, off, p.y) &&
           readPodLE<double>(data, off, p.yVelocity) &&
           readPodLE<float>(data, off, p.xVelocity) &&
           readPodLE<float>(data, off, p.rotation) &&
           readPodLE<uint16_t>(data, off, p.flags);
}

constexpr size_t kPlayerStateFixBytes = 34u; // 8+8+8+4+4+2
} // namespace

CodecResult<std::vector<uint8_t>> encodeAbm(const MacroData& macro) {
    if (!std::isfinite(macro.metadata.initialTPS) || macro.metadata.initialTPS < 60.0) {
        return std::unexpected("invalid initialTPS in MacroMetadata");
    }
    if (macro.actions.size() > UINT32_MAX || macro.fixes.size() > UINT32_MAX ||
        macro.bookmarks.size() > UINT32_MAX || macro.tpsChanges.size() > UINT32_MAX) {
        return std::unexpected("section count exceeds uint32_t limit");
    }

    std::vector<uint8_t> out;
    out.reserve(kFixedHeaderBytes + 64 + macro.actions.size() * 4 + macro.fixes.size() * 40);

    uint16_t flags = 0;
    if (!macro.fixes.empty()) flags |= kFlagHasFixes;
    if (!macro.bookmarks.empty()) flags |= kFlagHasBookmarks;
    if (macro.metadata.platformer) flags |= kFlagPlatformer;
    if (!macro.tpsChanges.empty()) flags |= kFlagHasTPSChange;

    out.insert(out.end(), kMagic, kMagic + 4);
    writePodLE<uint16_t>(out, kFormatVersion);
    writePodLE<uint16_t>(out, flags);
    out.push_back(static_cast<uint8_t>(macro.metadata.initialTpsMode));
    out.push_back(static_cast<uint8_t>(macro.metadata.initialAccelMode));
    out.push_back(0u);
    out.push_back(0u);
    writePodLE<double>(out, macro.metadata.initialTPS);
    writePodLE<uint32_t>(out, macro.metadata.initialSubTickDivisor);
    writePodLE<uint32_t>(out, macro.metadata.fixInterval);
    writePodLE<int64_t>(out, macro.metadata.levelId);
    writePodLE<uint64_t>(out, macro.metadata.totalTicks);
    writePodLE<uint64_t>(out, macro.metadata.createdEpochSec);
    writePodLE<uint32_t>(out, static_cast<uint32_t>(macro.actions.size()));
    writePodLE<uint32_t>(out, static_cast<uint32_t>(macro.fixes.size()));
    writePodLE<uint32_t>(out, static_cast<uint32_t>(macro.bookmarks.size()));
    writePodLE<uint32_t>(out, static_cast<uint32_t>(macro.tpsChanges.size()));
    writePodLE<uint32_t>(out, macro.metadata.rngSeed);

    if (!writeStr16(out, macro.metadata.levelName) ||
        !writeStr16(out, macro.metadata.author) ||
        !writeStr16(out, macro.metadata.botVersion)) {
        return std::unexpected("metadata string exceeds 65535 bytes");
    }

    // Section 1: InputStream
    uint64_t prevTick = 0;
    for (const auto& act : macro.actions) {
        if (act.tick < prevTick) {
            return std::unexpected("actions must be sorted by ascending tick");
        }
        writeVarint64(out, act.tick - prevTick);
        prevTick = act.tick;
        writeVarint32(out, act.subOffset);
        uint8_t packed = static_cast<uint8_t>(
            (act.down ? 1u : 0u) |
            ((act.player & 1u) << 1u) |
            ((static_cast<uint8_t>(act.button) & 0x7u) << 2u)
        );
        out.push_back(packed);
    }

    // Section 2: PhysicsFixStream
    if (flags & kFlagHasFixes) {
        uint64_t prevFixTick = 0;
        for (const auto& fx : macro.fixes) {
            if (fx.tick < prevFixTick) {
                return std::unexpected("physics fixes must be sorted by ascending tick");
            }
            writeVarint64(out, fx.tick - prevFixTick);
            prevFixTick = fx.tick;
            out.push_back(fx.hasP2 ? 1u : 0u);
            writePlayerFix(out, fx.p1);
            if (fx.hasP2) {
                writePlayerFix(out, fx.p2);
            }
        }
    }

    // Section 3: Bookmarks
    if (flags & kFlagHasBookmarks) {
        for (const auto& bm : macro.bookmarks) {
            writeVarint64(out, bm.tick);
            if (!writeStr16(out, bm.label)) {
                return std::unexpected("bookmark label exceeds 65535 bytes");
            }
        }
    }

    // Section 4: TPSChangeStream
    if (flags & kFlagHasTPSChange) {
        uint64_t prevTpsTick = 0;
        for (const auto& ev : macro.tpsChanges) {
            if (ev.tick < prevTpsTick) {
                return std::unexpected("tpsChanges must be sorted by ascending tick");
            }
            writeVarint64(out, ev.tick - prevTpsTick);
            prevTpsTick = ev.tick;
            out.push_back(static_cast<uint8_t>(ev.mode));
            out.push_back(static_cast<uint8_t>(ev.accelMode));
            writePodLE<uint32_t>(out, ev.subTickDivisor);
            writePodLE<double>(out, ev.targetTPS);
        }
    }

    uint32_t crc = computeCrc32(out);
    writePodLE<uint32_t>(out, crc);
    return out;
}

CodecResult<MacroData> decodeAbm(std::span<const uint8_t> bytes) {
    if (bytes.size() < kFixedHeaderBytes + kCrcBytes) {
        return std::unexpected("ABM buffer too small for header and CRC footer");
    }

    // Verify CRC32 before parsing any payload
    auto payload = bytes.subspan(0, bytes.size() - kCrcBytes);
    uint32_t storedCrc = 0;
    size_t crcOff = bytes.size() - kCrcBytes;
    if (!readPodLE<uint32_t>(bytes, crcOff, storedCrc)) {
        return std::unexpected("failed reading CRC32 footer");
    }
    if (computeCrc32(payload) != storedCrc) {
        return std::unexpected("ABM CRC32 checksum mismatch");
    }

    if (std::memcmp(payload.data(), kMagic, 4) != 0) {
        return std::unexpected("invalid ABM magic bytes");
    }

    size_t off = 4;
    uint16_t version = 0;
    uint16_t flags = 0;
    uint8_t tpsModeRaw = 0;
    uint8_t accelModeRaw = 0;
    uint8_t rsv0 = 0, rsv1 = 0;
    if (!readPodLE<uint16_t>(payload, off, version) ||
        !readPodLE<uint16_t>(payload, off, flags) ||
        !readPodLE<uint8_t>(payload, off, tpsModeRaw) ||
        !readPodLE<uint8_t>(payload, off, accelModeRaw) ||
        !readPodLE<uint8_t>(payload, off, rsv0) ||
        !readPodLE<uint8_t>(payload, off, rsv1)) {
        return std::unexpected("truncated ABM header");
    }
    if (version != kFormatVersion) {
        return std::unexpected("unsupported ABM format version");
    }
    if (tpsModeRaw > 1 || accelModeRaw > 2) {
        return std::unexpected("invalid enum value in ABM header");
    }

    MacroData macro{};
    macro.metadata.initialTpsMode = static_cast<TPSMode>(tpsModeRaw);
    macro.metadata.initialAccelMode = static_cast<HighTPSAccelMode>(accelModeRaw);
    macro.metadata.platformer = (flags & kFlagPlatformer) != 0;

    uint32_t inputCount = 0;
    uint32_t fixCount = 0;
    uint32_t bookmarkCount = 0;
    uint32_t tpsChangeCount = 0;
    if (!readPodLE<double>(payload, off, macro.metadata.initialTPS) ||
        !readPodLE<uint32_t>(payload, off, macro.metadata.initialSubTickDivisor) ||
        !readPodLE<uint32_t>(payload, off, macro.metadata.fixInterval) ||
        !readPodLE<int64_t>(payload, off, macro.metadata.levelId) ||
        !readPodLE<uint64_t>(payload, off, macro.metadata.totalTicks) ||
        !readPodLE<uint64_t>(payload, off, macro.metadata.createdEpochSec) ||
        !readPodLE<uint32_t>(payload, off, inputCount) ||
        !readPodLE<uint32_t>(payload, off, fixCount) ||
        !readPodLE<uint32_t>(payload, off, bookmarkCount) ||
        !readPodLE<uint32_t>(payload, off, tpsChangeCount) ||
        !readPodLE<uint32_t>(payload, off, macro.metadata.rngSeed)) {
        return std::unexpected("truncated ABM header fields");
    }

    if (!std::isfinite(macro.metadata.initialTPS) || macro.metadata.initialTPS < 60.0) {
        return std::unexpected("invalid initialTPS value");
    }
    if (macro.metadata.initialSubTickDivisor == 0) {
        return std::unexpected("invalid zero subTickDivisor");
    }

    if (!readStr16(payload, off, macro.metadata.levelName) ||
        !readStr16(payload, off, macro.metadata.author) ||
        !readStr16(payload, off, macro.metadata.botVersion)) {
        return std::unexpected("truncated ABM metadata strings");
    }

    // Bounds checks before any reserve() to prevent forged-count OOM
    const size_t remaining = payload.size() - off;
    // Min bytes per entry: action>=3, fix>=36, bookmark>=3, tpsChange>=15
    if (static_cast<size_t>(inputCount) > remaining / 3u) {
        return std::unexpected("forged or impossible ABM inputCount");
    }
    if ((flags & kFlagHasFixes) && static_cast<size_t>(fixCount) > remaining / (kPlayerStateFixBytes + 2u)) {
        return std::unexpected("forged or impossible ABM fixCount");
    }
    if ((flags & kFlagHasBookmarks) && static_cast<size_t>(bookmarkCount) > remaining / 3u) {
        return std::unexpected("forged or impossible ABM bookmarkCount");
    }
    if ((flags & kFlagHasTPSChange) && static_cast<size_t>(tpsChangeCount) > remaining / 15u) {
        return std::unexpected("forged or impossible ABM tpsChangeCount");
    }

    macro.actions.reserve(inputCount);
    uint64_t tick = 0;
    for (uint32_t i = 0; i < inputCount; ++i) {
        uint64_t delta = 0;
        uint32_t subOff = 0;
        uint8_t packed = 0;
        if (!readVarint64(payload, off, delta) ||
            !readVarint32(payload, off, subOff) ||
            !readPodLE<uint8_t>(payload, off, packed)) {
            return std::unexpected("truncated ABM InputStream");
        }
        if (tick > UINT64_MAX - delta) return std::unexpected("ABM action tick overflow");
        tick += delta;
        uint8_t btnRaw = static_cast<uint8_t>((packed >> 2u) & 0x7u);
        if (btnRaw < 1 || btnRaw > 3) return std::unexpected("invalid button id in ABM InputStream");
        macro.actions.push_back(InputAction{
            .tick = tick,
            .subOffset = subOff,
            .player = static_cast<uint8_t>((packed >> 1u) & 1u),
            .button = static_cast<PlayerButton>(btnRaw),
            .down = (packed & 1u) != 0u,
        });
    }

    if (flags & kFlagHasFixes) {
        macro.fixes.reserve(fixCount);
        uint64_t fTick = 0;
        for (uint32_t i = 0; i < fixCount; ++i) {
            uint64_t delta = 0;
            uint8_t hasP2Raw = 0;
            if (!readVarint64(payload, off, delta) || !readPodLE<uint8_t>(payload, off, hasP2Raw)) {
                return std::unexpected("truncated ABM PhysicsFixStream");
            }
            if (fTick > UINT64_MAX - delta) return std::unexpected("ABM fix tick overflow");
            fTick += delta;
            PhysicsFix fx{};
            fx.tick = fTick;
            fx.hasP2 = (hasP2Raw != 0u);
            if (!readPlayerFix(payload, off, fx.p1)) {
                return std::unexpected("truncated ABM p1 fix");
            }
            if (fx.hasP2 && !readPlayerFix(payload, off, fx.p2)) {
                return std::unexpected("truncated ABM p2 fix");
            }
            macro.fixes.push_back(fx);
        }
    }

    if (flags & kFlagHasBookmarks) {
        macro.bookmarks.reserve(bookmarkCount);
        for (uint32_t i = 0; i < bookmarkCount; ++i) {
            Bookmark bm{};
            if (!readVarint64(payload, off, bm.tick) || !readStr16(payload, off, bm.label)) {
                return std::unexpected("truncated ABM Bookmarks");
            }
            macro.bookmarks.push_back(std::move(bm));
        }
    }

    if (flags & kFlagHasTPSChange) {
        macro.tpsChanges.reserve(tpsChangeCount);
        uint64_t tTick = 0;
        for (uint32_t i = 0; i < tpsChangeCount; ++i) {
            uint64_t delta = 0;
            uint8_t mRaw = 0, aRaw = 0;
            uint32_t div = 1;
            double newTps = 240.0;
            if (!readVarint64(payload, off, delta) ||
                !readPodLE<uint8_t>(payload, off, mRaw) ||
                !readPodLE<uint8_t>(payload, off, aRaw) ||
                !readPodLE<uint32_t>(payload, off, div) ||
                !readPodLE<double>(payload, off, newTps)) {
                return std::unexpected("truncated ABM TPSChangeStream");
            }
            if (mRaw > 1 || aRaw > 2 || div == 0 || !std::isfinite(newTps) || newTps < 60.0) {
                return std::unexpected("invalid TPSChangeEvent in ABM");
            }
            if (tTick > UINT64_MAX - delta) return std::unexpected("ABM tpsChange tick overflow");
            tTick += delta;
            macro.tpsChanges.push_back(TPSChangeEvent{
                .tick = tTick,
                .mode = static_cast<TPSMode>(mRaw),
                .accelMode = static_cast<HighTPSAccelMode>(aRaw),
                .targetTPS = newTps,
                .subTickDivisor = div,
            });
        }
    }

    if (off != payload.size()) {
        return std::unexpected("trailing unconsumed bytes in ABM payload");
    }

    return macro;
}

} // namespace aether::formats
