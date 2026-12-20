// src/engine/decimation_guard.hpp
// C++23 / portable core / RAII Decimation & ModifiedDelta bypass guards / AetherBot

#pragma once

#include <cstdint>

namespace aether::engine {

class DecimationState {
public:
    static constexpr float kVisibilitySafetyDistance = 180.0f;

    static DecimationState& get() noexcept;

    void reset() noexcept;

    [[nodiscard]] bool isIntermediateStep() const noexcept { return m_inIntermediateStep; }
    [[nodiscard]] bool isBypassingModifiedDelta() const noexcept { return m_bypassModifiedDelta; }
    [[nodiscard]] bool isCameraTriggerActive() const noexcept { return m_cameraTriggerActive; }

    void setCameraTriggerActive(bool active) noexcept { m_cameraTriggerActive = active; }

    [[nodiscard]] bool shouldSkipCamera() const noexcept;
    [[nodiscard]] bool shouldSkipVisibility(float playerX, float playerY) const noexcept;
    [[nodiscard]] bool shouldSkipCosmeticVisuals() const noexcept;

    void recordVisibilityRefresh(float playerX, float playerY) noexcept;

private:
    friend class DecimationScope;
    friend class BypassDeltaScope;

    bool  m_inIntermediateStep = false;
    bool  m_bypassModifiedDelta = false;
    bool  m_cameraTriggerActive = false;
    bool  m_hasVisibilityOrigin = false;
    float m_lastVisX = 0.0f;
    float m_lastVisY = 0.0f;
};

class DecimationScope {
public:
    explicit DecimationScope(bool active) noexcept;
    ~DecimationScope() noexcept;

    DecimationScope(const DecimationScope&) = delete;
    DecimationScope& operator=(const DecimationScope&) = delete;

private:
    bool m_prev = false;
};

class BypassDeltaScope {
public:
    BypassDeltaScope() noexcept;
    ~BypassDeltaScope() noexcept;

    BypassDeltaScope(const BypassDeltaScope&) = delete;
    BypassDeltaScope& operator=(const BypassDeltaScope&) = delete;

private:
    bool m_prev = false;
};

} // namespace aether::engine
