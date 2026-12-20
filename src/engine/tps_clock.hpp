// src/engine/tps_clock.hpp
// C++23 / portable core / Unlocked 3-tier TPS clock & 1M+ Hz InputPrecision sub-stepper / AetherBot

#pragma once

#include "macro/macro_types.hpp"

#include <cstdint>
#include <span>
#include <vector>

namespace aether::engine {

struct SubStepSlice {
    double                           dt = 0.0;
    std::vector<aether::InputAction> actionsBeforeSlice;
};

struct FramePlan {
    uint64_t ticksPlanned = 0;
    double   stepDt = 1.0 / 240.0;
    bool     cpuThrottled = false;
    double   effectiveSpeedRatio = 1.0;
};

class TPSClock {
public:
    static constexpr double kBasePhysicsTPS = 240.0;
    static constexpr double kMaxWallDtSec = 0.1;

    void configure(
        aether::TPSMode mode,
        aether::HighTPSAccelMode accelMode,
        double targetTPS,
        uint32_t subTickDivisor,
        double cpuBudgetMs,
        uint64_t lockDeltaTicksPerFrame
    ) noexcept;

    void reset() noexcept;

    uint64_t accumulateFrame(float rawWallDt, double speedhack) noexcept;
    double   consumeStep() noexcept;
    void     advanceTicks(uint64_t count) noexcept;
    void     clampAfterBudgetHit() noexcept;

    [[nodiscard]] bool shouldRunFullTriggersOnSubStep(uint64_t tickIndex) const noexcept;

    [[nodiscard]] static std::vector<SubStepSlice> buildInputPrecisionSlices(
        std::span<const aether::InputAction> tickActions,
        uint32_t divisor
    );

    [[nodiscard]] aether::TPSMode          mode() const noexcept { return m_mode; }
    [[nodiscard]] aether::HighTPSAccelMode accelMode() const noexcept { return m_accelMode; }
    [[nodiscard]] double                   effectiveTPS() const noexcept;
    [[nodiscard]] double                   stepDt() const noexcept { return 1.0 / effectiveTPS(); }
    [[nodiscard]] uint32_t                 subTickDivisor() const noexcept { return m_subTickDivisor; }
    [[nodiscard]] double                   cpuBudgetMs() const noexcept { return m_cpuBudgetMs; }
    [[nodiscard]] uint64_t                 lockDeltaTicksPerFrame() const noexcept { return m_lockDeltaTicksPerFrame; }
    [[nodiscard]] uint64_t                 currentTick() const noexcept { return m_currentTick; }
    [[nodiscard]] double                   accumulator() const noexcept { return m_accumulatedTicks * stepDt(); }
    [[nodiscard]] double                   accumulatedTicks() const noexcept { return m_accumulatedTicks; }

    void setCurrentTick(uint64_t tick, double accumulatorSec) noexcept;

private:
    aether::TPSMode          m_mode = aether::TPSMode::InputPrecision;
    aether::HighTPSAccelMode m_accelMode = aether::HighTPSAccelMode::Decimation;
    double                   m_targetTPS = kBasePhysicsTPS;
    uint32_t                 m_subTickDivisor = 4167u;
    double                   m_cpuBudgetMs = 18.0;
    uint64_t                 m_lockDeltaTicksPerFrame = 0;

    uint64_t                 m_currentTick = 0;
    double                   m_accumulatedTicks = 0.0;
};

} // namespace aether::engine
