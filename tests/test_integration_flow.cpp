// tests/test_integration_flow.cpp
// C++23 / host integration tests / Task 8 end-to-end Silent 1M TPS bot flow / AetherBot

#include "engine/decimation_guard.hpp"
#include "engine/tps_clock.hpp"
#include "formats/codec_registry.hpp"
#include "macro/backstep_buffer.hpp"
#include "macro/macro_engine.hpp"
#include "state/bot_config.hpp"
#include "tools/safe_mode_state.hpp"
#include "ui/editor_viewmodel.hpp"
#include "test_harness.hpp"

using namespace aether;
using namespace aether::engine;
using namespace aether::formats;
using namespace aether::macro;
using namespace aether::tools;
using namespace aether::ui;

AETHER_TEST(full_silent_recording_checkpoint_backstep_save_and_replay_flow) {
    BotConfig cfg = sanitizeConfig(BotConfig{});
    TPSClock clock;
    MacroEngine engine;
    BackstepBuffer backstep;
    SafeModeState safeMode;

    clock.configure(cfg.tpsMode, cfg.accelMode, cfg.targetTPS, cfg.subTickDivisor, cfg.cpuBudgetMs, cfg.lockDeltaTicksPerFrame);
    backstep.configure(cfg.backstepBufferSize, cfg.triggerSafeBackstep);

    // 1. Start recording at 240Hz InputPrecision (1M Hz sub-tick resolution)
    engine.setMode(BotMode::Recording);
    engine.onLevelReset();
    clock.reset();

    SafeModeInputs smIn{};
    smIn.recording = true;
    smIn.tpsMode = cfg.tpsMode;
    smIn.targetTPS = cfg.targetTPS;
    smIn.speedhack = cfg.speedhack;
    AETHER_EXPECT_TRUE(safeMode.evaluate(smIn));

    engine.mutableMacro().metadata.initialTpsMode = TPSMode::InputPrecision;
    engine.mutableMacro().metadata.initialTPS = 240.0;
    engine.mutableMacro().metadata.initialSubTickDivisor = 4167;
    engine.mutableMacro().metadata.levelName = "Silent Clubstep Mobile";

    engine.recordInput(10, 1200, 0, PlayerButton::Jump, true);
    engine.recordPhysicsFix(PhysicsFix{10, false, {150.0, 40.0, 5.2, 0.0f, 0.0f, 0}, {}});
    engine.recordInput(80, 3000, 0, PlayerButton::Jump, false);

    // 2. Drop checkpoint at tick 100 while P1 Jump is NOT held, then switch to True 1,000,000 TPS at tick 120
    ExtendedCheckpointState cp100{};
    cp100.tick = 100;
    cp100.tpsMode = TPSMode::InputPrecision;
    cp100.accelMode = HighTPSAccelMode::Decimation;
    cp100.targetTPS = 240.0;
    cp100.subTickDivisor = 4167;
    cp100.heldMask = 0u;
    engine.onCheckpointCreated(0x100, cp100);

    engine.recordTPSChange(TPSChangeEvent{120, TPSMode::TrueHighTPS, HighTPSAccelMode::TurboPlayerSubstep, 1'000'000.0, 1});
    engine.recordInput(150, 0, 0, PlayerButton::Jump, true);

    // 3. Reload checkpoint 0x100 while user accidentally holds P1 Jump -> truncates future + emits press edge
    auto restore = engine.onCheckpointLoaded(0x100, held_mask::kP1Jump);
    AETHER_EXPECT_TRUE(restore.found);
    AETHER_EXPECT_EQ(restore.state.tick, 100ull);
    AETHER_EXPECT_TRUE(restore.state.tpsMode == TPSMode::InputPrecision);
    AETHER_EXPECT_TRUE(engine.macro().tpsChanges.empty());
    AETHER_EXPECT_EQ(restore.reconcileActions.size(), 1u);
    AETHER_EXPECT_TRUE(restore.reconcileActions[0].down);

    // 4. Re-apply Silent 1,000,000 TPS switch at tick 120 and step forward 1/240s stride (4167 ticks)
    engine.recordTPSChange(TPSChangeEvent{120, TPSMode::TrueHighTPS, HighTPSAccelMode::Decimation, 1'000'000.0, 1});
    uint64_t stride = resolveStepStride(StepStrideKind::OneFrame240, 1'000'000.0);
    AETHER_EXPECT_EQ(stride, 4167ull);
    uint64_t nextTick = 120 + stride;
    engine.recordInput(nextTick, 0, 0, PlayerButton::Jump, false);

    // Test Trigger-Safe backstep from nextTick by stride 100 -> plans Tier2 rewind from cp100
    auto cps = engine.listCheckpoints();
    auto bsPlan = backstep.planBackstep(nextTick, 100, cps);
    AETHER_EXPECT_TRUE(bsPlan.kind == BackstepKind::Tier2CheckpointRewind);
    AETHER_EXPECT_EQ(bsPlan.checkpointKey, uintptr_t{0x100});
    AETHER_EXPECT_EQ(bsPlan.targetTick, nextTick - 100);

    // Edit macro in EditorViewModel (nudge + undo keeps exact macro intact)
    EditorViewModel vm;
    vm.bind(&engine.mutableMacro());
    vm.selectRow(0);
    AETHER_EXPECT_TRUE(vm.nudgeSelected(5));
    AETHER_EXPECT_TRUE(vm.undo());

    // 5. Persist native .abm, reload, and export .gdr2 + .slc
    auto abmBytes = encodeByFormat(MacroFormat::Abm, engine.macro(), ExportOptions{});
    AETHER_EXPECT_TRUE(abmBytes.has_value());
    auto reloaded = decodeByFormat(MacroFormat::Abm, abmBytes->bytes);
    AETHER_EXPECT_TRUE(reloaded.has_value());
    AETHER_EXPECT_TRUE(*reloaded == engine.macro());

    auto gdr2Out = encodeByFormat(MacroFormat::Gdr2, *reloaded, ExportOptions{});
    AETHER_EXPECT_TRUE(gdr2Out.has_value());
    AETHER_EXPECT_TRUE(decodeByFormat(MacroFormat::Gdr2, gdr2Out->bytes).has_value());

    auto slcOut = encodeByFormat(MacroFormat::Slc, *reloaded, ExportOptions{});
    AETHER_EXPECT_TRUE(slcOut.has_value());
    AETHER_EXPECT_TRUE(decodeByFormat(MacroFormat::Slc, slcOut->bytes).has_value());

    // 6. Replay deterministically from tick 0 and verify TPS switch fires at tick 120
    engine.loadMacro(*reloaded);
    engine.setMode(BotMode::Playing);
    engine.onLevelReset();
    clock.reset();

    bool switchedTo1M = false;
    size_t replayedActions = 0;
    for (uint64_t t = 0; t <= nextTick + 5; ++t) {
        if (auto tc = engine.findTPSChangeForTick(t)) {
            clock.configure(tc->mode, tc->accelMode, tc->targetTPS, tc->subTickDivisor, cfg.cpuBudgetMs, 0);
            switchedTo1M = (tc->targetTPS == 1'000'000.0);
        }
        auto acts = engine.collectPlaybackActionsForTick(t);
        replayedActions += acts.size();
    }
    AETHER_EXPECT_TRUE(switchedTo1M);
    AETHER_EXPECT_NEAR(clock.effectiveTPS(), 1'000'000.0, 1e-6);
    AETHER_EXPECT_EQ(replayedActions, reloaded->actions.size());

    // 7. Safe Mode stays latched if recording/playing turned off mid-attempt; clears only on clean reset
    SafeModeInputs clean{};
    AETHER_EXPECT_TRUE(safeMode.evaluate(clean));
    safeMode.onCleanReset(clean);
    AETHER_EXPECT_TRUE(!safeMode.isActive());
}

AETHER_TEST_MAIN()
