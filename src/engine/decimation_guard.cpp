// src/engine/decimation_guard.cpp
// C++23 / portable core / RAII Decimation & ModifiedDelta bypass guards / AetherBot

#include "engine/decimation_guard.hpp"

namespace aether::engine {

DecimationState& DecimationState::get() noexcept {
    static DecimationState instance;
    return instance;
}

void DecimationState::reset() noexcept {
    m_inIntermediateStep = false;
    m_bypassModifiedDelta = false;
    m_cameraTriggerActive = false;
    m_hasVisibilityOrigin = false;
    m_lastVisX = 0.0f;
    m_lastVisY = 0.0f;
}

bool DecimationState::shouldSkipCamera() const noexcept {
    return m_inIntermediateStep && !m_cameraTriggerActive;
}

bool DecimationState::shouldSkipVisibility(float playerX, float playerY) const noexcept {
    if (!m_inIntermediateStep) return false;
    if (!m_hasVisibilityOrigin) return false;
    float dx = playerX - m_lastVisX;
    float dy = playerY - m_lastVisY;
    float distSq = dx * dx + dy * dy;
    return distSq < (kVisibilitySafetyDistance * kVisibilitySafetyDistance);
}

bool DecimationState::shouldSkipCosmeticVisuals() const noexcept {
    return m_inIntermediateStep;
}

void DecimationState::recordVisibilityRefresh(float playerX, float playerY) noexcept {
    m_hasVisibilityOrigin = true;
    m_lastVisX = playerX;
    m_lastVisY = playerY;
}

DecimationScope::DecimationScope(bool active) noexcept {
    auto& st = DecimationState::get();
    m_prev = st.m_inIntermediateStep;
    st.m_inIntermediateStep = active;
}

DecimationScope::~DecimationScope() noexcept {
    DecimationState::get().m_inIntermediateStep = m_prev;
}

BypassDeltaScope::BypassDeltaScope() noexcept {
    auto& st = DecimationState::get();
    m_prev = st.m_bypassModifiedDelta;
    st.m_bypassModifiedDelta = true;
}

BypassDeltaScope::~BypassDeltaScope() noexcept {
    DecimationState::get().m_bypassModifiedDelta = m_prev;
}

} // namespace aether::engine
