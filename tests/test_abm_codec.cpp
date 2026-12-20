// tests/test_abm_codec.cpp
// C++23 / host unit tests / Task 2 varint, crc32 & .abm v1 codec / AetherBot

#include "formats/abm_codec.hpp"
#include "formats/crc32.hpp"
#include "formats/varint.hpp"
#include "test_harness.hpp"

#include <cstring>

using namespace aether;
using namespace aether::formats;

static MacroData makeSampleSilentMacro() {
    MacroData m{};
    m.metadata.initialTpsMode = TPSMode::InputPrecision;
    m.metadata.initialAccelMode = HighTPSAccelMode::Decimation;
    m.metadata.initialTPS = 1'000'000.0;
    m.metadata.initialSubTickDivisor = 4167;
    m.metadata.fixInterval = 60;
    m.metadata.platformer = true;
    m.metadata.levelId = 987654321;
    m.metadata.totalTicks = 250'000;
    m.metadata.createdEpochSec = 1797720000ull;
    m.metadata.rngSeed = 0x1337C0DEu;
    m.metadata.levelName = "Silent Circles 1M";
    m.metadata.author = "aether";
    m.metadata.botVersion = "AetherBot 1.0.0";

    m.actions = {
        {10, 0, 0, PlayerButton::Jump, true},
        {42, 3199, 0, PlayerButton::Jump, false},
        {120, 4166, 1, PlayerButton::Left, true},
        {249'999, 12, 1, PlayerButton::Right, false},
    };

    PhysicsFix fx{};
    fx.tick = 42;
    fx.hasP2 = true;
    fx.p1 = {1234.5, 567.25, -8.125, 3.5f, 12.75f, state_flags::kUpsideDown | state_flags::kOnSlope};
    fx.p2 = {1234.5, 220.0, 4.0, 0.0f, -5.5f, state_flags::kMini | state_flags::kDualActive};
    m.fixes.push_back(fx);

    m.bookmarks = {
        {120, "Ship Corridor"},
        {150'000, "1M Spam"},
    };

    m.tpsChanges = {
        {120, TPSMode::TrueHighTPS, HighTPSAccelMode::TurboPlayerSubstep, 1'000'000.0, 1},
        {200'000, TPSMode::InputPrecision, HighTPSAccelMode::Decimation, 240.0, 4167},
    };
    return m;
}

AETHER_TEST(varint_roundtrip_and_overflow_rejection) {
    std::vector<uint8_t> buf;
    const uint64_t vals[] = {0, 1, 127, 128, 4167, 1'000'000, (1ull << 42) + 77, UINT64_MAX};
    for (uint64_t v : vals) writeVarint64(buf, v);
    size_t off = 0;
    for (uint64_t expected : vals) {
        uint64_t got = 0;
        AETHER_EXPECT_TRUE(readVarint64(buf, off, got));
        AETHER_EXPECT_EQ(got, expected);
    }
    AETHER_EXPECT_EQ(off, buf.size());

    // 11 continuation bytes -> invalid varint64
    std::vector<uint8_t> bad(11, 0x80);
    size_t badOff = 0;
    uint64_t out = 0;
    AETHER_EXPECT_TRUE(!readVarint64(bad, badOff, out));
}

AETHER_TEST(crc32_known_ieee_vector) {
    const char* s = "123456789";
    auto span = std::span<const uint8_t>(reinterpret_cast<const uint8_t*>(s), 9);
    AETHER_EXPECT_EQ(computeCrc32(span), 0xCBF43926u);
}

AETHER_TEST(abm_roundtrip_full_sections_1m_tps) {
    auto orig = makeSampleSilentMacro();
    auto enc = encodeAbm(orig);
    AETHER_EXPECT_TRUE(enc.has_value());
    auto dec = decodeAbm(*enc);
    AETHER_EXPECT_TRUE(dec.has_value());
    AETHER_EXPECT_TRUE(*dec == orig);
}

AETHER_TEST(abm_rejects_corrupted_crc32_and_bad_magic) {
    auto orig = makeSampleSilentMacro();
    auto enc = encodeAbm(orig);
    AETHER_EXPECT_TRUE(enc.has_value());

    auto flipped = *enc;
    flipped[flipped.size() / 2] ^= 0x01;
    auto decBadCrc = decodeAbm(flipped);
    AETHER_EXPECT_TRUE(!decBadCrc.has_value());
    AETHER_EXPECT_TRUE(decBadCrc.error().find("CRC") != std::string::npos);

    auto badMagic = *enc;
    badMagic[0] = 'X';
    badMagic[1] = 'X';
    // Recompute valid CRC so magic check specifically triggers
    uint32_t newCrc = computeCrc32(std::span<const uint8_t>(badMagic.data(), badMagic.size() - 4));
    std::memcpy(badMagic.data() + badMagic.size() - 4, &newCrc, 4);
    auto decBadMagic = decodeAbm(badMagic);
    AETHER_EXPECT_TRUE(!decBadMagic.has_value());
    AETHER_EXPECT_TRUE(decBadMagic.error().find("magic") != std::string::npos);
}

AETHER_TEST(abm_rejects_truncated_and_forged_huge_counts) {
    std::vector<uint8_t> empty;
    AETHER_EXPECT_TRUE(!decodeAbm(empty).has_value());

    auto orig = makeSampleSilentMacro();
    auto enc = encodeAbm(orig);
    AETHER_EXPECT_TRUE(enc.has_value());

    // Every prefix shorter than full payload must fail cleanly without crash
    for (size_t cut = 0; cut < enc->size(); ++cut) {
        auto res = decodeAbm(std::span<const uint8_t>(enc->data(), cut));
        AETHER_EXPECT_TRUE(!res.has_value());
    }

    // Forge inputCount = 0xFFFFFFFF at header offset 52 with valid CRC
    auto forged = *enc;
    uint32_t huge = 0xFFFFFFFFu;
    std::memcpy(forged.data() + 52, &huge, 4);
    uint32_t crc = computeCrc32(std::span<const uint8_t>(forged.data(), forged.size() - 4));
    std::memcpy(forged.data() + forged.size() - 4, &crc, 4);
    auto resForged = decodeAbm(forged);
    AETHER_EXPECT_TRUE(!resForged.has_value());
}

AETHER_TEST_MAIN()
