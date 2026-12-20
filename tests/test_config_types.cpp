// tests/test_config_types.cpp
// C++23 / host unit tests / Task 1 config & macro types / AetherBot

#include "macro/macro_types.hpp"
#include "state/bot_config.hpp"
#include "test_harness.hpp"

#include <limits>

AETHER_TEST(default_config_values_match_spec) {
    aether::BotConfig cfg{};
    AETHER_EXPECT_TRUE(cfg.tpsMode == aether::TPSMode::InputPrecision);
    AETHER_EXPECT_TRUE(cfg.accelMode == aether::HighTPSAccelMode::Decimation);
    AETHER_EXPECT_NEAR(cfg.targetTPS, 240.0, 1e-9);
    AETHER_EXPECT_EQ(cfg.subTickDivisor, 4167u);
    AETHER_EXPECT_NEAR(cfg.cpuBudgetMs, 18.0, 1e-9);
    AETHER_EXPECT_EQ(cfg.backstepBufferSize, 240u);
    AETHER_EXPECT_EQ(cfg.autoCheckpointInterval, 480u);
    AETHER_EXPECT_TRUE(cfg.triggerSafeBackstep);
    AETHER_EXPECT_TRUE(cfg.frameFixMode == aether::FrameFixMode::OnInput);
}

AETHER_TEST(unlocked_tps_and_stride_calculation) {
    AETHER_EXPECT_EQ(aether::resolveStepStride(aether::StepStrideKind::OneTick, 1'000'000.0), 1ull);
    AETHER_EXPECT_EQ(aether::resolveStepStride(aether::StepStrideKind::TenTicks, 1'000'000.0), 10ull);
    AETHER_EXPECT_EQ(aether::resolveStepStride(aether::StepStrideKind::HundredTicks, 1'000'000.0), 100ull);
    AETHER_EXPECT_EQ(aether::resolveStepStride(aether::StepStrideKind::ThousandTicks, 1'000'000.0), 1000ull);
    AETHER_EXPECT_EQ(aether::resolveStepStride(aether::StepStrideKind::OneFrame240, 1'000'000.0), 4167ull);
    AETHER_EXPECT_EQ(aether::computeSubTickDivisor(1'000'000.0), 4167u);
    AETHER_EXPECT_EQ(aether::computeSubTickDivisor(10'000.0), 42u);
}

AETHER_TEST(sanitize_rejects_invalid_tps_and_clamps_bounds) {
    aether::BotConfig bad{};
    bad.targetTPS = -50.0;
    bad.speedhack = 99.0;
    bad.cpuBudgetMs = 0.0;
    bad.backstepBufferSize = 10;
    auto clean = aether::sanitizeConfig(bad);
    AETHER_EXPECT_NEAR(clean.targetTPS, 240.0, 1e-9);
    AETHER_EXPECT_NEAR(clean.speedhack, 5.0, 1e-9);
    AETHER_EXPECT_NEAR(clean.cpuBudgetMs, 10.0, 1e-9);
    AETHER_EXPECT_EQ(clean.backstepBufferSize, 60u);

    aether::BotConfig nanCfg{};
    nanCfg.targetTPS = std::numeric_limits<double>::quiet_NaN();
    AETHER_EXPECT_NEAR(aether::sanitizeConfig(nanCfg).targetTPS, 240.0, 1e-9);

    aether::BotConfig silent{};
    silent.targetTPS = 10'000'000.0;
    AETHER_EXPECT_NEAR(aether::sanitizeConfig(silent).targetTPS, 10'000'000.0, 1e-6);
}

AETHER_TEST(config_text_serialization_roundtrip) {
    aether::BotConfig orig{};
    orig.tpsMode = aether::TPSMode::TrueHighTPS;
    orig.accelMode = aether::HighTPSAccelMode::TurboPlayerSubstep;
    orig.targetTPS = 1'000'000.0;
    orig.speedhack = 0.25;
    orig.dockOnLeft = true;
    orig.uiOpacity = 0.85f;
    auto text = aether::serializeConfigText(orig);
    auto parsed = aether::parseConfigText(text);
    AETHER_EXPECT_TRUE(parsed.tpsMode == orig.tpsMode);
    AETHER_EXPECT_TRUE(parsed.accelMode == orig.accelMode);
    AETHER_EXPECT_NEAR(parsed.targetTPS, 1'000'000.0, 1e-6);
    AETHER_EXPECT_NEAR(parsed.speedhack, 0.25, 1e-9);
    AETHER_EXPECT_TRUE(parsed.dockOnLeft);
    AETHER_EXPECT_NEAR(parsed.uiOpacity, 0.85, 1e-5);
}

AETHER_TEST(format_frequency_label_handles_hz_khz_mhz) {
    AETHER_EXPECT_TRUE(aether::formatFrequencyLabel(240.0) == "240Hz");
    AETHER_EXPECT_TRUE(aether::formatFrequencyLabel(10'080.0) == "10kHz");
    AETHER_EXPECT_TRUE(aether::formatFrequencyLabel(248'000.0) == "248kHz");
    AETHER_EXPECT_TRUE(aether::formatFrequencyLabel(1'000'080.0) == "1.0MHz");
    AETHER_EXPECT_TRUE(aether::formatFrequencyLabel(10'000'000.0) == "10.0MHz");
}

AETHER_TEST_MAIN()
