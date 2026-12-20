// src/hooks/game_layer_hooks.cpp
// C++23 / Geode v6 / Unlocked 3-tier TPS + Decimation + InputPrecision hooks / GD 2.209 Android

#include "engine/decimation_guard.hpp"
#include "hooks/visual_overlays.hpp"
#include "state/bot_runtime.hpp"

#include <Geode/modify/CCMotionStreak.hpp>
#include <Geode/modify/CCParticleSystemQuad.hpp>
#include <Geode/modify/GJBaseGameLayer.hpp>
#include <chrono>
#include <cmath>

using namespace geode::prelude;

namespace {
aether::PlayerButton mapGdButton(int button) noexcept {
    switch (button) {
        case 2: return aether::PlayerButton::Left;
        case 3: return aether::PlayerButton::Right;
        default: return aether::PlayerButton::Jump;
    }
}

int toGdButton(aether::PlayerButton btn) noexcept {
    return static_cast<int>(btn);
}

void injectButton(GJBaseGameLayer* layer, const aether::InputAction& act) {
    auto& rt = aether::BotRuntime::get();
    rt.setInjectingInput(true);
    layer->handleButton(act.down, toGdButton(act.button), act.player == 0);
    rt.setInjectingInput(false);
}

void syncLatchedButtonsForStep(GJBaseGameLayer* layer, uint8_t& prevAppliedMask) {
    auto& rt = aether::BotRuntime::get();
    uint8_t targetMask = rt.latchedHeldMask();
    if (targetMask == prevAppliedMask) return;

    constexpr aether::PlayerButton kBtns[3] = {
        aether::PlayerButton::Jump,
        aether::PlayerButton::Left,
        aether::PlayerButton::Right,
    };
    for (uint8_t p = 0; p < 2; ++p) {
        for (auto btn : kBtns) {
            uint8_t bit = aether::held_mask::bitFor(p, btn);
            bool was = (prevAppliedMask & bit) != 0u;
            bool now = (targetMask & bit) != 0u;
            if (was != now) {
                rt.setInjectingInput(true);
                layer->handleButton(now, toGdButton(btn), p == 0);
                rt.setInjectingInput(false);
                if (rt.macroEngine().mode() == aether::macro::BotMode::Recording) {
                    rt.macroEngine().recordInput(rt.clock().currentTick(), 0u, p, btn, now);
                }
            }
        }
    }
    prevAppliedMask = targetMask;
}
} // namespace

class $modify(AetherGameLayer, GJBaseGameLayer) {
    struct Fields {
        uint8_t  m_lastLatchMask = 0u;
        uint64_t m_lastAutoCpTick = 0;
        double   m_deferredVisualDt = 0.0;
    };

    float getModifiedDelta(float dt) {
        if (aether::engine::DecimationState::get().isBypassingModifiedDelta()) {
            this->m_leftOver = 0.0;
            return dt;
        }
        return GJBaseGameLayer::getModifiedDelta(dt);
    }

    void handleButton(bool down, int button, bool isPlayer1) {
        auto& rt = aether::BotRuntime::get();
        if (rt.isInTrajectorySim()) {
            return;
        }

        uint8_t playerIdx = isPlayer1 ? 0u : 1u;
        auto mappedBtn = mapGdButton(button);

        if (!rt.isInjectingInput()) {
            rt.setPhysicalButtonState(playerIdx, mappedBtn, down);
            // Isolate Playback from accidental mobile screen taps
            if (rt.macroEngine().mode() == aether::macro::BotMode::Playing) {
                return;
            }
            if (rt.macroEngine().mode() == aether::macro::BotMode::Recording) {
                uint32_t subOff = rt.computeCurrentSubOffset();
                rt.macroEngine().recordInput(rt.clock().currentTick(), subOff, playerIdx, mappedBtn, down);
                if (this->m_player1) {
                    aether::PhysicsFix fx{};
                    fx.tick = rt.clock().currentTick();
                    fx.hasP2 = this->m_gameState.m_isDualMode && (this->m_player2 != nullptr);
                    fx.p1 = aether::hooks::capturePlayerFix(this->m_player1, fx.hasP2);
                    if (fx.hasP2) {
                        fx.p2 = aether::hooks::capturePlayerFix(this->m_player2, true);
                    }
                    rt.macroEngine().recordPhysicsFix(fx);
                }
            }
        }

        GJBaseGameLayer::handleButton(down, button, isPlayer1);
    }

