// src/tools/safe_mode_state.hpp
// C++23 / portable core / Per-attempt latched Auto-Safe Mode state machine / AetherBot

#pragma once

#include "macro/macro_types.hpp"

namespace aether::tools {

struct SafeModeInputs {
    bool    recording = false;
    bool    playing = false;
    bool    usedFrameStepper = false;
    TPSMode tpsMode = TPSMode::InputPrecision;
    double  targetTPS = 240.0;
    double  speedhack = 1.0;
    bool    trajectoryEnabled = false;
    bool    hitboxEnabled = false;
    bool    forceSafeMode = false;
};

class SafeModeState {
public:
    bool evaluate(const SafeModeInputs& inputs) noexcept;
    void onCleanReset(const SafeModeInputs& inputs) noexcept;

    [[nodiscard]] bool isActive() const noexcept { return m_active; }
    [[nodiscard]] bool isLatched() const noexcept { return m_latched; }

    [[nodiscard]] static bool isAnyFeatureEngaged(const SafeModeInputs& inputs) noexcept;

private:
    bool m_active = false;
    bool m_latched = false;
};

} // namespace aether::tools
