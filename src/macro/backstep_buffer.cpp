// src/macro/backstep_buffer.cpp
// C++23 / portable core / Two-tier Ring-Buffer + Trigger-Safe Checkpoint Rewind planner / AetherBot

#include "macro/backstep_buffer.hpp"

#include <algorithm>

namespace aether::macro {

void BackstepBuffer::configure(size_t capacity, bool triggerSafeMode) {
    size_t clamped = std::clamp<size_t>(capacity, 1u, 600u);
    if (m_ring.size() != clamped) {
        m_ring.clear();
        m_ring.resize(clamped);
        m_head = 0;
        m_count = 0;
    }
    m_triggerSafeMode = triggerSafeMode;
}

void BackstepBuffer::clear() noexcept {
    m_head = 0;
    m_count = 0;
}

void BackstepBuffer::pushStep(const ExtendedCheckpointState& state) {
    if (m_ring.empty()) {
        configure(240, m_triggerSafeMode);
    }
    m_ring[m_head] = state;
    m_head = (m_head + 1u) % m_ring.size();
    if (m_count < m_ring.size()) {
        ++m_count;
    }
}

BackstepPlan BackstepBuffer::planBackstep(
    uint64_t currentTick,
    uint64_t stride,
    std::span<const std::pair<uintptr_t, uint64_t>> availableCheckpoints
) const noexcept {
    BackstepPlan plan{};
    uint64_t safeStride = (stride == 0) ? 1ull : stride;
    uint64_t targetTick = (currentTick > safeStride) ? (currentTick - safeStride) : 0ull;
    plan.targetTick = targetTick;

    // Tier 1: Fast ring-buffer restore when triggerSafeMode is OFF and exact tick exists in ring
    if (!m_triggerSafeMode && m_count > 0 && !m_ring.empty()) {
        for (size_t i = 0; i < m_count; ++i) {
            size_t idx = (m_head + m_ring.size() - 1u - i) % m_ring.size();
            if (m_ring[idx].tick == targetTick) {
                plan.kind = BackstepKind::Tier1RingRestore;
                plan.ringState = m_ring[idx];
                return plan;
            }
        }
    }

    // Tier 2: Trigger-Safe Checkpoint Rewind — pick latest checkpoint with tick <= targetTick
    bool foundCp = false;
    uintptr_t bestKey = 0;
    uint64_t bestTick = 0;
    for (const auto& [key, cpTick] : availableCheckpoints) {
        if (cpTick <= targetTick && (!foundCp || cpTick >= bestTick)) {
            foundCp = true;
            bestKey = key;
            bestTick = cpTick;
        }
    }

    if (foundCp) {
        plan.kind = BackstepKind::Tier2CheckpointRewind;
        plan.checkpointKey = bestKey;
        plan.checkpointTick = bestTick;
        return plan;
    }

    // Fallback: replay silently from tick 0
    plan.kind = BackstepKind::ResetToStart;
    return plan;
}

} // namespace aether::macro
