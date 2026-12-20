// tests/test_macro_engine.cpp
// C++23 / host unit tests / Task 5 MacroEngine, PracticeFix & BackstepBuffer / AetherBot

#include "macro/backstep_buffer.hpp"
#include "macro/macro_engine.hpp"
#include "test_harness.hpp"

using namespace aether;
using namespace aether::macro;

AETHER_TEST(playback_dispatches_actions_fixes_and_midlevel_tps_changes) {
    MacroEngine eng;
    eng.setMode(BotMode::Recording);
    eng.onLevelReset();

    eng.recordInput(10, 0, 0, PlayerButton::Jump, true);
    eng.recordPhysicsFix(PhysicsFix{10, false, {100.0, 50.0, 2.0, 0.0f, 5.0f, 0}, {}});
    eng.recordInput(50, 1200, 0, PlayerButton::Jump, false);
    eng.recordPhysicsFix(PhysicsFix{50, false, {500.0, 80.0, -1.0, 0.0f, 12.0f, 0}, {}});
    eng.recordPhysicsFix(PhysicsFix{60, false, {600.0, 75.0, -2.0, 0.0f, 15.0f, 0}, {}});
    eng.recordTPSChange(TPSChangeEvent{100, TPSMode::TrueHighTPS, HighTPSAccelMode::Decimation, 1'000'000.0, 1});
    eng.recordInput(150, 0, 1, PlayerButton::Jump, true);

    eng.setMode(BotMode::Playing);
    eng.onLevelReset();

    size_t actionsFired = 0;
    bool sawTpsChange = false;
    bool sawOnInputFixAt50 = false;
    bool sawIntervalFixAt60InOnInputMode = false;
    bool sawIntervalFixAt60InEveryFixMode = false;

    for (uint64_t t = 0; t <= 160; ++t) {
        if (auto tc = eng.findTPSChangeForTick(t)) {
            AETHER_EXPECT_EQ(t, 100ull);
            AETHER_EXPECT_NEAR(tc->targetTPS, 1'000'000.0, 1e-6);
            sawTpsChange = true;
        }
        auto acts = eng.collectPlaybackActionsForTick(t);
        actionsFired += acts.size();

        auto fxOnInput = eng.findPhysicsFixForTick(t, FrameFixMode::OnInput, !acts.empty());
        if (t == 50 && fxOnInput.has_value()) sawOnInputFixAt50 = true;
        if (t == 60 && fxOnInput.has_value()) sawIntervalFixAt60InOnInputMode = true;
    }

    // Re-run with FrameFixMode::EveryFix to verify tick 60 fix applies
    eng.onLevelReset();
    for (uint64_t t = 0; t <= 70; ++t) {
        auto acts = eng.collectPlaybackActionsForTick(t);
        auto fx = eng.findPhysicsFixForTick(t, FrameFixMode::EveryFix, !acts.empty());
        if (t == 60 && fx.has_value()) sawIntervalFixAt60InEveryFixMode = true;
    }

    AETHER_EXPECT_EQ(actionsFired, 3u);
    AETHER_EXPECT_TRUE(sawTpsChange);
    AETHER_EXPECT_TRUE(sawOnInputFixAt50);
    AETHER_EXPECT_TRUE(!sawIntervalFixAt60InOnInputMode);
    AETHER_EXPECT_TRUE(sawIntervalFixAt60InEveryFixMode);
}

