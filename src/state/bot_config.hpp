// src/state/bot_config.hpp
// C++23 / portable core / AetherBot persisted settings & stride helpers / GD 2.209 Geode v6

#pragma once

#include "macro/macro_types.hpp"

#include <cstdint>
#include <string>
#include <string_view>

namespace aether {

struct BotConfig {
    // TPS & Physics Engine
    TPSMode          tpsMode = TPSMode::InputPrecision;
    HighTPSAccelMode accelMode = HighTPSAccelMode::Decimation;
    double           targetTPS = 240.0;              // Unlocked >= 60.0 (240 -> 100k -> 1M+)
    uint32_t         subTickDivisor = 4167;          // 240 * 4167 = 1,000,080 Hz input precision
    double           cpuBudgetMs = 18.0;             // Lock-Delta frame budget [10..33] or 0 = unlimited
    uint64_t         lockDeltaTicksPerFrame = 0;     // 0 = auto budget, >0 = explicit fixed ticks/frame

    // Macro & Practice
    FrameFixMode     frameFixMode = FrameFixMode::OnInput;
    uint32_t         fixInterval = 60;
    uint32_t         backstepBufferSize = 240;       // [60..600]
    uint32_t         autoCheckpointInterval = 480;   // Ticks between invisible auto-checkpoints while stepping
    bool             triggerSafeBackstep = true;
    StepStrideKind   stepStride = StepStrideKind::OneTick;

    // Speedhack & Audio
    double           speedhack = 1.0;                // [0.05..5.0]
    bool             syncAudioSpeed = true;
    bool             preserveAudioPitch = false;

    // Safety & Visuals
    bool             forceSafeMode = false;
    bool             trajectoryEnabled = false;
    double           trajectoryHorizonSec = 0.5;     // [0.25..2.0]
    HitboxDisplayMode hitboxMode = HitboxDisplayMode::Off;
    float            hitboxFillOpacity = 0.18f;      // [0.0..0.6]

    // Mobile Glass UI
    bool             dockVisible = true;
    bool             dockOnLeft = false;
    bool             showcaseCleanMode = false;
    float            uiScale = 1.0f;                 // [0.75..1.35]
    float            uiOpacity = 0.72f;              // [0.35..0.95]
    float            pillPosX = -1.0f;               // <0 means default top-right safe inset
    float            pillPosY = -1.0f;
};

BotConfig   sanitizeConfig(BotConfig cfg) noexcept;
uint64_t    resolveStepStride(StepStrideKind kind, double targetTPS) noexcept;
uint32_t    computeSubTickDivisor(double targetInputHz) noexcept;
std::string formatFrequencyLabel(double hz);

std::string serializeConfigText(const BotConfig& cfg);
BotConfig   parseConfigText(std::string_view text);

} // namespace aether