    void updateCamera(float dt) {
        if (aether::engine::DecimationState::get().shouldSkipCamera()) {
            return;
        }
        GJBaseGameLayer::updateCamera(dt);
    }

    void updateVisibility(float dt) {
        auto& ds = aether::engine::DecimationState::get();
        if (this->m_player1 && ds.shouldSkipVisibility(this->m_player1->getPositionX(), this->m_player1->getPositionY())) {
            return;
        }
        GJBaseGameLayer::updateVisibility(dt);
        if (this->m_player1) {
            ds.recordVisibilityRefresh(this->m_player1->getPositionX(), this->m_player1->getPositionY());
        }
    }

    void runSinglePhysicsStep(double stepDt, bool intermediateVisualDecim) {
        auto& rt = aether::BotRuntime::get();
        auto& clock = rt.clock();
        auto& macroEng = rt.macroEngine();
        uint64_t tick = clock.currentTick();

        // Apply scheduled mid-level TPS switches during Playback
        if (macroEng.mode() == aether::macro::BotMode::Playing) {
            if (auto tpsEv = macroEng.findTPSChangeForTick(tick)) {
                clock.configure(
                    tpsEv->mode,
                    tpsEv->accelMode,
                    tpsEv->targetTPS,
                    tpsEv->subTickDivisor,
                    rt.config().cpuBudgetMs,
                    rt.config().lockDeltaTicksPerFrame
                );
                stepDt = clock.stepDt();
            }
        }

        bool useDecim = intermediateVisualDecim &&
                        (rt.config().accelMode != aether::HighTPSAccelMode::StrictFullTick);
        aether::engine::DecimationScope decimScope(useDecim);

        // Tier 1: InputPrecision (240Hz base + 1M+ Hz sub-step splitting only on sub-offset ticks)
        if (clock.mode() == aether::TPSMode::InputPrecision &&
            macroEng.mode() == aether::macro::BotMode::Playing) {
            auto actions = macroEng.collectPlaybackActionsForTick(tick);
            auto slices = aether::engine::TPSClock::buildInputPrecisionSlices(actions, clock.subTickDivisor());
            for (const auto& slice : slices) {
                for (const auto& act : slice.actionsBeforeSlice) {
                    injectButton(this, act);
                }
                if (slice.dt > 0.0) {
                    aether::engine::BypassDeltaScope bypass;
                    GJBaseGameLayer::update(static_cast<float>(slice.dt));
                }
            }
            if (auto fx = macroEng.findPhysicsFixForTick(tick, rt.config().frameFixMode, !actions.empty())) {
                aether::hooks::applyPlayerFix(this->m_player1, fx->p1);
                if (fx->hasP2 && this->m_player2) {
                    aether::hooks::applyPlayerFix(this->m_player2, fx->p2);
                }
            }
            clock.consumeStep();
            return;
        }

        // Tier 2 & 3: TrueHighTPS (Decimation / TurboPlayerSubstep / StrictFullTick) or Recording
        bool tickHadInput = false;
        if (macroEng.mode() == aether::macro::BotMode::Playing) {
            auto actions = macroEng.collectPlaybackActionsForTick(tick);
            tickHadInput = !actions.empty();
            for (const auto& act : actions) {
                injectButton(this, act);
            }
        }

        // Tier 3 TurboPlayerSubstep: on intermediate ticks between 240Hz trigger cadences,
        // advance PlayerObject directly at exact 1/targetTPS stepDt for 20x-50x Silent throughput
        if (clock.mode() == aether::TPSMode::TrueHighTPS &&
            clock.accelMode() == aether::HighTPSAccelMode::TurboPlayerSubstep &&
            !clock.shouldRunFullTriggersOnSubStep(tick) &&
            !tickHadInput &&
            this->m_player1) {
            float fdt = static_cast<float>(stepDt);
            this->m_player1->update(fdt);
            if (this->m_gameState.m_isDualMode && this->m_player2) {
                this->m_player2->update(fdt);
            }
        } else {
            aether::engine::BypassDeltaScope bypass;
            GJBaseGameLayer::update(static_cast<float>(stepDt));
        }

        if (macroEng.mode() == aether::macro::BotMode::Playing) {
            if (auto fx = macroEng.findPhysicsFixForTick(tick, rt.config().frameFixMode, tickHadInput)) {
                aether::hooks::applyPlayerFix(this->m_player1, fx->p1);
                if (fx->hasP2 && this->m_player2) {
                    aether::hooks::applyPlayerFix(this->m_player2, fx->p2);
                }
            }
        } else if (macroEng.mode() == aether::macro::BotMode::Recording) {
            uint32_t interval = rt.config().fixInterval;
            if (interval > 0 && (tick % interval) == 0 && this->m_player1) {
                aether::PhysicsFix fx{};
                fx.tick = tick;
                fx.hasP2 = this->m_gameState.m_isDualMode && (this->m_player2 != nullptr);
                fx.p1 = aether::hooks::capturePlayerFix(this->m_player1, fx.hasP2);
                if (fx.hasP2) {
                    fx.p2 = aether::hooks::capturePlayerFix(this->m_player2, true);
                }
                macroEng.recordPhysicsFix(fx);
            }
        }

        clock.consumeStep();
    }