AETHER_TEST(practice_checkpoint_truncates_future_and_reconciles_held_inputs) {
    MacroEngine eng;
    eng.setMode(BotMode::Recording);
    eng.onLevelReset();

    eng.recordInput(10, 0, 0, PlayerButton::Jump, true);
    eng.recordInput(40, 0, 0, PlayerButton::Jump, false);
    eng.recordInput(45, 0, 0, PlayerButton::Jump, true); // held at tick 50

    ExtendedCheckpointState cp{};
    cp.tick = 50;
    cp.accumulator = 0.001;
    cp.tpsMode = TPSMode::InputPrecision;
    cp.accelMode = HighTPSAccelMode::Decimation;
    cp.targetTPS = 240.0;
    cp.subTickDivisor = 4167;
    cp.heldMask = held_mask::kP1Jump;
    cp.p1.x = 420.0;
    cp.p1.y = 128.0;
    eng.onCheckpointCreated(0xCAFE, cp);

    // Record future actions, fixes, and a TPS switch after tick 50
    eng.recordInput(80, 0, 0, PlayerButton::Jump, false);
    eng.recordPhysicsFix(PhysicsFix{80, false, {800.0, 100.0, 0.0, 0.0f, 0.0f, 0}, {}});
    eng.recordTPSChange(TPSChangeEvent{90, TPSMode::TrueHighTPS, HighTPSAccelMode::TurboPlayerSubstep, 500'000.0, 1});
    eng.recordInput(120, 0, 0, PlayerButton::Jump, true);

    // Respawn at checkpoint while user is NO LONGER holding the screen (physicalHeldMask = 0)
    auto restored = eng.onCheckpointLoaded(0xCAFE, 0u);
    AETHER_EXPECT_TRUE(restored.found);
    AETHER_EXPECT_EQ(restored.state.tick, 50ull);
    AETHER_EXPECT_NEAR(restored.state.targetTPS, 240.0, 1e-9);
    AETHER_EXPECT_EQ(eng.macro().actions.size(), 4u); // 3 prior + 1 reconciliation release at tick 50
    AETHER_EXPECT_TRUE(eng.macro().fixes.empty());
    AETHER_EXPECT_TRUE(eng.macro().tpsChanges.empty());

    // Reconciliation must emit release for P1 Jump
    AETHER_EXPECT_EQ(restored.reconcileActions.size(), 1u);
    AETHER_EXPECT_EQ(restored.reconcileActions[0].player, 0u);
    AETHER_EXPECT_TRUE(restored.reconcileActions[0].button == PlayerButton::Jump);
    AETHER_EXPECT_TRUE(!restored.reconcileActions[0].down);

    // Removing checkpoint frees side-table entry
    eng.onCheckpointRemoved(0xCAFE);
    auto missing = eng.onCheckpointLoaded(0xCAFE, 0u);
    AETHER_EXPECT_TRUE(!missing.found);
}

AETHER_TEST(backstep_buffer_selects_tier1_or_tier2_trigger_safe_rewind) {
    BackstepBuffer buf;
    buf.configure(60, false); // Tier 1 ring restore allowed

    for (uint64_t t = 995; t <= 1000; ++t) {
        ExtendedCheckpointState st{};
        st.tick = t;
        st.p1.x = static_cast<double>(t);
        buf.pushStep(st);
    }

    std::vector<std::pair<uintptr_t, uint64_t>> cps = {{0x1, 0}, {0x2, 480}, {0x3, 960}};

    // Tier 1 hit inside ring buffer
    auto p1 = buf.planBackstep(1000, 1, cps);
    AETHER_EXPECT_TRUE(p1.kind == BackstepKind::Tier1RingRestore);
    AETHER_EXPECT_EQ(p1.targetTick, 999ull);
    AETHER_EXPECT_NEAR(p1.ringState.p1.x, 999.0, 1e-9);

    // Switch to Trigger-Safe mode -> chooses Tier 2 checkpoint rewind from latest cp <= targetTick
    buf.configure(60, true);
    auto p2 = buf.planBackstep(1000, 100, cps); // target = 900 -> latest cp <= 900 is 0x2 (480)
    AETHER_EXPECT_TRUE(p2.kind == BackstepKind::Tier2CheckpointRewind);
    AETHER_EXPECT_EQ(p2.checkpointKey, uintptr_t{0x2});
    AETHER_EXPECT_EQ(p2.checkpointTick, 480ull);
    AETHER_EXPECT_EQ(p2.targetTick, 900ull);

    // Backstepping past 0 clamps safely to 0
    auto pZero = buf.planBackstep(50, 500, cps);
    AETHER_EXPECT_EQ(pZero.targetTick, 0ull);
    AETHER_EXPECT_EQ(pZero.checkpointKey, uintptr_t{0x1});
}

AETHER_TEST_MAIN()
