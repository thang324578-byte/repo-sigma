// tests/test_interop_codecs.cpp
// C++23 / host unit tests / Task 3 .gdr2, .slc v2/v3 & codec registry / AetherBot

#include "formats/codec_registry.hpp"
#include "formats/gdr2_codec.hpp"
#include "formats/slc_codec.hpp"
#include "test_harness.hpp"

using namespace aether;
using namespace aether::formats;

AETHER_TEST(gdr2_roundtrip_classic_and_subtick_expansion) {
    MacroData m{};
    m.metadata.initialTpsMode = TPSMode::InputPrecision;
    m.metadata.initialTPS = 240.0;
    m.metadata.initialSubTickDivisor = 10; // effective 2400 Hz
    m.metadata.levelName = "Tax Evasion";
    m.metadata.author = "aether";
    m.actions = {
        {5, 0, 0, PlayerButton::Jump, true},
        {5, 5, 0, PlayerButton::Jump, false},
        {10, 3, 1, PlayerButton::Jump, true},
    };
    PhysicsFix fx{};
    fx.tick = 5;
    fx.hasP2 = false;
    fx.p1 = {100.0, 200.0, 4.5, 0.0f, 15.0f, state_flags::kOnGround};
    m.fixes.push_back(fx);

    ExportOptions expandOpts{};
    expandOpts.expandSubTicksToEffectiveTPS = true;
    expandOpts.includePhysicsFixes = true;

    auto enc = encodeGdr2(m, expandOpts);
    AETHER_EXPECT_TRUE(enc.has_value());
    AETHER_EXPECT_TRUE(enc->warning.empty());

    auto dec = decodeGdr2(enc->bytes);
    AETHER_EXPECT_TRUE(dec.has_value());
    AETHER_EXPECT_NEAR(dec->metadata.initialTPS, 2400.0, 1e-6);
    AETHER_EXPECT_EQ(dec->actions.size(), 3u);
    AETHER_EXPECT_EQ(dec->actions[0].tick, 50ull);
    AETHER_EXPECT_EQ(dec->actions[1].tick, 55ull);
    AETHER_EXPECT_EQ(dec->actions[2].tick, 103ull);
    AETHER_EXPECT_EQ(dec->actions[2].player, 1u);
    AETHER_EXPECT_EQ(dec->fixes.size(), 1u);
    AETHER_EXPECT_EQ(dec->fixes[0].tick, 50ull);

    // Non-expanded export drops sub-offsets and emits non-empty warning
    ExportOptions snapOpts{};
    snapOpts.expandSubTicksToEffectiveTPS = false;
    auto encSnap = encodeGdr2(m, snapOpts);
    AETHER_EXPECT_TRUE(encSnap.has_value());
    AETHER_EXPECT_TRUE(!encSnap->warning.empty());
}

AETHER_TEST(slc_v2_and_v3_roundtrip_and_malformed_rejection) {
    MacroData m{};
    m.metadata.initialTpsMode = TPSMode::TrueHighTPS;
    m.metadata.initialTPS = 248'000.0;
    m.metadata.initialSubTickDivisor = 1;
    m.metadata.levelName = "Ballistic Wistfully";
    m.actions = {
        {1000, 0, 0, PlayerButton::Jump, true},
        {12500, 0, 0, PlayerButton::Jump, false},
        {90000, 0, 1, PlayerButton::Left, true},
    };

    for (uint8_t ver : {uint8_t{2}, uint8_t{3}}) {
        ExportOptions opts{};
        opts.slcVersion = ver;
        auto enc = encodeSlc(m, opts);
        AETHER_EXPECT_TRUE(enc.has_value());

        auto dec = decodeSlc(enc->bytes);
        AETHER_EXPECT_TRUE(dec.has_value());
        AETHER_EXPECT_NEAR(dec->metadata.initialTPS, 248'000.0, 1e-6);
        AETHER_EXPECT_EQ(dec->actions.size(), 3u);
        AETHER_EXPECT_TRUE(dec->actions == m.actions);

        // Truncated buffers must fail cleanly
        for (size_t cut = 0; cut < enc->bytes.size(); ++cut) {
            auto bad = decodeSlc(std::span<const uint8_t>(enc->bytes.data(), cut));
            AETHER_EXPECT_TRUE(!bad.has_value());
        }
    }

    // GDR2 malformed / empty rejection
    std::vector<uint8_t> junk = {'B', 'A', 'D', '!', 0, 1, 2};
    AETHER_EXPECT_TRUE(!decodeGdr2(junk).has_value());
    AETHER_EXPECT_TRUE(!decodeSlc(junk).has_value());
}

AETHER_TEST(codec_registry_handles_asp_fs_no_dot_extensions) {
    AETHER_EXPECT_TRUE(formatFromExtension("abm") == MacroFormat::Abm);
    AETHER_EXPECT_TRUE(formatFromExtension(".GDR2") == MacroFormat::Gdr2);
    AETHER_EXPECT_TRUE(formatFromExtension("gdr2") == MacroFormat::Gdr2);
    AETHER_EXPECT_TRUE(formatFromExtension("slc") == MacroFormat::Slc);
    AETHER_EXPECT_TRUE(formatFromExtension(".SLC") == MacroFormat::Slc);
    AETHER_EXPECT_TRUE(!formatFromExtension("txt").has_value());
    AETHER_EXPECT_TRUE(!formatFromExtension("").has_value());

    MacroData m{};
    m.metadata.initialTpsMode = TPSMode::TrueHighTPS;
    m.metadata.initialTPS = 1'000'000.0;
    m.metadata.initialSubTickDivisor = 1;
    m.actions.push_back({42, 0, 0, PlayerButton::Jump, true});

    for (auto fmt : {MacroFormat::Abm, MacroFormat::Gdr2, MacroFormat::Slc}) {
        auto enc = encodeByFormat(fmt, m, ExportOptions{});
        AETHER_EXPECT_TRUE(enc.has_value());
        auto dec = decodeByFormat(fmt, enc->bytes);
        AETHER_EXPECT_TRUE(dec.has_value());
        AETHER_EXPECT_EQ(dec->actions.size(), 1u);
        AETHER_EXPECT_EQ(dec->actions[0].tick, 42ull);
    }
}

AETHER_TEST_MAIN()
