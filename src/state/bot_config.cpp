// src/state/bot_config.cpp
// C++23 / portable core / AetherBot persisted settings & stride helpers / GD 2.209 Geode v6

#include "state/bot_config.hpp"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstdio>
#include <sstream>

namespace aether {

namespace {
constexpr double kBasePhysicsHz = 240.0;
constexpr double kMinTPS = 60.0;
constexpr uint32_t kMaxSubTickDivisor = 4'166'667u; // ~1 GHz input resolution

bool parseDouble(std::string_view sv, double& out) noexcept {
    if (sv.empty()) return false;
    std::string tmp(sv);
    char* end = nullptr;
    double v = std::strtod(tmp.c_str(), &end);
    if (end == tmp.c_str() || !std::isfinite(v)) return false;
    out = v;
    return true;
}

bool parseU64(std::string_view sv, uint64_t& out) noexcept {
    if (sv.empty()) return false;
    uint64_t v = 0;
    auto res = std::from_chars(sv.data(), sv.data() + sv.size(), v);
    if (res.ec != std::errc{} || res.ptr != sv.data() + sv.size()) return false;
    out = v;
    return true;
}
} // namespace

uint32_t computeSubTickDivisor(double targetInputHz) noexcept {
    if (!std::isfinite(targetInputHz) || targetInputHz <= kBasePhysicsHz) {
        return 1u;
    }
    double ratio = std::ceil(targetInputHz / kBasePhysicsHz);
    if (ratio < 1.0) return 1u;
    if (ratio > static_cast<double>(kMaxSubTickDivisor)) return kMaxSubTickDivisor;
    return static_cast<uint32_t>(ratio);
}

std::string formatFrequencyLabel(double hz) {
    if (!std::isfinite(hz) || hz < 0.0) hz = 240.0;
    char buf[32];
    if (hz >= 1'000'000.0) {
        std::snprintf(buf, sizeof(buf), "%.1fMHz", hz / 1'000'000.0);
    } else if (hz >= 1'000.0) {
        std::snprintf(buf, sizeof(buf), "%.0fkHz", std::floor(hz / 1'000.0));
    } else {
        std::snprintf(buf, sizeof(buf), "%.0fHz", std::round(hz));
    }
    return buf;
}

uint64_t resolveStepStride(StepStrideKind kind, double targetTPS) noexcept {
    switch (kind) {
        case StepStrideKind::OneTick:       return 1ull;
        case StepStrideKind::TenTicks:      return 10ull;
        case StepStrideKind::HundredTicks:  return 100ull;
        case StepStrideKind::ThousandTicks: return 1000ull;
        case StepStrideKind::OneFrame240: {
            if (!std::isfinite(targetTPS) || targetTPS <= kBasePhysicsHz) return 1ull;
            return static_cast<uint64_t>(std::llround(targetTPS / kBasePhysicsHz));
        }
    }
    return 1ull;
}

BotConfig sanitizeConfig(BotConfig cfg) noexcept {
    if (!std::isfinite(cfg.targetTPS) || cfg.targetTPS < kMinTPS) {
        cfg.targetTPS = kBasePhysicsHz;
    }
    cfg.subTickDivisor = std::clamp<uint32_t>(cfg.subTickDivisor, 1u, kMaxSubTickDivisor);

    if (!std::isfinite(cfg.cpuBudgetMs)) {
        cfg.cpuBudgetMs = 18.0;
    } else if (cfg.cpuBudgetMs >= 0.0 && cfg.cpuBudgetMs < 10.0) {
        // Explicit unlimited is represented by negative sentinel; 0..10 clamps to 10ms safe floor
        cfg.cpuBudgetMs = 10.0;
    } else if (cfg.cpuBudgetMs > 33.0) {
        cfg.cpuBudgetMs = 33.0;
    }

    cfg.backstepBufferSize = std::clamp<uint32_t>(cfg.backstepBufferSize, 60u, 600u);
    cfg.autoCheckpointInterval = std::clamp<uint32_t>(cfg.autoCheckpointInterval, 60u, 100'000u);

    if (!std::isfinite(cfg.speedhack)) {
        cfg.speedhack = 1.0;
    } else {
        cfg.speedhack = std::clamp(cfg.speedhack, 0.05, 5.0);
    }

    if (!std::isfinite(cfg.trajectoryHorizonSec)) {
        cfg.trajectoryHorizonSec = 0.5;
    } else {
        cfg.trajectoryHorizonSec = std::clamp(cfg.trajectoryHorizonSec, 0.25, 2.0);
    }

    if (!std::isfinite(cfg.hitboxFillOpacity)) {
        cfg.hitboxFillOpacity = 0.18f;
    } else {
        cfg.hitboxFillOpacity = std::clamp(cfg.hitboxFillOpacity, 0.0f, 0.6f);
    }

    if (!std::isfinite(cfg.uiScale)) {
        cfg.uiScale = 1.0f;
    } else {
        cfg.uiScale = std::clamp(cfg.uiScale, 0.75f, 1.35f);
    }

    if (!std::isfinite(cfg.uiOpacity)) {
        cfg.uiOpacity = 0.72f;
    } else {
        cfg.uiOpacity = std::clamp(cfg.uiOpacity, 0.35f, 0.95f);
    }

    return cfg;
}

std::string serializeConfigText(const BotConfig& cfg) {
    std::ostringstream oss;
    oss.precision(12);
    oss << "tpsMode=" << static_cast<int>(cfg.tpsMode) << "\n"
        << "accelMode=" << static_cast<int>(cfg.accelMode) << "\n"
        << "targetTPS=" << cfg.targetTPS << "\n"
        << "subTickDivisor=" << cfg.subTickDivisor << "\n"
        << "cpuBudgetMs=" << cfg.cpuBudgetMs << "\n"
        << "lockDeltaTicksPerFrame=" << cfg.lockDeltaTicksPerFrame << "\n"
        << "frameFixMode=" << static_cast<int>(cfg.frameFixMode) << "\n"
        << "fixInterval=" << cfg.fixInterval << "\n"
        << "backstepBufferSize=" << cfg.backstepBufferSize << "\n"
        << "autoCheckpointInterval=" << cfg.autoCheckpointInterval << "\n"
        << "triggerSafeBackstep=" << (cfg.triggerSafeBackstep ? 1 : 0) << "\n"
        << "stepStride=" << static_cast<int>(cfg.stepStride) << "\n"
        << "speedhack=" << cfg.speedhack << "\n"
        << "syncAudioSpeed=" << (cfg.syncAudioSpeed ? 1 : 0) << "\n"
        << "preserveAudioPitch=" << (cfg.preserveAudioPitch ? 1 : 0) << "\n"
        << "forceSafeMode=" << (cfg.forceSafeMode ? 1 : 0) << "\n"
        << "trajectoryEnabled=" << (cfg.trajectoryEnabled ? 1 : 0) << "\n"
        << "trajectoryHorizonSec=" << cfg.trajectoryHorizonSec << "\n"
        << "hitboxMode=" << static_cast<int>(cfg.hitboxMode) << "\n"
        << "hitboxFillOpacity=" << cfg.hitboxFillOpacity << "\n"
        << "dockVisible=" << (cfg.dockVisible ? 1 : 0) << "\n"
        << "dockOnLeft=" << (cfg.dockOnLeft ? 1 : 0) << "\n"
        << "uiScale=" << cfg.uiScale << "\n"
        << "uiOpacity=" << cfg.uiOpacity << "\n"
        << "pillPosX=" << cfg.pillPosX << "\n"
        << "pillPosY=" << cfg.pillPosY << "\n";
    return oss.str();
}

BotConfig parseConfigText(std::string_view text) {
    BotConfig cfg{};
    size_t pos = 0;
    while (pos < text.size()) {
        size_t nl = text.find('\n', pos);
        if (nl == std::string_view::npos) nl = text.size();
        std::string_view line = text.substr(pos, nl - pos);
        if (!line.empty() && line.back() == '\r') line.remove_suffix(1);
        pos = nl + 1;

        size_t eq = line.find('=');
        if (eq == std::string_view::npos) continue;
        std::string_view k = line.substr(0, eq);
        std::string_view v = line.substr(eq + 1);

        uint64_t uval = 0;
        double dval = 0.0;
        if (k == "tpsMode" && parseU64(v, uval) && uval <= 1) cfg.tpsMode = static_cast<TPSMode>(uval);
        else if (k == "accelMode" && parseU64(v, uval) && uval <= 2) cfg.accelMode = static_cast<HighTPSAccelMode>(uval);
        else if (k == "targetTPS" && parseDouble(v, dval)) cfg.targetTPS = dval;
        else if (k == "subTickDivisor" && parseU64(v, uval)) cfg.subTickDivisor = static_cast<uint32_t>(std::min<uint64_t>(uval, kMaxSubTickDivisor));
        else if (k == "cpuBudgetMs" && parseDouble(v, dval)) cfg.cpuBudgetMs = dval;
        else if (k == "lockDeltaTicksPerFrame" && parseU64(v, uval)) cfg.lockDeltaTicksPerFrame = uval;
        else if (k == "frameFixMode" && parseU64(v, uval) && uval <= 2) cfg.frameFixMode = static_cast<FrameFixMode>(uval);
        else if (k == "fixInterval" && parseU64(v, uval)) cfg.fixInterval = static_cast<uint32_t>(uval);
        else if (k == "backstepBufferSize" && parseU64(v, uval)) cfg.backstepBufferSize = static_cast<uint32_t>(uval);
        else if (k == "autoCheckpointInterval" && parseU64(v, uval)) cfg.autoCheckpointInterval = static_cast<uint32_t>(uval);
        else if (k == "triggerSafeBackstep" && parseU64(v, uval)) cfg.triggerSafeBackstep = (uval != 0);
        else if (k == "stepStride" && parseU64(v, uval) && uval <= 4) cfg.stepStride = static_cast<StepStrideKind>(uval);
        else if (k == "speedhack" && parseDouble(v, dval)) cfg.speedhack = dval;
        else if (k == "syncAudioSpeed" && parseU64(v, uval)) cfg.syncAudioSpeed = (uval != 0);
        else if (k == "preserveAudioPitch" && parseU64(v, uval)) cfg.preserveAudioPitch = (uval != 0);
        else if (k == "forceSafeMode" && parseU64(v, uval)) cfg.forceSafeMode = (uval != 0);
        else if (k == "trajectoryEnabled" && parseU64(v, uval)) cfg.trajectoryEnabled = (uval != 0);
        else if (k == "trajectoryHorizonSec" && parseDouble(v, dval)) cfg.trajectoryHorizonSec = dval;
        else if (k == "hitboxMode" && parseU64(v, uval) && uval <= 3) cfg.hitboxMode = static_cast<HitboxDisplayMode>(uval);
        else if (k == "hitboxFillOpacity" && parseDouble(v, dval)) cfg.hitboxFillOpacity = static_cast<float>(dval);
        else if (k == "dockVisible" && parseU64(v, uval)) cfg.dockVisible = (uval != 0);
        else if (k == "dockOnLeft" && parseU64(v, uval)) cfg.dockOnLeft = (uval != 0);
        else if (k == "uiScale" && parseDouble(v, dval)) cfg.uiScale = static_cast<float>(dval);
        else if (k == "uiOpacity" && parseDouble(v, dval)) cfg.uiOpacity = static_cast<float>(dval);
        else if (k == "pillPosX" && parseDouble(v, dval)) cfg.pillPosX = static_cast<float>(dval);
        else if (k == "pillPosY" && parseDouble(v, dval)) cfg.pillPosY = static_cast<float>(dval);
    }
    return sanitizeConfig(cfg);
}

} // namespace aether
