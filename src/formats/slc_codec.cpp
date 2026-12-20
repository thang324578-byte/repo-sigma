// src/formats/slc_codec.cpp
// C++23 / portable core / Silicate (.slc v2 & v3) binary macro codec / AetherBot

#include "formats/slc_codec.hpp"
#include "formats/varint.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace aether::formats {

namespace {
constexpr uint8_t kSlc2Magic[4] = {'S', 'L', 'C', '2'};
constexpr uint8_t kSlc3Magic[4] = {'S', 'L', 'C', '3'};

constexpr uint8_t kAtomMeta   = 0x01;
constexpr uint8_t kAtomInputs = 0x02;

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

uint8_t packSlcFlags(const InputAction& act) noexcept {
    return static_cast<uint8_t>(
        (act.down ? 1u : 0u) |
        ((act.player & 1u) << 1u) |
        ((static_cast<uint8_t>(act.button) & 0x7u) << 2u)
    );
}

bool unpackSlcFlags(uint8_t packed, InputAction& act) noexcept {
    uint8_t btnRaw = static_cast<uint8_t>((packed >> 2u) & 0x7u);
    if (btnRaw < 1 || btnRaw > 3) return false;
    act.down = (packed & 1u) != 0u;
    act.player = static_cast<uint8_t>((packed >> 1u) & 1u);
    act.button = static_cast<PlayerButton>(btnRaw);
    return true;
}
} // namespace

CodecResult<ExportOutput> encodeSlc(const MacroData& macro, const ExportOptions& opts) {
    if (!std::isfinite(macro.metadata.initialTPS) || macro.metadata.initialTPS < 60.0) {
        return std::unexpected("invalid initialTPS for SLC export");
    }

    ExportOutput res{};
    uint64_t scale = 1;
    double exportTps = macro.metadata.initialTPS;
    if (macro.metadata.initialTpsMode == TPSMode::InputPrecision &&
        macro.metadata.initialSubTickDivisor > 1) {
        if (opts.expandSubTicksToEffectiveTPS) {
            scale = macro.metadata.initialSubTickDivisor;
            exportTps = 240.0 * static_cast<double>(scale);
        } else {
            res.warning = "Sub-tick offsets were snapped to 240Hz ticks during SLC export.";
        }
    }

    auto& out = res.bytes;
    if (opts.slcVersion == 2) {
        // SLC v2: magic "SLC2" + double tps + uint64 count + fixed (uint64 tick, uint8 flags)
        out.reserve(20 + macro.actions.size() * 9);
        out.insert(out.end(), kSlc2Magic, kSlc2Magic + 4);
        writeLE<double>(out, exportTps);
        writeLE<uint64_t>(out, macro.actions.size());
        for (const auto& act : macro.actions) {
            uint64_t mapped = (scale > 1) ? (act.tick * scale + act.subOffset) : act.tick;
            writeLE<uint64_t>(out, mapped);
            out.push_back(packSlcFlags(act));
        }
        return res;
    }

    if (opts.slcVersion != 3) {
        return std::unexpected("unsupported SLC export version (expected 2 or 3)");
    }

    // SLC v3: magic "SLC3" + atom stream [uint8 type, uint32 payloadLen, payload...]
    out.reserve(32 + macro.actions.size() * 4);
    out.insert(out.end(), kSlc3Magic, kSlc3Magic + 4);

    // Atom 1: Metadata
    std::vector<uint8_t> metaAtom;
    writeLE<double>(metaAtom, exportTps);
    writeLE<uint64_t>(metaAtom, macro.metadata.totalTicks * scale);
    writeLE<uint16_t>(metaAtom, static_cast<uint16_t>(std::min<size_t>(macro.metadata.levelName.size(), UINT16_MAX)));
    metaAtom.insert(metaAtom.end(), macro.metadata.levelName.begin(),
                    macro.metadata.levelName.begin() + std::min<size_t>(macro.metadata.levelName.size(), UINT16_MAX));
    out.push_back(kAtomMeta);
    writeLE<uint32_t>(out, static_cast<uint32_t>(metaAtom.size()));
    out.insert(out.end(), metaAtom.begin(), metaAtom.end());

    // Atom 2: Delta-varint Inputs
    std::vector<uint8_t> inputAtom;
    writeVarint32(inputAtom, static_cast<uint32_t>(macro.actions.size()));
    uint64_t prev = 0;
    for (const auto& act : macro.actions) {
        uint64_t mapped = (scale > 1) ? (act.tick * scale + act.subOffset) : act.tick;
        if (mapped < prev) return std::unexpected("SLC v3 actions must be sorted");
        writeVarint64(inputAtom, mapped - prev);
        prev = mapped;
        inputAtom.push_back(packSlcFlags(act));
    }
    out.push_back(kAtomInputs);
    writeLE<uint32_t>(out, static_cast<uint32_t>(inputAtom.size()));
    out.insert(out.end(), inputAtom.begin(), inputAtom.end());

    return res;
}

