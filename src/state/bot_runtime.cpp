// src/state/bot_runtime.cpp
// C++23 / Geode v6 runtime singleton / asp::fs atomic persistence / GD 2.209 Android

#include "state/bot_runtime.hpp"

#include <asp/fs/fs.hpp>
#include <algorithm>
#include <cmath>

using namespace geode::prelude;

namespace aether {

BotRuntime& BotRuntime::get() noexcept {
    static BotRuntime instance;
    return instance;
}

void BotRuntime::initialize() {
    loadConfigFromDisk();
    m_editorModel.bind(&m_macroEngine.mutableMacro());
    applyConfig(m_config);
    (void)asp::fs::createDirAll(macrosDir());
}

asp::fs::Path BotRuntime::macrosDir() const {
    return Mod::get()->getSaveDir() / "macros";
}

void BotRuntime::loadConfigFromDisk() {
    asp::fs::Path cfgPath = Mod::get()->getSaveDir() / "aetherbot_config.cfg";
    if (!cfgPath.exists()) {
        m_config = sanitizeConfig(BotConfig{});
        m_config.forceSafeMode = Mod::get()->getSettingValue<bool>("force-safe-mode");
        return;
    }
    auto bytesRes = asp::fs::read(cfgPath);
    if (bytesRes) {
        auto bytes = bytesRes.unwrap();
        std::string_view sv(reinterpret_cast<const char*>(bytes.data()), bytes.size());
        m_config = parseConfigText(sv);
    } else {
        m_config = sanitizeConfig(BotConfig{});
    }
    if (Mod::get()->getSettingValue<bool>("force-safe-mode")) {
        m_config.forceSafeMode = true;
    }
}

void BotRuntime::saveConfigToDisk() {
    asp::fs::Path dir = Mod::get()->getSaveDir();
    (void)asp::fs::createDirAll(dir);
    asp::fs::Path tmpPath = dir / "aetherbot_config.cfg.tmp";
    asp::fs::Path finalPath = dir / "aetherbot_config.cfg";

    std::string text = serializeConfigText(m_config);
    if (asp::fs::write(tmpPath, std::string_view(text)).isErr()) {
        return;
    }
    (void)asp::fs::rename(tmpPath, finalPath);
}

void BotRuntime::applyConfig(const BotConfig& next) {
    bool tpsChanged = (next.tpsMode != m_config.tpsMode) ||
                      (next.accelMode != m_config.accelMode) ||
                      (std::fabs(next.targetTPS - m_config.targetTPS) > 1e-6) ||
                      (next.subTickDivisor != m_config.subTickDivisor);

    m_config = sanitizeConfig(next);
    m_clock.configure(
        m_config.tpsMode,
        m_config.accelMode,
        m_config.targetTPS,
        m_config.subTickDivisor,
        m_config.cpuBudgetMs,
        m_config.lockDeltaTicksPerFrame
    );
    m_backstepBuffer.configure(m_config.backstepBufferSize, m_config.triggerSafeBackstep);

    if (tpsChanged && m_macroEngine.mode() == macro::BotMode::Recording && m_playLayer != nullptr) {
        m_macroEngine.recordTPSChange(TPSChangeEvent{
            .tick = m_clock.currentTick(),
            .mode = m_config.tpsMode,
            .accelMode = m_config.accelMode,
            .targetTPS = m_config.targetTPS,
            .subTickDivisor = m_config.subTickDivisor,
        });
    }

    refreshSafeMode();
}

void BotRuntime::setSteppingPaused(bool paused) noexcept {
    m_steppingPaused = paused;
    if (paused) {
        m_usedStepperThisAttempt = true;
        refreshSafeMode();
    }
}

void BotRuntime::requestStepForward() {
    setSteppingPaused(true);
    m_pendingForwardSteps += resolveStepStride(m_config.stepStride, m_clock.effectiveTPS());
}

void BotRuntime::requestStepBackward() {
    setSteppingPaused(true);
    m_pendingBackwardStep = true;
}

uint64_t BotRuntime::consumePendingForwardSteps() noexcept {
    uint64_t n = m_pendingForwardSteps;
    m_pendingForwardSteps = 0;
    return n;
}

bool BotRuntime::consumePendingBackwardRequest() noexcept {
    bool r = m_pendingBackwardStep;
    m_pendingBackwardStep = false;
    return r;
}

void BotRuntime::setRewindFastForwardTarget(uint64_t targetTick) noexcept {
    m_rewindFastForwarding = true;
    m_rewindTargetTick = targetTick;
}

void BotRuntime::finishRewindFastForward() noexcept {
    m_rewindFastForwarding = false;
    m_rewindTargetTick = 0;
}

bool BotRuntime::isButtonLatched(uint8_t player, PlayerButton btn) const noexcept {
    return (m_latchedHeldMask & held_mask::bitFor(player, btn)) != 0u;
}

void BotRuntime::toggleLatch(uint8_t player, PlayerButton btn) noexcept {
    m_latchedHeldMask ^= held_mask::bitFor(player, btn);
}

void BotRuntime::setPhysicalButtonState(uint8_t player, PlayerButton btn, bool down) noexcept {
    uint8_t bit = held_mask::bitFor(player, btn);
    if (down) {
        m_physicalHeldMask |= bit;
    } else {
        m_physicalHeldMask &= static_cast<uint8_t>(~bit);
    }
}

void BotRuntime::markFrameStart() noexcept {
    auto now = std::chrono::steady_clock::now();
    if (m_frameStartTp.time_since_epoch().count() != 0) {
        double dt = std::chrono::duration<double>(now - m_frameStartTp).count();
        if (dt > 1e-5 && dt < 0.2) {
            m_lastFrameWallSec = dt;
        }
    }
    m_frameStartTp = now;
}

uint32_t BotRuntime::computeCurrentSubOffset() const noexcept {
    if (m_clock.mode() != TPSMode::InputPrecision) return 0u;
    uint32_t div = m_clock.subTickDivisor();
    if (div <= 1u || m_frameStartTp.time_since_epoch().count() == 0) return 0u;

    auto now = std::chrono::steady_clock::now();
    double elapsed = std::chrono::duration<double>(now - m_frameStartTp).count();
    constexpr double kBaseStep = 1.0 / 240.0;
    double frac = std::fmod(std::max(0.0, elapsed) * m_config.speedhack, kBaseStep) / kBaseStep;
    uint32_t offset = static_cast<uint32_t>(std::floor(frac * static_cast<double>(div)));
    return std::min(offset, div - 1u);
}

void BotRuntime::lockPlaybackTPSFromMacro() {
    if (m_playbackTpsLocked) return;
    m_savedUserTpsMode = m_config.tpsMode;
    m_savedUserAccelMode = m_config.accelMode;
    m_savedUserTPS = m_config.targetTPS;
    m_savedUserSubDiv = m_config.subTickDivisor;
    m_playbackTpsLocked = true;

    const auto& meta = m_macroEngine.macro().metadata;
    m_clock.configure(
        meta.initialTpsMode,
        meta.initialAccelMode,
        meta.initialTPS,
        meta.initialSubTickDivisor,
        m_config.cpuBudgetMs,
        m_config.lockDeltaTicksPerFrame
    );
}

void BotRuntime::restoreUserTPSAfterPlayback() {
    if (!m_playbackTpsLocked) return;
    m_playbackTpsLocked = false;
    m_clock.configure(
        m_savedUserTpsMode,
        m_savedUserAccelMode,
        m_savedUserTPS,
        m_savedUserSubDiv,
        m_config.cpuBudgetMs,
        m_config.lockDeltaTicksPerFrame
    );
}

bool BotRuntime::refreshSafeMode() noexcept {
    tools::SafeModeInputs in{};
    in.recording = (m_macroEngine.mode() == macro::BotMode::Recording);
    in.playing = (m_macroEngine.mode() == macro::BotMode::Playing);
    in.usedFrameStepper = m_usedStepperThisAttempt || m_steppingPaused;
    in.tpsMode = m_clock.mode();
    in.targetTPS = m_clock.effectiveTPS();
    in.speedhack = m_config.speedhack;
    in.trajectoryEnabled = m_config.trajectoryEnabled;
    in.hitboxEnabled = (m_config.hitboxMode != HitboxDisplayMode::Off);
    in.forceSafeMode = m_config.forceSafeMode;
    return m_safeMode.evaluate(in);
}

void BotRuntime::onLevelCleanReset() {
    m_usedStepperThisAttempt = false;
    m_steppingPaused = false;
    m_pendingForwardSteps = 0;
    m_pendingBackwardStep = false;
    m_rewindFastForwarding = false;
    m_latchedHeldMask = 0u;
    m_physicalHeldMask = 0u;
    m_backstepBuffer.clear();
    m_clock.reset();
    engine::DecimationState::get().reset();
    m_macroEngine.onLevelReset();

    if (m_macroEngine.mode() == macro::BotMode::Playing) {
        lockPlaybackTPSFromMacro();
    } else {
        restoreUserTPSAfterPlayback();
    }

    tools::SafeModeInputs in{};
    in.recording = (m_macroEngine.mode() == macro::BotMode::Recording);
    in.playing = (m_macroEngine.mode() == macro::BotMode::Playing);
    in.usedFrameStepper = false;
    in.tpsMode = m_clock.mode();
    in.targetTPS = m_clock.effectiveTPS();
    in.speedhack = m_config.speedhack;
    in.trajectoryEnabled = m_config.trajectoryEnabled;
    in.hitboxEnabled = (m_config.hitboxMode != HitboxDisplayMode::Off);
    in.forceSafeMode = m_config.forceSafeMode;
    m_safeMode.onCleanReset(in);
}

void BotRuntime::onLevelExit() {
    m_playLayer = nullptr;
    m_steppingPaused = false;
    m_pendingForwardSteps = 0;
    m_pendingBackwardStep = false;
    m_rewindFastForwarding = false;
    m_latchedHeldMask = 0u;
    m_physicalHeldMask = 0u;
    m_backstepBuffer.clear();
    m_macroEngine.clearCheckpoints();
    m_trajectoryRollback.clear();
    engine::DecimationState::get().reset();
    restoreUserTPSAfterPlayback();
    saveConfigToDisk();
}

std::string BotRuntime::sanitizeFilename(std::string_view raw) {
    std::string out;
    out.reserve(raw.size());
    for (char c : raw) {
        bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                  (c >= '0' && c <= '9') || c == '_' || c == '-' || c == ' ';
        out.push_back(ok ? c : '_');
    }
    if (out.empty()) out = "untitled_macro";
    return out;
}

std::vector<SavedMacroEntry> BotRuntime::listSavedMacros() const {
    std::vector<SavedMacroEntry> list;
    auto dir = macrosDir();
    auto iterRes = asp::fs::iterDir(dir);
    if (!iterRes) return list;

    for (auto entryRes : iterRes.unwrap()) {
        if (!entryRes) continue;
        auto& entry = entryRes.unwrap();
        if (!entry.isFile()) continue;

        // Geode v6 asp::fs::Path::extension() returns std::optional<std::string_view> WITHOUT leading dot
        auto extOpt = entry.path.extension();
        if (!extOpt) continue;
        auto fmtOpt = formats::formatFromExtension(*extOpt);
        if (!fmtOpt) continue;

        auto fnameOpt = entry.path.filename();
        std::string displayName = fnameOpt ? std::string(fnameOpt->string()) : std::string(entry.path.string());

        list.push_back(SavedMacroEntry{
            .name = std::move(displayName),
            .path = entry.path,
            .format = *fmtOpt,
        });
    }
    std::sort(list.begin(), list.end(), [](const auto& a, const auto& b) {
        return a.name < b.name;
    });
    return list;
}

formats::CodecResult<asp::fs::Path> BotRuntime::saveMacroAtomic(
    const std::string& baseName,
    formats::MacroFormat fmt,
    const formats::ExportOptions& opts,
    std::string* outWarning
) {
    auto dir = macrosDir();
    if (asp::fs::createDirAll(dir).isErr()) {
        return std::unexpected("failed to create macros directory");
    }

    auto encoded = formats::encodeByFormat(fmt, m_macroEngine.macro(), opts);
    if (!encoded) {
        return std::unexpected(encoded.error());
    }
    if (outWarning) {
        *outWarning = encoded->warning;
    }

    std::string safe = sanitizeFilename(baseName);
    std::string ext = formats::extensionForFormat(fmt);
    asp::fs::Path finalPath = dir / (safe + "." + ext);
    asp::fs::Path tmpPath = dir / (safe + "." + ext + ".tmp");

    if (asp::fs::write(tmpPath, std::span<const uint8_t>(encoded->bytes)).isErr()) {
        (void)asp::fs::removeFile(tmpPath);
        return std::unexpected("failed writing macro bytes to temp file");
    }

    if (asp::fs::rename(tmpPath, finalPath).isErr()) {
        (void)asp::fs::removeFile(tmpPath);
        return std::unexpected("failed atomic rename of macro file");
    }

    setStatusMessage("Saved " + safe + "." + ext);
    return finalPath;
}

formats::CodecResult<void> BotRuntime::loadMacroFromPath(const asp::fs::Path& path) {
    auto extOpt = path.extension();
    if (!extOpt) {
        return std::unexpected("macro file has no extension");
    }
    auto fmtOpt = formats::formatFromExtension(*extOpt);
    if (!fmtOpt) {
        return std::unexpected("unsupported macro extension (expected abm, gdr2, or slc)");
    }

    auto bytesRes = asp::fs::read(path);
    if (!bytesRes) {
        return std::unexpected("failed to read macro file from disk");
    }
    auto bytes = bytesRes.unwrap();
    auto decoded = formats::decodeByFormat(*fmtOpt, bytes);
    if (!decoded) {
        return std::unexpected(decoded.error());
    }

    m_macroEngine.loadMacro(std::move(*decoded));
    m_editorModel.bind(&m_macroEngine.mutableMacro());
    auto fnameOpt = path.filename();
    std::string displayName = fnameOpt ? std::string(fnameOpt->string()) : std::string(path.string());
    setStatusMessage("Loaded " + displayName);
    return {};
}

} // namespace aether