    void executeBackstepIfRequested(PlayLayer* pl) {
        auto& rt = aether::BotRuntime::get();
        if (!rt.consumePendingBackwardRequest() || !pl) return;

        uint64_t stride = aether::resolveStepStride(rt.config().stepStride, rt.clock().effectiveTPS());
        auto cps = rt.macroEngine().listCheckpoints();
        auto plan = rt.backstepBuffer().planBackstep(rt.clock().currentTick(), stride, cps);

        if (plan.kind == aether::macro::BackstepKind::Tier1RingRestore) {
            aether::hooks::applyPlayerSnapshot(this->m_player1, plan.ringState.p1);
            if (plan.ringState.hasP2 && this->m_player2) {
                aether::hooks::applyPlayerSnapshot(this->m_player2, plan.ringState.p2);
            }
            aether::hooks::applyGameStateSnapshot(this, plan.ringState.gameState);
            rt.clock().setCurrentTick(plan.ringState.tick, plan.ringState.accumulator);
            if (rt.macroEngine().mode() == aether::macro::BotMode::Recording) {
                rt.macroEngine().truncateAfterTick(plan.ringState.tick);
            } else {
                rt.macroEngine().seekCursorsToTick(plan.ringState.tick);
            }
            return;
        }

        // Tier 2 Trigger-Safe Checkpoint Rewind (or ResetToStart) + silent fast-forward
        auto savedMode = rt.macroEngine().mode();
        if (plan.kind == aether::macro::BackstepKind::Tier2CheckpointRewind && plan.checkpointKey != 0) {
            auto* cp = reinterpret_cast<CheckpointObject*>(plan.checkpointKey);
            pl->loadFromCheckpoint(cp);
        } else {
            pl->resetLevel();
            rt.setSteppingPaused(true);
        }

        if (plan.targetTick > rt.clock().currentTick()) {
            rt.macroEngine().setMode(aether::macro::BotMode::Playing);
            rt.macroEngine().seekCursorsToTick(rt.clock().currentTick());
            rt.setRewindFastForwardTarget(plan.targetTick);
            while (rt.clock().currentTick() < plan.targetTick) {
                bool inter = (rt.clock().currentTick() + 1 < plan.targetTick);
                runSinglePhysicsStep(rt.clock().stepDt(), inter);
            }
            rt.finishRewindFastForward();
            rt.macroEngine().setMode(savedMode);
            if (savedMode == aether::macro::BotMode::Recording) {
                rt.macroEngine().truncateAfterTick(plan.targetTick);
            }
        }
    }