CodecResult<MacroData> decodeSlc(std::span<const uint8_t> bytes) {
    if (bytes.size() < 20) {
        return std::unexpected("SLC buffer too small");
    }

    if (std::memcmp(bytes.data(), kSlc2Magic, 4) == 0) {
        size_t off = 4;
        double tps = 240.0;
        uint64_t count = 0;
        if (!readLE<double>(bytes, off, tps) || !readLE<uint64_t>(bytes, off, count)) {
            return std::unexpected("truncated SLC v2 header");
        }
        if (!std::isfinite(tps) || tps < 60.0) return std::unexpected("invalid SLC v2 TPS");
        if (count > (bytes.size() - off) / 9u) return std::unexpected("forged SLC v2 count");

        MacroData m{};
        m.metadata.initialTPS = tps;
        m.metadata.initialTpsMode = TPSMode::TrueHighTPS;
        m.metadata.initialSubTickDivisor = 1;
        m.actions.reserve(static_cast<size_t>(count));
        for (uint64_t i = 0; i < count; ++i) {
            uint64_t tick = 0;
            uint8_t flags = 0;
            if (!readLE<uint64_t>(bytes, off, tick) || !readLE<uint8_t>(bytes, off, flags)) {
                return std::unexpected("truncated SLC v2 action");
            }
            InputAction act{};
            act.tick = tick;
            if (!unpackSlcFlags(flags, act)) return std::unexpected("invalid SLC v2 flags");
            m.actions.push_back(act);
        }
        if (off != bytes.size()) return std::unexpected("trailing bytes in SLC v2");
        if (!m.actions.empty()) m.metadata.totalTicks = m.actions.back().tick;
        return m;
    }

    if (std::memcmp(bytes.data(), kSlc3Magic, 4) == 0) {
        size_t off = 4;
        MacroData m{};
        m.metadata.initialTpsMode = TPSMode::TrueHighTPS;
        m.metadata.initialSubTickDivisor = 1;
        bool sawMeta = false;
        bool sawInputs = false;

        while (off < bytes.size()) {
            uint8_t atomType = 0;
            uint32_t atomLen = 0;
            if (!readLE<uint8_t>(bytes, off, atomType) || !readLE<uint32_t>(bytes, off, atomLen)) {
                return std::unexpected("truncated SLC v3 atom header");
            }
            if (atomLen > bytes.size() - off) {
                return std::unexpected("truncated SLC v3 atom payload");
            }
            auto atom = bytes.subspan(off, atomLen);
            off += atomLen;

            size_t aOff = 0;
            if (atomType == kAtomMeta) {
                double tps = 240.0;
                uint64_t total = 0;
                uint16_t nameLen = 0;
                if (!readLE<double>(atom, aOff, tps) ||
                    !readLE<uint64_t>(atom, aOff, total) ||
                    !readLE<uint16_t>(atom, aOff, nameLen) ||
                    nameLen > atom.size() - aOff) {
                    return std::unexpected("truncated SLC v3 metadata atom");
                }
                if (!std::isfinite(tps) || tps < 60.0) return std::unexpected("invalid SLC v3 TPS");
                m.metadata.initialTPS = tps;
                m.metadata.totalTicks = total;
                m.metadata.levelName.assign(reinterpret_cast<const char*>(atom.data() + aOff), nameLen);
                sawMeta = true;
            } else if (atomType == kAtomInputs) {
                uint32_t count = 0;
                if (!readVarint32(atom, aOff, count)) {
                    return std::unexpected("truncated SLC v3 input count");
                }
                if (static_cast<size_t>(count) > (atom.size() - aOff) / 2u) {
                    return std::unexpected("forged SLC v3 input count");
                }
                m.actions.reserve(count);
                uint64_t tick = 0;
                for (uint32_t i = 0; i < count; ++i) {
                    uint64_t delta = 0;
                    uint8_t flags = 0;
                    if (!readVarint64(atom, aOff, delta) || !readLE<uint8_t>(atom, aOff, flags)) {
                        return std::unexpected("truncated SLC v3 input record");
                    }
                    if (tick > UINT64_MAX - delta) return std::unexpected("SLC v3 tick overflow");
                    tick += delta;
                    InputAction act{};
                    act.tick = tick;
                    if (!unpackSlcFlags(flags, act)) return std::unexpected("invalid SLC v3 flags");
                    m.actions.push_back(act);
                }
                if (aOff != atom.size()) return std::unexpected("trailing bytes in SLC v3 inputs atom");
                sawInputs = true;
            }
        }
        if (!sawMeta || !sawInputs) {
            return std::unexpected("incomplete SLC v3 file (missing metadata or inputs atom)");
        }
        return m;
    }

    return std::unexpected("unrecognized SLC magic header");
}

} // namespace aether::formats
