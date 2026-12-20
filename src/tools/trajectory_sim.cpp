// src/tools/trajectory_sim.cpp
// C++23 / portable core / Trajectory horizon planner & activation rollback log / AetherBot

#include "tools/trajectory_sim.hpp"

#include <algorithm>
#include <cmath>

namespace aether::tools {

void ActivationRollbackLog::record(uintptr_t objectKey, bool prevIsActivated, bool prevP1, bool prevP2) {
    if (m_seen.insert(objectKey).second) {
        m_entries.push_back(ActivationEntry{objectKey, prevIsActivated, prevP1, prevP2});
    }
}

std::vector<ActivationEntry> ActivationRollbackLog::drainForRestore() {
    std::vector<ActivationEntry> out;
    out.swap(m_entries);
    m_seen.clear();
    return out;
}

void ActivationRollbackLog::clear() noexcept {
    m_entries.clear();
    m_seen.clear();
}

uint32_t computeTrajectoryHorizonSteps(
    TPSMode mode,
    double targetTPS,
    double requestedHorizonSec,
    double budgetMs
) noexcept {
    double horizon = std::isfinite(requestedHorizonSec) ? std::clamp(requestedHorizonSec, 0.25, 2.0) : 0.5;
    double budget = (std::isfinite(budgetMs) && budgetMs > 0.1) ? budgetMs : 1.5;

    // Conservative mobile ARM cost ~4us per shadow PlayerObject step -> ~375 steps per 1.5ms (capped at 480)
    uint32_t budgetCap = static_cast<uint32_t>(std::clamp(std::llround(budget * 250.0), 60ll, 480ll));

    double simHz = (mode == TPSMode::InputPrecision || !std::isfinite(targetTPS) || targetTPS < 60.0)
        ? 240.0
        : targetTPS;

    double rawSteps = horizon * simHz;
    if (!std::isfinite(rawSteps) || rawSteps < 1.0) return 60u;
    if (rawSteps > static_cast<double>(budgetCap)) return budgetCap;
    return static_cast<uint32_t>(std::llround(rawSteps));
}

} // namespace aether::tools
