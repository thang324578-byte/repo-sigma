// src/tools/trajectory_sim.hpp
// C++23 / portable core / Trajectory horizon planner & activation rollback log / AetherBot

#pragma once

#include "macro/macro_types.hpp"

#include <cstdint>
#include <unordered_set>
#include <vector>

namespace aether::tools {

struct ActivationEntry {
    uintptr_t objectKey = 0;
    bool      prevIsActivated = false;
    bool      prevActivatedP1 = false;
    bool      prevActivatedP2 = false;
};

class ActivationRollbackLog {
public:
    void record(uintptr_t objectKey, bool prevIsActivated, bool prevP1, bool prevP2);
    std::vector<ActivationEntry> drainForRestore();
    void clear() noexcept;
    [[nodiscard]] size_t size() const noexcept { return m_entries.size(); }

private:
    std::unordered_set<uintptr_t> m_seen;
    std::vector<ActivationEntry>  m_entries;
};

uint32_t computeTrajectoryHorizonSteps(
    TPSMode mode,
    double targetTPS,
    double requestedHorizonSec,
    double budgetMs = 1.5
) noexcept;

} // namespace aether::tools
