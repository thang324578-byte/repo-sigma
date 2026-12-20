// tests/test_tps_clock.cpp
// C++23 / host unit tests / Task 4 3-tier TPSClock & DecimationGuard / AetherBot

#include "engine/decimation_guard.hpp"
#include "engine/tps_clock.hpp"
#include "test_harness.hpp"

#include <limits>

using namespace aether;
using namespace aether::engine;

AETHER_TEST(accumulator_1m_tps_zero_drift_and_dt_spike_clamp) {
    TPSClock clock;
    clock.configure(TPSMode::TrueHighTPS, HighTPSAccelMode::Decimation, 1'000'000.0, 4167, 18.0, 0);

    // Simulate 10 minutes (600 seconds) at 1,000,000 TPS via IEEE-exact 0.0625f (1/16s) chunks (9,600 frames)
    // Verify 600,000,000 ticks with zero drift.
    uint64_t totalPlanned = 0;
    for (int f = 0; f < 9'600; ++f) {
        uint64_t n = clock.accumulateFrame(0.0625f, 1.0);
        clock.advanceTicks(n);
        totalPlanned += n;
    }
    AETHER_EXPECT_EQ(totalPlanned, 600'000'000ull);
    AETHER_EXPECT_EQ(clock.currentTick(), 600'000'000ull);

    // Huge app-background spike rawWallDt = 30.0s must clamp to 0.1s (100,000 ticks max)
    clock.reset();
    uint64_t spiked = clock.accumulateFrame(30.0f, 1.0);
    AETHER_EXPECT_EQ(spiked, 100'000ull);

    // Lock-Delta explicit cap
    clock.reset();
    clock.configure(TPSMode::TrueHighTPS, HighTPSAccelMode::Decimation, 1'000'000.0, 4167, 18.0, 500);
    uint64_t capped = clock.accumulateFrame(1.0f / 60.0f, 1.0);
    AETHER_EXPECT_EQ(capped, 500ull);

    // Budget hit zeros leftover accumulator cleanly without skipping ticks
    clock.consumeStep();
    AETHER_EXPECT_EQ(clock.currentTick(), 1ull);
    clock.clampAfterBudgetHit();
    AETHER_EXPECT_NEAR(clock.accumulator(), 0.0, 1e-12);
    AETHER_EXPECT_EQ(clock.currentTick(), 1ull);

    // Invalid TPS values (NaN / 0 / negative) fall back safely to 240.0
    clock.configure(TPSMode::TrueHighTPS, HighTPSAccelMode::Decimation, std::numeric_limits<double>::quiet_NaN(), 4167, 18.0, 0);
    AETHER_EXPECT_NEAR(clock.effectiveTPS(), 240.0, 1e-9);
    clock.configure(TPSMode::TrueHighTPS, HighTPSAccelMode::Decimation, -100.0, 4167, 18.0, 0);
    AETHER_EXPECT_NEAR(clock.effectiveTPS(), 240.0, 1e-9);
}

AETHER_TEST(input_precision_1m_hz_substep_partition_sums_exact_240hz) {
    // 0 sub-offset inputs -> single slice of 1/240s (0% overhead)
    std::vector<InputAction> plain = {
        {10, 0, 0, PlayerButton::Jump, true},
    };
    auto single = TPSClock::buildInputPrecisionSlices(plain, 4167);
    AETHER_EXPECT_EQ(single.size(), 1u);
    AETHER_EXPECT_NEAR(single[0].dt, 1.0 / 240.0, 1e-15);
    AETHER_EXPECT_EQ(single[0].actionsBeforeSlice.size(), 1u);

    // 3 inputs at subOffsets 0, 1000, 3500 inside divisor 4167 (1,000,080 Hz)
    std::vector<InputAction> sub = {
        {10, 0, 0, PlayerButton::Jump, true},
        {10, 1000, 0, PlayerButton::Jump, false},
        {10, 3500, 1, PlayerButton::Jump, true},
    };
    auto slices = TPSClock::buildInputPrecisionSlices(sub, 4167);
    AETHER_EXPECT_EQ(slices.size(), 3u);
    AETHER_EXPECT_EQ(slices[0].actionsBeforeSlice.size(), 1u);
    AETHER_EXPECT_EQ(slices[1].actionsBeforeSlice.size(), 1u);
    AETHER_EXPECT_EQ(slices[2].actionsBeforeSlice.size(), 1u);
    AETHER_EXPECT_EQ(slices[1].actionsBeforeSlice[0].subOffset, 1000u);
    AETHER_EXPECT_EQ(slices[2].actionsBeforeSlice[0].subOffset, 3500u);

    double sumDt = 0.0;
    for (const auto& s : slices) {
        AETHER_EXPECT_TRUE(s.dt > 0.0);
        sumDt += s.dt;
    }
    AETHER_EXPECT_NEAR(sumDt, 1.0 / 240.0, 1e-15);
}

AETHER_TEST(turbo_player_substep_cadence_and_decimation_visibility_guard) {
    TPSClock clock;
    clock.configure(TPSMode::TrueHighTPS, HighTPSAccelMode::TurboPlayerSubstep, 240'000.0, 1, 18.0, 0);
    // 240,000 / 240 = 1000 ticks per 240Hz trigger cadence
    AETHER_EXPECT_TRUE(clock.shouldRunFullTriggersOnSubStep(0));
    AETHER_EXPECT_TRUE(!clock.shouldRunFullTriggersOnSubStep(1));
    AETHER_EXPECT_TRUE(!clock.shouldRunFullTriggersOnSubStep(999));
    AETHER_EXPECT_TRUE(clock.shouldRunFullTriggersOnSubStep(1000));

    // In Decimation & StrictFullTick modes, full triggers ALWAYS run
    clock.configure(TPSMode::TrueHighTPS, HighTPSAccelMode::Decimation, 240'000.0, 1, 18.0, 0);
    AETHER_EXPECT_TRUE(clock.shouldRunFullTriggersOnSubStep(1));

    // DecimationScope + 180px visibility safety guard + RAII reverse path
    auto& ds = DecimationState::get();
    ds.reset();
    ds.recordVisibilityRefresh(100.0f, 50.0f);
    AETHER_EXPECT_TRUE(!ds.shouldSkipCamera());
    AETHER_EXPECT_TRUE(!ds.shouldSkipVisibility(110.0f, 50.0f));
    {
        DecimationScope scope(true);
        AETHER_EXPECT_TRUE(ds.shouldSkipCamera());
        AETHER_EXPECT_TRUE(ds.shouldSkipCosmeticVisuals());
        // Within 180px -> skip visibility
        AETHER_EXPECT_TRUE(ds.shouldSkipVisibility(200.0f, 50.0f));
        // Displacement >= 180px -> force visibility refresh
        AETHER_EXPECT_TRUE(!ds.shouldSkipVisibility(285.0f, 50.0f));
        ds.recordVisibilityRefresh(285.0f, 50.0f);
        AETHER_EXPECT_TRUE(ds.shouldSkipVisibility(300.0f, 50.0f));

        // Camera trigger override disables camera skipping even in DecimationScope
        ds.setCameraTriggerActive(true);
        AETHER_EXPECT_TRUE(!ds.shouldSkipCamera());
        ds.setCameraTriggerActive(false);
    }
    // Scope exited -> all suppression flags restored cleanly
    AETHER_EXPECT_TRUE(!ds.shouldSkipCamera());
    AETHER_EXPECT_TRUE(!ds.shouldSkipCosmeticVisuals());

    // BypassDeltaScope RAII check
    AETHER_EXPECT_TRUE(!ds.isBypassingModifiedDelta());
    {
        BypassDeltaScope bscope;
        AETHER_EXPECT_TRUE(ds.isBypassingModifiedDelta());
    }
    AETHER_EXPECT_TRUE(!ds.isBypassingModifiedDelta());
}

AETHER_TEST_MAIN()