    void captureStepSnapshot(PlayLayer* pl) {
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
        rt.backstepBuffer().pushStep(st);

        // Place invisible auto-checkpoint periodically in Practice Mode while Frame-Stepping
        if (pl && pl->m_isPracticeMode && rt.config().triggerSafeBackstep) {
            uint64_t interval = rt.config().autoCheckpointInterval;
            if (interval > 0 && st.tick >= m_fields->m_lastAutoCpTick + interval) {
                m_fields->m_lastAutoCpTick = st.tick;
                pl->markCheckpoint();
            }
        }
    }

    void update(float dt) {
        auto* pl = typeinfo_cast<PlayLayer*>(this);
        if (!pl) {
            GJBaseGameLayer::update(dt);
            return;
        }

        auto& rt = aether::BotRuntime::get();
        rt.markFrameStart();
        rt.refreshSafeMode();

        // Handle Multi-Scale Frame Stepper (Paused mode)
        if (rt.isSteppingPaused()) {
            executeBackstepIfRequested(pl);
            uint64_t fwdSteps = rt.consumePendingForwardSteps();
            if (fwdSteps > 0) {
                syncLatchedButtonsForStep(this, m_fields->m_lastLatchMask);
                double stepDt = rt.clock().stepDt();
                for (uint64_t i = 0; i < fwdSteps; ++i) {
                    bool inter = (i + 1 < fwdSteps);
                    runSinglePhysicsStep(stepDt, inter);
                }
                captureStepSnapshot(pl);
            }
            aether::hooks::VisualOverlays::get().renderFrame(pl, this->m_player1 && this->m_player1->m_isDead);
            return;
        }

        // Standard / High-TPS live execution with Lock-Delta CPU budget guard
        auto& clock = rt.clock();
        uint64_t stepsPlanned = clock.accumulateFrame(dt, rt.config().speedhack);
        if (stepsPlanned == 0) {
            aether::hooks::VisualOverlays::get().renderFrame(pl, this->m_player1 && this->m_player1->m_isDead);
            return;
        }

        auto frameStart = std::chrono::steady_clock::now();
        double budgetMs = clock.cpuBudgetMs();
        uint64_t executed = 0;
        bool throttled = false;
        uint32_t checkMask = (clock.accelMode() == aether::HighTPSAccelMode::TurboPlayerSubstep) ? 63u : 15u;

        for (uint64_t i = 0; i < stepsPlanned; ++i) {
            bool isIntermediate = (i + 1 < stepsPlanned);
            runSinglePhysicsStep(clock.stepDt(), isIntermediate);
            ++executed;

            if (budgetMs > 0.0 && isIntermediate && ((i & checkMask) == checkMask)) {
                double elapsedMs = std::chrono::duration<double, std::milli>(
                    std::chrono::steady_clock::now() - frameStart
                ).count();
                if (elapsedMs >= budgetMs) {
                    // Run one final visual-enabled step if needed, then cleanly zero backlog (never drop ticks)
                    clock.clampAfterBudgetHit();
                    throttled = true;
                    break;
                }
            }
        }

        // Refresh camera/visibility once after budget-clamped batch
        if (throttled) {
            GJBaseGameLayer::updateCamera(dt);
            GJBaseGameLayer::updateVisibility(dt);
        }

        double effSpeed = (stepsPlanned > 0)
            ? (rt.config().speedhack * (static_cast<double>(executed) / static_cast<double>(stepsPlanned)))
            : rt.config().speedhack;
        rt.setFrameTelemetry(throttled, effSpeed);

        captureStepSnapshot(pl);
        aether::hooks::VisualOverlays::get().renderFrame(pl, this->m_player1 && this->m_player1->m_isDead);
    }
};

// Suppress redundant particle/trail updates on intermediate High-TPS sub-steps
class $modify(AetherParticleDecim, CCParticleSystemQuad) {
    void update(float dt) {
        if (aether::engine::DecimationState::get().shouldSkipCosmeticVisuals()) {
            return;
        }
        CCParticleSystemQuad::update(dt);
    }
};

class $modify(AetherStreakDecim, CCMotionStreak) {
    void update(float dt) {
        if (aether::engine::DecimationState::get().shouldSkipCosmeticVisuals()) {
            return;
        }
        CCMotionStreak::update(dt);
    }
};
