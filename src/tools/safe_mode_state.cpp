// src/tools/safe_mode_state.cpp
// C++23 / portable core / Per-attempt latched Auto-Safe Mode state machine / AetherBot

#include "tools/safe_mode_state.hpp"

#include <cmath>

namespace aether::tools {

bool SafeModeState::isAnyFeatureEngaged(const SafeModeInputs& inputs) noexcept {
    if (inputs.recording || inputs.playing || inputs.usedFrameStepper) return true;
    if (inputs.forceSafeMode || inputs.trajectoryEnabled || inputs.hitboxEnabled) return true;
    if (inputs.tpsMode == TPSMode::TrueHighTPS) return true;
    if (std::fabs(inputs.targetTPS - 240.0) > 1e-6) return true;
    if (std::fabs(inputs.speedhack - 1.0) > 1e-6) return true;
    return false;
}

bool SafeModeState::evaluate(const SafeModeInputs& inputs) noexcept {
    if (isAnyFeatureEngaged(inputs)) {
        m_latched = true;
    }
    m_active = m_latched;
    return m_active;
}

void SafeModeState::onCleanReset(const SafeModeInputs& inputs) noexcept {
    m_latched = isAnyFeatureEngaged(inputs);
    m_active = m_latched;
}

} // namespace aether::tools
