// src/state/bot_runtime.hpp
// C++23 / Geode v6 runtime singleton / owns portable cores + asp::fs persistence / GD 2.209 Android

#pragma once

#include "engine/decimation_guard.hpp"
#include "engine/tps_clock.hpp"
#include "formats/codec_registry.hpp"
#include "macro/backstep_buffer.hpp"
#include "macro/macro_engine.hpp"
#include "state/bot_config.hpp"
#include "tools/safe_mode_state.hpp"
#include "tools/trajectory_sim.hpp"
#include "ui/editor_viewmodel.hpp"

#include <Geode/Geode.hpp>
#include <chrono>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace aether {

struct SavedMacroEntry {
    std::string          name;
    asp::fs::Path        path;
    formats::MacroFormat format = formats::MacroFormat::Abm;
};

class BotRuntime {
public:
    static BotRuntime& get() noexcept;

    void initialize();
    void loadConfigFromDisk();
    void saveConfigToDisk();

    BotConfig&               config() noexcept { return m_config; }
    const BotConfig&         config() const noexcept { return m_config; }
    void                     applyConfig(const BotConfig& next);

    engine::TPSClock&        clock() noexcept { return m_clock; }
    macro::MacroEngine&      macroEngine() noexcept { return m_macroEngine; }
    macro::BackstepBuffer&   backstepBuffer() noexcept { return m_backstepBuffer; }
    tools::SafeModeState&    safeMode() noexcept { return m_safeMode; }
    tools::ActivationRollbackLog& trajectoryRollback() noexcept { return m_trajectoryRollback; }
    ui::EditorViewModel&     editorModel() noexcept { return m_editorModel; }

    // Frame Stepper state
    bool     isSteppingPaused() const noexcept { return m_steppingPaused; }
    void     setSteppingPaused(bool paused) noexcept;
    void     toggleSteppingPaused() noexcept { setSteppingPaused(!m_steppingPaused); }
    void     requestStepForward();
    void     requestStepBackward();
    uint64_t consumePendingForwardSteps() noexcept;
    bool     consumePendingBackwardRequest() noexcept;
    void     setRewindFastForwardTarget(uint64_t targetTick) noexcept;
    bool     isRewindFastForwarding() const noexcept { return m_rewindFastForwarding; }
    uint64_t rewindTargetTick() const noexcept { return m_rewindTargetTick; }
    void     finishRewindFastForward() noexcept;

    // Mobile thumb hold latches (P1 & P2 Jump/Left/Right)
    uint8_t  latchedHeldMask() const noexcept { return m_latchedHeldMask; }
    bool     isButtonLatched(uint8_t player, PlayerButton btn) const noexcept;
    void     toggleLatch(uint8_t player, PlayerButton btn) noexcept;
    void     clearLatches() noexcept { m_latchedHeldMask = 0u; }

    // Physical touch held tracking for Practice Fix reconciliation
    void     setPhysicalButtonState(uint8_t player, PlayerButton btn, bool down) noexcept;
    uint8_t  effectiveHeldMask() const noexcept { return static_cast<uint8_t>(m_physicalHeldMask | m_latchedHeldMask); }

    // Sub-tick monotonic capture window for InputPrecision (up to 1M+ Hz)
    void     markFrameStart() noexcept;
    uint32_t computeCurrentSubOffset() const noexcept;

    // Runtime guards & telemetry
    bool     isInjectingInput() const noexcept { return m_injectingInput; }
    void     setInjectingInput(bool v) noexcept { m_injectingInput = v; }
    bool     isInTrajectorySim() const noexcept { return m_inTrajectorySim; }
    void     setInTrajectorySim(bool v) noexcept { m_inTrajectorySim = v; }
    bool     isCpuThrottled() const noexcept { return m_cpuThrottled; }
    double   liveEffectiveSpeedRatio() const noexcept { return m_effectiveSpeedRatio; }
    void     setFrameTelemetry(bool throttled, double effectiveSpeed) noexcept {
        m_cpuThrottled = throttled;
        m_effectiveSpeedRatio = effectiveSpeed;
    }

    // Mid-level playback TPS auto-lock / restore
    void     lockPlaybackTPSFromMacro();
    void     restoreUserTPSAfterPlayback();

    // Auto-Safe Mode refresh
    bool     refreshSafeMode() noexcept;
    void     onLevelCleanReset();
    void     onLevelExit();

    // Macro persistence via Geode v6 asp::fs (atomic .tmp -> rename)
    asp::fs::Path                   macrosDir() const;
    std::vector<SavedMacroEntry>    listSavedMacros() const;
    formats::CodecResult<asp::fs::Path> saveMacroAtomic(
        const std::string& baseName,
        formats::MacroFormat fmt = formats::MacroFormat::Abm,
        const formats::ExportOptions& opts = {},
        std::string* outWarning = nullptr
    );
    formats::CodecResult<void>      loadMacroFromPath(const asp::fs::Path& path);

    // Optional UI notification hook (e.g., toast banner in ControlHub)
    std::string lastStatusMessage() const { return m_lastStatusMessage; }
    void        setStatusMessage(std::string msg) { m_lastStatusMessage = std::move(msg); }

    // Active PlayLayer tracking (non-owning, cleared on PlayLayer exit)
    void        setActivePlayLayer(PlayLayer* pl) noexcept { m_playLayer = pl; }
    PlayLayer*  activePlayLayer() const noexcept { return m_playLayer; }

private:
    BotRuntime() = default;

    static std::string sanitizeFilename(std::string_view raw);

    BotConfig                     m_config{};
    engine::TPSClock              m_clock{};
    macro::MacroEngine            m_macroEngine{};
    macro::BackstepBuffer         m_backstepBuffer{};
    tools::SafeModeState          m_safeMode{};
    tools::ActivationRollbackLog  m_trajectoryRollback{};
    ui::EditorViewModel           m_editorModel{};

    // Saved user TPS before Playback auto-lock
    bool             m_playbackTpsLocked = false;
    TPSMode          m_savedUserTpsMode = TPSMode::InputPrecision;
    HighTPSAccelMode m_savedUserAccelMode = HighTPSAccelMode::Decimation;
    double           m_savedUserTPS = 240.0;
    uint32_t         m_savedUserSubDiv = 4167u;

    bool     m_steppingPaused = false;
    bool     m_usedStepperThisAttempt = false;
    uint64_t m_pendingForwardSteps = 0;
    bool     m_pendingBackwardStep = false;
    bool     m_rewindFastForwarding = false;
    uint64_t m_rewindTargetTick = 0;

    uint8_t  m_latchedHeldMask = 0u;
    uint8_t  m_physicalHeldMask = 0u;

    std::chrono::steady_clock::time_point m_frameStartTp{};
    double   m_lastFrameWallSec = 1.0 / 60.0;

    bool     m_injectingInput = false;
    bool     m_inTrajectorySim = false;
    bool     m_cpuThrottled = false;
    double   m_effectiveSpeedRatio = 1.0;

    std::string m_lastStatusMessage;
    PlayLayer*  m_playLayer = nullptr;
};

} // namespace aether
