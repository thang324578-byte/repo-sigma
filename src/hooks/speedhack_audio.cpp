// src/hooks/speedhack_audio.cpp
// C++23 / Geode v6 / FMOD audio speed sync & RAII pitch preservation / GD 2.209 Android

#include "hooks/speedhack_audio.hpp"
#include "state/bot_runtime.hpp"

#include <Geode/modify/FMODAudioEngine.hpp>
#include <algorithm>
#include <cmath>

using namespace geode::prelude;

namespace aether::hooks {

SpeedhackAudio& SpeedhackAudio::get() noexcept {
    static SpeedhackAudio inst;
    return inst;
}

void SpeedhackAudio::releaseDsp() {
    auto* fmod = FMODAudioEngine::sharedEngine();
    if (m_pitchShiftDsp) {
        if (m_dspAttached && fmod && fmod->m_backgroundMusicChannel) {
            fmod->m_backgroundMusicChannel->removeDSP(m_pitchShiftDsp);
        }
        m_pitchShiftDsp->release();
        m_pitchShiftDsp = nullptr;
    }
    m_dspAttached = false;

    if (fmod && fmod->m_backgroundMusicChannel) {
        fmod->m_backgroundMusicChannel->setPitch(1.0f);
    }
    m_lastPitch = 1.0f;
}

void SpeedhackAudio::apply(double speedMultiplier, bool syncAudio, bool preservePitch) {
    auto* fmod = FMODAudioEngine::sharedEngine();
    if (!fmod || !fmod->m_backgroundMusicChannel) return;

    float clamped = static_cast<float>(std::clamp(speedMultiplier, 0.05, 5.0));
    float targetPitch = syncAudio ? clamped : 1.0f;

    if (std::fabs(targetPitch - m_lastPitch) > 1e-4f) {
        fmod->m_backgroundMusicChannel->setPitch(targetPitch);
        m_lastPitch = targetPitch;
    }

    bool needComp = syncAudio && preservePitch && std::fabs(clamped - 1.0f) > 1e-3f;
    if (needComp && fmod->m_system) {
        if (!m_pitchShiftDsp) {
            if (fmod->m_system->createDSPByType(FMOD_DSP_TYPE_PITCHSHIFT, &m_pitchShiftDsp) != FMOD_OK) {
                m_pitchShiftDsp = nullptr;
                return;
            }
        }
        if (m_pitchShiftDsp && !m_dspAttached) {
            if (fmod->m_backgroundMusicChannel->addDSP(0, m_pitchShiftDsp) == FMOD_OK) {
                m_dspAttached = true;
            }
        }
        if (m_pitchShiftDsp && m_dspAttached) {
            float invPitch = std::clamp(1.0f / clamped, 0.5f, 2.0f);
            m_pitchShiftDsp->setParameterFloat(FMOD_DSP_PITCHSHIFT_PITCH, invPitch);
        }
    } else if (m_dspAttached && m_pitchShiftDsp) {
        fmod->m_backgroundMusicChannel->removeDSP(m_pitchShiftDsp);
        m_dspAttached = false;
    }
}

} // namespace aether::hooks

class $modify(AetherFMODAudioEngine, FMODAudioEngine) {
    void update(float dt) {
        FMODAudioEngine::update(dt);
        auto& rt = aether::BotRuntime::get();
        if (rt.activePlayLayer() != nullptr) {
            const auto& cfg = rt.config();
            double effSpeed = rt.isSteppingPaused() ? 0.05 : cfg.speedhack;
            aether::hooks::SpeedhackAudio::get().apply(effSpeed, cfg.syncAudioSpeed, cfg.preserveAudioPitch);
        }
    }
};
