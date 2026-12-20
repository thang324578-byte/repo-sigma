// src/hooks/play_layer_hooks.cpp
// C++23 / Geode v6 / PlayLayer PracticeFix, Auto-Safe Mode & lifecycle hooks / GD 2.209 Android

#include "engine/decimation_guard.hpp"
#include "hooks/speedhack_audio.hpp"
#include "hooks/visual_overlays.hpp"
#include "state/bot_runtime.hpp"

#include <Geode/modify/GJGameLevel.hpp>
#include <Geode/modify/GameStatsManager.hpp>
#include <Geode/modify/PlayLayer.hpp>

using namespace geode::prelude;

namespace aether::ui {
// Implemented in Task 9 (Touch-First Native Glass UI)
void attachOverlayToPlayLayer(PlayLayer* playLayer);
void detachOverlayFromPlayLayer(PlayLayer* playLayer);
} // namespace aether::ui

class $modify(AetherPlayLayer, PlayLayer) {
    bool init(GJGameLevel* level, bool dontCreateObjects) {
        if (!PlayLayer::init(level, dontCreateObjects)) return false;

        auto& rt = aether::BotRuntime::get();
        rt.setActivePlayLayer(this);
        if (level) {
            auto& meta = rt.macroEngine().mutableMacro().metadata;
            meta.levelId = level->m_levelID.value();
            meta.levelName = level->m_levelName;
            meta.platformer = level->isPlatformer();
        }

        rt.onLevelCleanReset();
        aether::hooks::VisualOverlays::get().attachTo(this);
        aether::ui::attachOverlayToPlayLayer(this);
        return true;
    }

    void onQuit() {
        aether::ui::detachOverlayFromPlayLayer(this);
        aether::hooks::VisualOverlays::get().detach();
        aether::hooks::SpeedhackAudio::get().releaseDsp();
        aether::BotRuntime::get().onLevelExit();
        PlayLayer::onQuit();
    }

    void onExit() {
        if (aether::BotRuntime::get().activePlayLayer() == this) {
            aether::ui::detachOverlayFromPlayLayer(this);
            aether::hooks::VisualOverlays::get().detach();
            aether::hooks::SpeedhackAudio::get().releaseDsp();
            aether::BotRuntime::get().onLevelExit();
        }
        PlayLayer::onExit();
    }

    void resetLevel() {
        auto& rt = aether::BotRuntime::get();
        PlayLayer::resetLevel();
        rt.onLevelCleanReset();
    }

    CheckpointObject* createCheckpoint() {
        auto* cp = PlayLayer::createCheckpoint();
        if (!cp) return nullptr;

        auto& rt = aether::BotRuntime::get();
        aether::macro::ExtendedCheckpointState st{};
        st.tick = rt.clock().currentTick();
        st.accumulator = rt.clock().accumulator();
        st.tpsMode = rt.clock().mode();
        st.accelMode = rt.clock().accelMode();
        st.targetTPS = rt.clock().effectiveTPS();
        st.subTickDivisor = rt.clock().subTickDivisor();
        st.heldMask = rt.effectiveHeldMask();
        st.p1 = aether::hooks::capturePlayerSnapshot(this->m_player1);
        st.hasP2 = this->m_gameState.m_isDualMode && (this->m_player2 != nullptr);
        if (st.hasP2) {
            st.p2 = aether::hooks::capturePlayerSnapshot(this->m_player2);
        }
        st.gameState = aether::hooks::captureGameStateSnapshot(this);

        rt.macroEngine().onCheckpointCreated(reinterpret_cast<uintptr_t>(cp), st);
        return cp;
    }

