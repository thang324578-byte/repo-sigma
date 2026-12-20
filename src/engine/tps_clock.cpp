// src/engine/tps_clock.cpp
// C++23 / portable core / Unlocked 3-tier TPS clock & 1M+ Hz InputPrecision sub-stepper / AetherBot

#include "engine/tps_clock.hpp"

#include <algorithm>
#include <cmath>

namespace aether::engine {

void TPSClock::configure(
    aether::TPSMode mode,
    aether::HighTPSAccelMode accelMode,
    double targetTPS,
    uint32_t subTickDivisor,
    double cpuBudgetMs,
    uint64_t lockDeltaTicksPerFrame
) noexcept {
    // Preserve fractional leftover seconds across mid-level TPS changes
    double leftoverSec = m_accumulatedTicks * stepDt();

    m_mode = mode;
    m_accelMode = accelMode;
    m_targetTPS = (std::isfinite(targetTPS) && targetTPS >= 60.0) ? targetTPS : kBasePhysicsTPS;
    m_subTickDivisor = std::clamp<uint32_t>(subTickDivisor, 1u, 4'166'667u);
    m_cpuBudgetMs = (std::isfinite(cpuBudgetMs) && cpuBudgetMs > 0.0) ? cpuBudgetMs : -1.0;
    m_lockDeltaTicksPerFrame = lockDeltaTicksPerFrame;

    m_accumulatedTicks = leftoverSec * effectiveTPS();
}

void TPSClock::reset() noexcept {
    m_currentTick = 0;
    m_accumulatedTicks = 0.0;
}

double TPSClock::effectiveTPS() const noexcept {
    return (m_mode == aether::TPSMode::InputPrecision) ? kBasePhysicsTPS : m_targetTPS;
}

uint64_t TPSClock::accumulateFrame(float rawWallDt, double speedhack) noexcept {
    if (!std::isfinite(rawWallDt) || rawWallDt <= 0.0f) return 0ull;
    double clampedDt = std::min<double>(static_cast<double>(rawWallDt), kMaxWallDtSec);
    double mult = (std::isfinite(speedhack) && speedhack > 0.0) ? std::clamp(speedhack, 0.05, 5.0) : 1.0;

    m_accumulatedTicks += clampedDt * mult * effectiveTPS();

    // Small epsilon absorbs 1-ULP representation edge (e.g., 59.99999999999999 -> 60)
    constexpr double kEps = 1e-9;
    uint64_t planned = static_cast<uint64_t>(std::floor(m_accumulatedTicks + kEps));
    if (m_mode == aether::TPSMode::TrueHighTPS && m_lockDeltaTicksPerFrame > 0 && planned > m_lockDeltaTicksPerFrame) {
        planned = m_lockDeltaTicksPerFrame;
    }
    return planned;
}

double TPSClock::consumeStep() noexcept {
    m_accumulatedTicks = std::max(0.0, m_accumulatedTicks - 1.0);
    ++m_currentTick;
    return stepDt();
}

void TPSClock::advanceTicks(uint64_t count) noexcept {
    m_accumulatedTicks = std::max(0.0, m_accumulatedTicks - static_cast<double>(count));
    m_currentTick += count;
}

void TPSClock::clampAfterBudgetHit() noexcept {
    // Discard unexecuted wall-time backlog so next frame resumes deterministically from m_currentTick
    m_accumulatedTicks = 0.0;
}

bool TPSClock::shouldRunFullTriggersOnSubStep(uint64_t tickIndex) const noexcept {
    if (m_mode != aether::TPSMode::TrueHighTPS ||
        m_accelMode != aether::HighTPSAccelMode::TurboPlayerSubstep) {
        return true;
    }
    if (m_targetTPS <= kBasePhysicsTPS) return true;
    uint64_t ratio = static_cast<uint64_t>(std::max<long long>(1, std::llround(m_targetTPS / kBasePhysicsTPS)));
    return (tickIndex % ratio) == 0;
}

std::vector<SubStepSlice> TPSClock::buildInputPrecisionSlices(
    std::span<const aether::InputAction> tickActions,
    uint32_t divisor
) {
    constexpr double kBaseDt = 1.0 / kBasePhysicsTPS;
    if (divisor == 0) divisor = 1;

    bool hasSubOffsets = false;
    for (const auto& a : tickActions) {
        if (a.subOffset > 0 && a.subOffset < divisor) {
            hasSubOffsets = true;
            break;
        }
    }

    if (!hasSubOffsets) {
        SubStepSlice single{};
        single.dt = kBaseDt;
        single.actionsBeforeSlice.assign(tickActions.begin(), tickActions.end());
        return {std::move(single)};
    }

    // Sort copies by subOffset stably
    std::vector<aether::InputAction> sorted(tickActions.begin(), tickActions.end());
    std::stable_sort(sorted.begin(), sorted.end(), [divisor](const auto& lhs, const auto& rhs) {
        uint32_t l = std::min(lhs.subOffset, divisor - 1u);
        uint32_t r = std::min(rhs.subOffset, divisor - 1u);
        return l < r;
    });

    // Collect unique sorted split boundaries including 0 and divisor
    std::vector<uint32_t> bounds;
    bounds.push_back(0u);
    for (const auto& a : sorted) {
        uint32_t clamped = std::min(a.subOffset, divisor - 1u);
        if (clamped > bounds.back()) {
            bounds.push_back(clamped);
        }
    }
    bounds.push_back(divisor);

    std::vector<SubStepSlice> slices;
    slices.reserve(bounds.size() - 1);

    size_t actIdx = 0;
    double usedDt = 0.0;
    for (size_t i = 0; i + 1 < bounds.size(); ++i) {
        uint32_t bStart = bounds[i];
        uint32_t bEnd = bounds[i + 1];
        SubStepSlice slice{};
        while (actIdx < sorted.size() && std::min(sorted[actIdx].subOffset, divisor - 1u) == bStart) {
            slice.actionsBeforeSlice.push_back(sorted[actIdx]);
            ++actIdx;
        }
        if (i + 2 == bounds.size()) {
            // Exact conservation: sum(dt_k) == 1/240
            slice.dt = std::max(0.0, kBaseDt - usedDt);
        } else {
            slice.dt = kBaseDt * (static_cast<double>(bEnd - bStart) / static_cast<double>(divisor));
            usedDt += slice.dt;
        }
        slices.push_back(std::move(slice));
    }

    return slices;
}

void TPSClock::setCurrentTick(uint64_t tick, double accumulatorSec) noexcept {
    m_currentTick = tick;
    m_accumulatedTicks = (std::isfinite(accumulatorSec) && accumulatorSec > 0.0)
        ? accumulatorSec * effectiveTPS()
        : 0.0;
}

} // namespace aether::engine
