// tests/test_tools_core.cpp
// C++23 / host unit tests / Task 6 SafeMode, HitboxCuller & TrajectorySim / AetherBot

#include "tools/hitbox_culler.hpp"
#include "tools/safe_mode_state.hpp"
#include "tools/trajectory_sim.hpp"
#include "test_harness.hpp"

using namespace aether;
using namespace aether::tools;

AETHER_TEST(safe_mode_latches_for_entire_attempt_even_if_tools_disabled_at_99_percent) {
    SafeModeState sm;
    SafeModeInputs clean{};
    clean.tpsMode = TPSMode::InputPrecision;
    clean.targetTPS = 240.0;
    clean.speedhack = 1.0;

    AETHER_EXPECT_TRUE(!sm.evaluate(clean));
    AETHER_EXPECT_TRUE(!sm.isLatched());

    SafeModeInputs withSpeed = clean;
    withSpeed.speedhack = 0.5;
    AETHER_EXPECT_TRUE(sm.evaluate(withSpeed));
    AETHER_EXPECT_TRUE(sm.isLatched());

    // Disabling speedhack mid-attempt MUST NOT clear Safe Mode
    AETHER_EXPECT_TRUE(sm.evaluate(clean));
    AETHER_EXPECT_TRUE(sm.isActive());

    // Resetting while hitbox still enabled keeps Safe Mode active
    SafeModeInputs withHitbox = clean;
    withHitbox.hitboxEnabled = true;
    sm.onCleanReset(withHitbox);
    AETHER_EXPECT_TRUE(sm.isActive());

    // Only clean resetLevel() with EVERY bot feature off clears the latch
    sm.onCleanReset(clean);
    AETHER_EXPECT_TRUE(!sm.isActive());
    AETHER_EXPECT_TRUE(!sm.isLatched());

    // TrueHighTPS even at 240.0 engages Safe Mode
    SafeModeInputs trueMode = clean;
    trueMode.tpsMode = TPSMode::TrueHighTPS;
    AETHER_EXPECT_TRUE(sm.evaluate(trueMode));
}

AETHER_TEST(hitbox_culler_filters_10000_objects_to_camera_window) {
    std::vector<HitboxRect> objs;
    objs.reserve(10'000);
    for (int i = 0; i < 10'000; ++i) {
        objs.push_back(HitboxRect{
            .x = static_cast<float>(i * 10),
            .y = 100.0f,
            .w = 20.0f,
            .h = 20.0f,
            .rotationDeg = 0.0f,
            .kind = (i % 2 == 0) ? HitboxKind::Solid : HitboxKind::Hazard,
        });
    }

    auto visible = cullToCamera(objs, 5000.0f, 5600.0f, 120.0f);
    // Window is [4880..5720], rect spans [x-w/2 .. x+w/2] = [x-10 .. x+10]
    // Expect x in [4870..5730] => i in [487..573] => 87 rects (far below 10,000!)
    AETHER_EXPECT_TRUE(visible.size() > 80 && visible.size() < 95);
    for (const auto& r : visible) {
        AETHER_EXPECT_TRUE(r.x + r.w * 0.5f >= 4880.0f);
        AETHER_EXPECT_TRUE(r.x - r.w * 0.5f <= 5720.0f);
    }
}

AETHER_TEST(activation_rollback_preserves_original_state_across_multiple_touches) {
    ActivationRollbackLog log;
    log.record(0x100, false, false, false);
    // Second touch after simulated activation must NOT clobber original (false, false, false)
    log.record(0x100, true, true, false);
    log.record(0x200, true, true, true);

    auto entries = log.drainForRestore();
    AETHER_EXPECT_EQ(entries.size(), 2u);
    AETHER_EXPECT_EQ(entries[0].objectKey, uintptr_t{0x100});
    AETHER_EXPECT_TRUE(!entries[0].prevIsActivated);
    AETHER_EXPECT_TRUE(!entries[0].prevActivatedP1);
    AETHER_EXPECT_TRUE(!entries[0].prevActivatedP2);
    AETHER_EXPECT_EQ(entries[1].objectKey, uintptr_t{0x200});
    AETHER_EXPECT_TRUE(entries[1].prevIsActivated);
    AETHER_EXPECT_TRUE(entries[1].prevActivatedP1);
    AETHER_EXPECT_TRUE(entries[1].prevActivatedP2);

    // Drain cleared the log
    AETHER_EXPECT_EQ(log.drainForRestore().size(), 0u);
}

AETHER_TEST(trajectory_horizon_steps_respects_budget_at_1m_tps) {
    uint32_t steps240 = computeTrajectoryHorizonSteps(TPSMode::InputPrecision, 240.0, 0.5, 1.5);
    AETHER_EXPECT_EQ(steps240, 120u);

    // At 1,000,000 TPS, raw 0.5s would be 500,000 steps; budget cap keeps it bounded cleanly
    uint32_t steps1M = computeTrajectoryHorizonSteps(TPSMode::TrueHighTPS, 1'000'000.0, 0.5, 1.5);
    AETHER_EXPECT_TRUE(steps1M >= 60u && steps1M <= 600u);
}

AETHER_TEST_MAIN()
