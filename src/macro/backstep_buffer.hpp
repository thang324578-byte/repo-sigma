// src/macro/backstep_buffer.hpp
// C++23 / portable core / Two-tier Ring-Buffer + Trigger-Safe Checkpoint Rewind planner / AetherBot

#pragma once

#include "macro/macro_engine.hpp"

#include <cstddef>
#include <cstdint>
#include <span>
#include <utility>
#include <vector>

namespace aether::macro {

enum class BackstepKind : uint8_t {
    None = 0,
    Tier1RingRestore = 1,
    Tier2CheckpointRewind = 2,
    ResetToStart = 3,
};

struct BackstepPlan {
    BackstepKind            kind = BackstepKind::None;
    uint64_t                targetTick = 0;
    uintptr_t               checkpointKey = 0;
    uint64_t                checkpointTick = 0;
    ExtendedCheckpointState ringState{};
};

class BackstepBuffer {
public:
    void   configure(size_t capacity, bool triggerSafeMode);
    void   clear() noexcept;
    void   pushStep(const ExtendedCheckpointState& state);
    size_t size() const noexcept { return m_count; }
    size_t capacity() const noexcept { return m_ring.size(); }
    bool   isTriggerSafeMode() const noexcept { return m_triggerSafeMode; }

    BackstepPlan planBackstep(
        uint64_t currentTick,
        uint64_t stride,
        std::span<const std::pair<uintptr_t, uint64_t>> availableCheckpoints
    ) const noexcept;

private:
    std::vector<ExtendedCheckpointState> m_ring;
    size_t                               m_head = 0;
    size_t                               m_count = 0;
    bool                                 m_triggerSafeMode = true;
};

} // namespace aether::macro
