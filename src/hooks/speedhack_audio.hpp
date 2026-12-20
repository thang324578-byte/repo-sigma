// src/hooks/speedhack_audio.hpp
// C++23 / Geode v6 / FMOD audio speed sync & RAII pitch preservation / GD 2.209 Android

#pragma once

#include <Geode/Geode.hpp>

namespace aether::hooks {

class SpeedhackAudio {
public:
    static SpeedhackAudio& get() noexcept;

    void apply(double speedMultiplier, bool syncAudio, bool preservePitch);
    void releaseDsp();

private:
    SpeedhackAudio() = default;

    FMOD::DSP* m_pitchShiftDsp = nullptr;
    bool       m_dspAttached = false;
    float      m_lastPitch = 1.0f;
};

} // namespace aether::hooks