    void loadFromCheckpoint(CheckpointObject* cp) {
        PlayLayer::loadFromCheckpoint(cp);
        if (!cp) return;

        auto& rt = aether::BotRuntime::get();
        auto restored = rt.macroEngine().onCheckpointLoaded(
            reinterpret_cast<uintptr_t>(cp),
            rt.effectiveHeldMask()
        );
        if (!restored.found) return;

        // Overlay full Practice Fix state onto player1, player2, GJGameState & TPSClock
        aether::hooks::applyPlayerSnapshot(this->m_player1, restored.state.p1);
        if (restored.state.hasP2 && this->m_player2) {
            aether::hooks::applyPlayerSnapshot(this->m_player2, restored.state.p2);
        }
        aether::hooks::applyGameStateSnapshot(this, restored.state.gameState);

        rt.clock().configure(
            restored.state.tpsMode,
            restored.state.accelMode,
            restored.state.targetTPS,
            restored.state.subTickDivisor,
            rt.config().cpuBudgetMs,
            rt.config().lockDeltaTicksPerFrame
        );
        rt.clock().setCurrentTick(restored.state.tick, restored.state.accumulator);

        // Emit explicit press/release reconciliation edges if held fingers changed across respawn
        for (const auto& edge : restored.reconcileActions) {
            rt.setInjectingInput(true);
            this->handleButton(edge.down, static_cast<int>(edge.button), edge.player == 0);
            rt.setInjectingInput(false);
        }
    }

    void removeCheckpoint(bool first) {
        if (this->m_checkpointArray && this->m_checkpointArray->count() > 0) {
            auto* cp = static_cast<CheckpointObject*>(
                first ? this->m_checkpointArray->objectAtIndex(0)
                      : this->m_checkpointArray->lastObject()
            );
            if (cp) {
                aether::BotRuntime::get().macroEngine().onCheckpointRemoved(reinterpret_cast<uintptr_t>(cp));
            }
        }
        PlayLayer::removeCheckpoint(first);
    }

    void updateVisibility(float dt) {
        auto& ds = aether::engine::DecimationState::get();
        if (this->m_player1 && ds.shouldSkipVisibility(this->m_player1->getPositionX(), this->m_player1->getPositionY())) {
            return;
        }
        PlayLayer::updateVisibility(dt);
        if (this->m_player1) {
            ds.recordVisibilityRefresh(this->m_player1->getPositionX(), this->m_player1->getPositionY());
        }
    }

    void updateProgressbar() {
        if (aether::engine::DecimationState::get().shouldSkipCosmeticVisuals()) {
            return;
        }
        PlayLayer::updateProgressbar();
    }

    void updateAttempts() {
        if (aether::engine::DecimationState::get().shouldSkipCosmeticVisuals()) {
            return;
        }
        PlayLayer::updateAttempts();
    }

    void levelComplete() {
        auto& rt = aether::BotRuntime::get();
        if (rt.refreshSafeMode()) {
            // Suppress official completion persistence while still allowing clean non-saving end screen
            bool prevTestMode = this->m_isTestMode;
            this->m_isTestMode = true;
            PlayLayer::levelComplete();
            this->m_isTestMode = prevTestMode;
            return;
        }
        PlayLayer::levelComplete();
    }

    void showNewBest(bool newReward, int orbs, int diamonds, bool demonKey, bool noRetry, bool noTitle) {
        if (aether::BotRuntime::get().refreshSafeMode()) {
            return;
        }
        PlayLayer::showNewBest(newReward, orbs, diamonds, demonKey, noRetry, noTitle);
    }
};

// Auto-Safe Mode guards against accidental percentage/orb/stat saving on user's account
class $modify(AetherSafeLevel, GJGameLevel) {
    void savePercentage(int percent, bool isPracticeMode, int clicks, int attempts, bool isChkValid) {
        auto& rt = aether::BotRuntime::get();
        if (rt.activePlayLayer() != nullptr && rt.safeMode().isActive()) {
            return;
        }
        GJGameLevel::savePercentage(percent, isPracticeMode, clicks, attempts, isChkValid);
    }
};

class $modify(AetherSafeStats, GameStatsManager) {
    void incrementStat(char const* stat, int amount) {
        auto& rt = aether::BotRuntime::get();
        if (rt.activePlayLayer() != nullptr && rt.safeMode().isActive()) {
            return;
        }
        GameStatsManager::incrementStat(stat, amount);
    }
};
