# AetherBot Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Build AetherBot (`aether.aetherbot`), a Geode v6 macro bot for Geometry Dash 2.209 Android featuring unlocked 3-tier High-TPS (`240` to `100k`/`1M+` TPS), deterministic zero-desync playback with `.abm`/`.gdr2`/`.slc` support, Practice Fix, Multi-Scale Forward/Backward Frame Stepper, Speedhack + FMOD sync, Auto-Safe Mode, Trajectory/Hitbox viewers, and a touch-first native Cocos2d-x Glass UI built via GitHub Actions CI.

**Architecture:** Split cleanly into two layers: (1) a zero-dependency portable C++23 core (`src/state`, `src/engine/tps_clock`, `src/macro`, `src/formats`, `src/tools/*_core`, `src/ui/editor_viewmodel`) thoroughly verified by native `clang++ -std=c++23` host unit tests, and (2) a thin Geode v6 / Cocos2d-x runtime layer (`src/hooks`, `src/ui`) wired via `$modify` hooks and compiled for `Android64` + `Android32` by `geode-sdk/build-geode-mod@v6`.

**Tech Stack:** C++23, Geode SDK `v6.0.0+` (`asp::fs`, `geode::Label`, Broma bindings), Cocos2d-x, FMOD, CMake `3.21+`, `clang++` (host TDD), GitHub Actions (`geode-sdk/build-geode-mod@v6`).

**Spec:** [docs/superpowers/specs/2026-12-20-aetherbot-design.md](../specs/2026-12-20-aetherbot-design.md)

## Global Constraints

- Target GD `2.209` on Android (`Android64` + `Android32`), Geode `v6.0.0+`, C++23 (`CMAKE_CXX_STANDARD 23`).
- Use `asp::fs` exclusively for filesystem operations in Geode runtime code — zero `std::filesystem`; remember `asp::fs::Path::extension()` omits the leading dot (`"abm"`, `"gdr2"`, `"slc"`).
- Use `geode::Label` for UI text — zero legacy `CCLabelBMFont` helpers and zero removed `Task.hpp`.
- Zero raw memory byte patches; use Geode Broma `$modify` hooks only (`g_bypassModifiedDelta` contract in `GJBaseGameLayer::getModifiedDelta`).
- No artificial TPS ceiling: `targetTPS` accepts arbitrary values `>= 60.0` (tested up to `10,000,000+` TPS) with `uint64_t` ticks, `double` accumulator, and `uint32_t` `subTickDivisor` (default `4,167` = `1,000,080 Hz`).
- Never skip physics ticks under CPU load — clamp per-frame wall time via `Lock-Delta` budget (`18.0 ms` default) for deterministic slow-motion instead.
- Atomic `.abm` file persistence (write `.tmp` then rename) with IEEE `CRC32` footer verification.
- UI touch isolation at Cocos2d-x targeted touch priority `-500` so UI taps never bleed into gameplay jumps; >= `44pt` touch targets.
- Auto-Safe Mode latches per attempt until a clean `resetLevel()` with all bot features disengaged.
- Every acquire has a paired reverse release (`CheckpointObject` side-table cleanup, FMOD DSP detach/release, `DecimationScope` RAII, trajectory `m_hasBeenActivated` rollback log).

## Review Focus

1. **Corrupted, truncated, or forged-count binary macro files (`.abm`, `.gdr2`, `.slc`)**: Loading empty files, bad magic, flipped CRC32 bits, truncated varints, or forged `inputCount = 0xFFFFFFFF` must fail cleanly with a structured error without crashing or OOM allocating. *(Pinned in Task 2 & Task 3)*
2. **Extreme Silent TPS & timing spikes (`1,000,000+` TPS, `NaN`/`0`/`-1` TPS, app-background `dt = 30.0s`)**: `TPSClock` must reject invalid TPS, clamp `dt <= 0.1s`, keep exact `double` step monotonicity over `600,000,000` ticks with zero drift, and cap ticks cleanly under `Lock-Delta` without skipping tick indices. *(Pinned in Task 4)*
3. **Practice respawn held-input & mid-level TPS-switch rollback**: Loading a checkpoint must truncate actions/fixes/TPS changes after `cp.tick`, restore the exact active TPS/accel mode at `cp.tick`, and emit explicit press/release reconciliation when currently held fingers disagree with `cp.heldMask`. *(Pinned in Task 5)*
4. **Mid-attempt Safe Mode toggle-off bypass**: Turning off Recording, Playback, Speedhack, Hitbox, or Trajectory at 99% must keep Safe Mode latched for the remainder of the attempt until a clean `resetLevel()` with all features off. *(Pinned in Task 6)*
5. **Macro Editor negative-tick underflow & ordering corruption on 50k+ inputs**: Nudging tick `0` by `-10T` or batch-shifting a tail backward past `0` must clamp at `0` (never wrap `uint64_t`), preserve ascending tick sort order, and fully reverse on `undo()`. *(Pinned in Task 7)*

---

### Task 1: Project Scaffolding, CI Workflow, Canonical Types & Bot Config

**Files:**
- Create: `.gitignore`
- Create: `mod.json`
- Create: `CMakeLists.txt`
- Create: `.github/workflows/build.yml`
- Create: `src/macro/macro_types.hpp`
- Create: `src/state/bot_config.hpp`
- Create: `src/state/bot_config.cpp`
- Create: `scripts/run_host_tests.sh`
- Create: `tests/test_harness.hpp`
- Test: `tests/test_config_types.cpp`

**Interfaces:**
- Consumes: none (foundation task).
- Produces:
  - `aether::TPSMode`, `aether::HighTPSAccelMode`, `aether::PlayerButton`, `aether::FrameFixMode`, `aether::StepStrideKind`
  - `aether::InputAction`, `aether::PlayerStateFix`, `aether::PhysicsFix`, `aether::Bookmark`, `aether::TPSChangeEvent`, `aether::MacroMetadata`, `aether::MacroData`
  - `aether::BotConfig` + `aether::sanitizeConfig(BotConfig)` + `aether::resolveStepStride(StepStrideKind, double targetTPS) -> uint64_t` + `aether::computeSubTickDivisor(double targetInputHz) -> uint32_t`
  - `tests/test_harness.hpp` (`AETHER_TEST`, `AETHER_EXPECT_EQ`, `AETHER_EXPECT_TRUE`, `AETHER_EXPECT_NEAR`)

- [ ] **Step 1: Initialize git repository and create `tests/test_harness.hpp` + failing `tests/test_config_types.cpp`**

Initialize git in `/storage/emulated/0/Documents/geode` if `.git` does not exist. Create minimal header-only `tests/test_harness.hpp` and write `tests/test_config_types.cpp`:

```cpp
AETHER_TEST(default_config_values_match_spec) {
    aether::BotConfig cfg{};
    AETHER_EXPECT_TRUE(cfg.tpsMode == aether::TPSMode::InputPrecision);
    AETHER_EXPECT_TRUE(cfg.accelMode == aether::HighTPSAccelMode::Decimation);
    AETHER_EXPECT_NEAR(cfg.targetTPS, 240.0, 1e-9);
    AETHER_EXPECT_EQ(cfg.subTickDivisor, 4167u); // 240 * 4167 = 1,000,080 Hz
    AETHER_EXPECT_NEAR(cfg.cpuBudgetMs, 18.0, 1e-9);
    AETHER_EXPECT_EQ(cfg.backstepBufferSize, 240u);
    AETHER_EXPECT_EQ(cfg.autoCheckpointInterval, 480u);
    AETHER_EXPECT_TRUE(cfg.triggerSafeBackstep);
    AETHER_EXPECT_TRUE(cfg.frameFixMode == aether::FrameFixMode::OnInput);
}

AETHER_TEST(unlocked_tps_and_stride_calculation) {
    AETHER_EXPECT_EQ(aether::resolveStepStride(aether::StepStrideKind::OneTick, 1'000'000.0), 1ull);
    AETHER_EXPECT_EQ(aether::resolveStepStride(aether::StepStrideKind::HundredTicks, 1'000'000.0), 100ull);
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

    aether::BotConfig silent{};
    silent.targetTPS = 10'000'000.0; // 10M TPS unlocked
    AETHER_EXPECT_NEAR(aether::sanitizeConfig(silent).targetTPS, 10'000'000.0, 1e-6);
}
```

- [ ] **Step 2: Run test to verify it fails**

Run: `clang++ -std=c++23 -Isrc -Itests tests/test_config_types.cpp src/state/bot_config.cpp -o $TMPDIR/test_config_types`
Expected: FAIL (missing `src/macro/macro_types.hpp` and `src/state/bot_config.hpp/.cpp`).

- [ ] **Step 3: Create scaffolding files (`mod.json`, `CMakeLists.txt`, `.github/workflows/build.yml`, `.gitignore`) and implement `src/macro/macro_types.hpp` & `src/state/bot_config.hpp/.cpp`**

- `mod.json`: `"geode": "v6.0.0"`, `"gd": { "android": "2.209" }`, `"id": "aether.aetherbot"`, `"name": "AetherBot"`, `"version": "v1.0.0"`, `"developer": "aether"`.
- `CMakeLists.txt`: C++23, splits `AETHER_CORE_SOURCES` (portable core) and `AETHER_GEODE_SOURCES` (hooks & Cocos2d-x UI), uses `add_library(${PROJECT_NAME} SHARED ...)`, `add_subdirectory($ENV{GEODE_SDK} ...)`, `setup_geode_mod(${PROJECT_NAME})`.
- `.github/workflows/build.yml`: two jobs — `unit-tests` (runs `bash scripts/run_host_tests.sh` on `ubuntu-latest` with `clang++ -std=c++23`) and `build` + `package` using `geode-sdk/build-geode-mod@v6` for `Android64` and `Android32` + `geode-sdk/build-geode-mod/combine@v6` + artifact upload.
- `scripts/run_host_tests.sh`: compiles & runs every present host test binary with `clang++ -std=c++23 -Wall -Wextra` into `$TMPDIR`.
- `src/macro/macro_types.hpp`: exact structs and enums from Spec Section 5.3 (`InputAction` with `uint64_t tick`, `uint32_t subOffset`; `PlayerStateFix`; `PhysicsFix`; `Bookmark`; `TPSChangeEvent`; `MacroMetadata`; `MacroData`).
- `src/state/bot_config.hpp/.cpp`: `BotConfig` struct with all Spec defaults + `sanitizeConfig`, `resolveStepStride`, `computeSubTickDivisor`, and lightweight key-value serialization helpers (`serializeConfigText` / `parseConfigText`).

- [ ] **Step 4: Run test to verify it passes**

Run: `clang++ -std=c++23 -Wall -Wextra -Isrc -Itests tests/test_config_types.cpp src/state/bot_config.cpp -o $TMPDIR/test_config_types && $TMPDIR/test_config_types`
Expected: PASS (all 3 tests green, zero compiler warnings).

- [ ] **Step 5: Commit**

```bash
git add .gitignore mod.json CMakeLists.txt .github/workflows/build.yml src/macro/macro_types.hpp src/state/bot_config.hpp src/state/bot_config.cpp tests/test_harness.hpp tests/test_config_types.cpp docs/superpowers/specs/2026-12-20-aetherbot-design.md docs/superpowers/plans/2026-12-20-aetherbot.md
git commit -m "scaffold geode v6 project, ci workflow, canonical macro types and config"
```

---

### Task 2: Binary Primitives (`varint`, `crc32`) & Native `.abm` v1 Codec

**Files:**
- Create: `src/formats/varint.hpp`
- Create: `src/formats/crc32.hpp`
- Create: `src/formats/crc32.cpp`
- Create: `src/formats/abm_codec.hpp`
- Create: `src/formats/abm_codec.cpp`
- Test: `tests/test_abm_codec.cpp`

**Interfaces:**
- Consumes: `aether::MacroData`, `aether::InputAction`, `aether::PhysicsFix`, `aether::Bookmark`, `aether::TPSChangeEvent` from `src/macro/macro_types.hpp`.
- Produces:
  - `aether::formats::writeVarint64(std::vector<uint8_t>&, uint64_t)` / `readVarint64(std::span<const uint8_t>, size_t& offset, uint64_t& out) -> bool`
  - `aether::formats::writeVarint32(std::vector<uint8_t>&, uint32_t)` / `readVarint32(std::span<const uint8_t>, size_t& offset, uint32_t& out) -> bool`
  - `aether::formats::computeCrc32(std::span<const uint8_t>) -> uint32_t`
  - `aether::formats::CodecResult<T>` (`std::expected<T, std::string>`)
  - `aether::formats::encodeAbm(const aether::MacroData&) -> CodecResult<std::vector<uint8_t>>`
  - `aether::formats::decodeAbm(std::span<const uint8_t>) -> CodecResult<aether::MacroData>`

- [ ] **Step 1: Write failing tests in `tests/test_abm_codec.cpp`**

Include round-trip fidelity (1M TPS macro with `uint32_t` sub-offsets, dual `PhysicsFix`, bookmarks, mid-level `TPSChangeEvent`) AND Review Focus #1 failure modes:

```cpp
AETHER_TEST(abm_roundtrip_full_sections_1m_tps) {
    // Build MacroData with targetTPS=1'000'000.0, subTickDivisor=4167,
    // P1+P2 actions (Jump/Left/Right), dual PhysicsFix, 2 Bookmarks, 2 TPSChangeEvents.
    // Encode -> Decode -> verify every field matches bit-for-bit.
}

AETHER_TEST(abm_rejects_corrupted_crc32_and_bad_magic) {
    // Flip 1 byte in encoded payload -> decodeAbm returns error containing "CRC".
    // Overwrite magic "ABM1" -> "XXXX" -> decodeAbm returns error containing "magic".
}

AETHER_TEST(abm_rejects_truncated_and_forged_huge_counts) {
    // Empty span -> error.
    // Truncate valid buffer at every offset in [0..len-1] -> never crashes, returns error.
    // Forge inputCount = 0xFFFFFFFF in header -> rejected immediately before reserve() OOM.
}
```

- [ ] **Step 2: Run test to verify it fails**

Run: `clang++ -std=c++23 -Isrc -Itests tests/test_abm_codec.cpp src/formats/crc32.cpp src/formats/abm_codec.cpp -o $TMPDIR/test_abm_codec`
Expected: FAIL (missing headers/sources).

- [ ] **Step 3: Implement `varint.hpp`, `crc32.hpp/.cpp`, and `abm_codec.hpp/.cpp`**

- Follow Spec Section 5.4 `.abm` v1 exact little-endian layout (magic `"ABM1"`, version `1`, `flags` bits 0..3, `tpsMode`, `accelMode`, `targetTPS`, `subTickDivisor`, `fixInterval`, counts, `str16` strings, Sections 1–4, IEEE `CRC32` footer).
- Guard every count against remaining buffer size (`inputCount <= remainingBytes / 2`, etc.) before `reserve()` so forged files can never trigger OOM.
- Verify `CRC32` over `[0 .. size - 4)` before parsing any section.

- [ ] **Step 4: Run test to verify it passes**

Run: `clang++ -std=c++23 -Wall -Wextra -Isrc -Itests tests/test_abm_codec.cpp src/formats/crc32.cpp src/formats/abm_codec.cpp -o $TMPDIR/test_abm_codec && $TMPDIR/test_abm_codec`
Expected: PASS (all tests green).

- [ ] **Step 5: Commit**

```bash
git add src/formats/varint.hpp src/formats/crc32.hpp src/formats/crc32.cpp src/formats/abm_codec.hpp src/formats/abm_codec.cpp tests/test_abm_codec.cpp
git commit -m "implement varint, crc32 and native .abm v1 binary codec"
```

---

### Task 3: Ecosystem Interop Codecs (`.gdr2`, `.slc` v2/v3) & Format Registry

**Files:**
- Create: `src/formats/gdr2_codec.hpp`
- Create: `src/formats/gdr2_codec.cpp`
- Create: `src/formats/slc_codec.hpp`
- Create: `src/formats/slc_codec.cpp`
- Create: `src/formats/codec_registry.hpp`
- Create: `src/formats/codec_registry.cpp`
- Test: `tests/test_interop_codecs.cpp`

**Interfaces:**
- Consumes: `aether::MacroData`, `aether::formats::varint`, `aether::formats::CodecResult`, `abm_codec`.
- Produces:
  - `aether::formats::ExportOptions { bool expandSubTicksToEffectiveTPS = true; bool includePhysicsFixes = true; uint8_t slcVersion = 3; }`
  - `aether::formats::ExportOutput { std::vector<uint8_t> bytes; std::string warning; }`
  - `aether::formats::encodeGdr2(const aether::MacroData&, const ExportOptions&) -> CodecResult<ExportOutput>`
  - `aether::formats::decodeGdr2(std::span<const uint8_t>) -> CodecResult<aether::MacroData>`
  - `aether::formats::encodeSlc(const aether::MacroData&, const ExportOptions&) -> CodecResult<ExportOutput>`
  - `aether::formats::decodeSlc(std::span<const uint8_t>) -> CodecResult<aether::MacroData>`
  - `aether::formats::MacroFormat { Abm, Gdr2, Slc }`
  - `aether::formats::formatFromExtension(std::string_view extNoDot) -> std::optional<MacroFormat>` (handles both `"abm"` and `".abm"` case-insensitively to prevent `asp::fs` dot mismatches)
  - `aether::formats::encodeByFormat(MacroFormat, const aether::MacroData&, const ExportOptions&) -> CodecResult<ExportOutput>`
  - `aether::formats::decodeByFormat(MacroFormat, std::span<const uint8_t>) -> CodecResult<aether::MacroData>`

- [ ] **Step 1: Write failing tests in `tests/test_interop_codecs.cpp`**

```cpp
AETHER_TEST(gdr2_roundtrip_classic_and_subtick_expansion) {
    // Encode InputPrecision macro with subOffset > 0 and expandSubTicksToEffectiveTPS=true.
    // Verify exported framerate = 240 * subTickDivisor and decoded ticks map accurately.
    // Also test expandSubTicksToEffectiveTPS=false sets non-empty warning string.
}

AETHER_TEST(slc_v2_and_v3_roundtrip_and_malformed_rejection) {
    // Encode SLC v2 & SLC v3 at 248,000 TPS -> decode -> verify TPS & actions match.
    // Pass truncated/corrupted buffers -> clean error, zero crash.
}

AETHER_TEST(codec_registry_handles_asp_fs_no_dot_extensions) {
    AETHER_EXPECT_TRUE(formatFromExtension("abm") == MacroFormat::Abm);
    AETHER_EXPECT_TRUE(formatFromExtension(".GDR2") == MacroFormat::Gdr2);
    AETHER_EXPECT_TRUE(formatFromExtension("slc") == MacroFormat::Slc);
    AETHER_EXPECT_TRUE(!formatFromExtension("txt").has_value());
}
```

- [ ] **Step 2: Run test to verify it fails**

Run: `clang++ -std=c++23 -Isrc -Itests tests/test_interop_codecs.cpp src/formats/crc32.cpp src/formats/abm_codec.cpp src/formats/gdr2_codec.cpp src/formats/slc_codec.cpp src/formats/codec_registry.cpp -o $TMPDIR/test_interop_codecs`
Expected: FAIL (missing codec files).

- [ ] **Step 3: Implement `gdr2_codec`, `slc_codec`, and `codec_registry`**

- `gdr2_codec`: implements compact GDReplayFormat v2 binary framing (magic `"GDR2"`, metadata block, framerate, varint delta-encoded inputs, optional physics fix extension, bounds-checked against payload length).
- `slc_codec`: supports Silicate `.slc` v2 flat stream (`double tps` + input records) and v3 atom-framed stream (`"SLC3"` header + metadata/input atoms), cleanly auto-detecting version on import.
- `codec_registry`: normalizes leading `.` and ASCII lowercase before dispatching to `abm` / `gdr2` / `slc`.

- [ ] **Step 4: Run test to verify it passes**

Run: `clang++ -std=c++23 -Wall -Wextra -Isrc -Itests tests/test_interop_codecs.cpp src/formats/crc32.cpp src/formats/abm_codec.cpp src/formats/gdr2_codec.cpp src/formats/slc_codec.cpp src/formats/codec_registry.cpp -o $TMPDIR/test_interop_codecs && $TMPDIR/test_interop_codecs`
Expected: PASS.

- [ ] **Step 5: Commit**

```bash
git add src/formats/gdr2_codec.hpp src/formats/gdr2_codec.cpp src/formats/slc_codec.hpp src/formats/slc_codec.cpp src/formats/codec_registry.hpp src/formats/codec_registry.cpp tests/test_interop_codecs.cpp
git commit -m "implement .gdr2 and .slc v2/v3 codecs and format registry"
```

---

### Task 4: Unlocked 3-Tier TPS Clock, `InputPrecision` Sub-Stepper & Decimation Guard

**Files:**
- Create: `src/engine/tps_clock.hpp`
- Create: `src/engine/tps_clock.cpp`
- Create: `src/engine/decimation_guard.hpp`
- Create: `src/engine/decimation_guard.cpp`
- Test: `tests/test_tps_clock.cpp`

**Interfaces:**
- Consumes: `aether::TPSMode`, `aether::HighTPSAccelMode`, `aether::InputAction` from `src/macro/macro_types.hpp`.
- Produces:
  - `aether::engine::SubStepSlice { double dt; std::vector<aether::InputAction> actionsBeforeSlice; }`
  - `aether::engine::FramePlan { uint64_t ticksPlanned; double stepDt; bool cpuThrottled; double effectiveSpeedRatio; }`
  - `aether::engine::TPSClock`:
    - `configure(TPSMode, HighTPSAccelMode, double targetTPS, uint32_t subTickDivisor, double cpuBudgetMs, uint64_t lockDeltaTicksPerFrame)`
    - `reset()`
    - `accumulateFrame(float rawWallDt, double speedhack) -> uint64_t` (clamps `rawWallDt <= 0.1f`, advances `double` accumulator)
    - `consumeStep() -> double` (decrements accumulator by exact `stepDt`, increments `currentTick`)
    - `clampAfterBudgetHit()` (zeros leftover accumulator cleanly on CPU budget cap — deterministic slowdown, zero tick skip)
    - `buildInputPrecisionSlices(std::span<const InputAction> tickActions, uint32_t divisor) -> std::vector<SubStepSlice>` (invariant: `sum(slice.dt) == 1.0 / 240.0`)
    - `shouldRunFullTriggersOnSubStep(uint64_t tickIndex) const -> bool` (for `TurboPlayerSubstep`: true on `240Hz` outer cadence, false on intermediate player-only sub-steps; always true in `Decimation` & `StrictFullTick`)
    - `currentTick() const -> uint64_t`, `setCurrentTick(uint64_t, double accumulator)`
  - `aether::engine::DecimationState` & RAII `DecimationScope` + `BypassDeltaScope`:
    - `shouldSkipCamera() const`, `shouldSkipVisibility(float playerX, float playerY)`, `shouldSkipCosmeticVisuals() const`, `recordVisibilityRefresh(float x, float y)` (`180.0f` displacement safety threshold).

- [ ] **Step 1: Write failing tests in `tests/test_tps_clock.cpp`**

Pin Review Focus #2 (1M TPS drift, `dt = 30.0s` spike clamp, `NaN`/invalid TPS rejection, `InputPrecision` 1M Hz partition invariant, `TurboPlayerSubstep` 240Hz trigger cadence, `DecimationScope` 180px visibility safety threshold):

```cpp
AETHER_TEST(accumulator_1m_tps_zero_drift_and_dt_spike_clamp) {
    TPSClock clock;
    clock.configure(TPSMode::TrueHighTPS, HighTPSAccelMode::Decimation, 1'000'000.0, 4167, 18.0, 0);
    // Feed 600 frames of 1/60s -> verify exact 10,000,000 ticks with zero drift.
    // Feed huge background spike rawWallDt = 30.0f -> clamped to 0.1s (100,000 ticks max, never 30,000,000).
    // Configure NaN / 0 / -100 TPS -> safely falls back to 240.0.
}

AETHER_TEST(input_precision_1m_hz_substep_partition_sums_exact_240hz) {
    // 3 inputs inside 1 tick at subOffsets 0, 1000, 3500 with divisor 4167.
    // Verify slices cover exact intervals, actions placed at right boundaries,
    // and sum(slice.dt) == 1.0 / 240.0 within 1e-15.
    // 0 sub-offset inputs -> returns single slice with dt == 1.0 / 240.0 (0% overhead).
}

AETHER_TEST(turbo_player_substep_cadence_and_decimation_visibility_guard) {
    // At 240,000 TPS in TurboPlayerSubstep: full triggers fire every 1000 ticks (240Hz cadence).
    // In DecimationScope: visibility skipped while displacement < 180.0f, forced once >= 180.0f.
    // Scope destruction always restores flags (RAII reverse path).
}
```

- [ ] **Step 2: Run test to verify it fails**

Run: `clang++ -std=c++23 -Isrc -Itests tests/test_tps_clock.cpp src/engine/tps_clock.cpp src/engine/decimation_guard.cpp -o $TMPDIR/test_tps_clock`
Expected: FAIL (missing `tps_clock` & `decimation_guard`).

- [ ] **Step 3: Implement `tps_clock.hpp/.cpp` and `decimation_guard.hpp/.cpp`**

- Use integer-anchored tick stepping with `double m_accumulator` so `currentTick` never skips or drifts over `600,000,000+` ticks.
- Reject `!std::isfinite(tps) || tps < 60.0` by falling back to `240.0`.
- Implement `DecimationScope` and `BypassDeltaScope` as non-copyable RAII guards saving and restoring prior thread-local/global booleans on unwind.

- [ ] **Step 4: Run test to verify it passes**

Run: `clang++ -std=c++23 -Wall -Wextra -Isrc -Itests tests/test_tps_clock.cpp src/engine/tps_clock.cpp src/engine/decimation_guard.cpp -o $TMPDIR/test_tps_clock && $TMPDIR/test_tps_clock`
Expected: PASS.

- [ ] **Step 5: Commit**

```bash
git add src/engine/tps_clock.hpp src/engine/tps_clock.cpp src/engine/decimation_guard.hpp src/engine/decimation_guard.cpp tests/test_tps_clock.cpp
git commit -m "implement unlocked 3-tier tps clock, 1M Hz input sub-stepper and decimation guard"
```

---

### Task 5: Deterministic Macro Engine, Practice Fix & Two-Tier Backstep Buffer

**Files:**
- Create: `src/macro/macro_engine.hpp`
- Create: `src/macro/macro_engine.cpp`
- Create: `src/macro/backstep_buffer.hpp`
- Create: `src/macro/backstep_buffer.cpp`
- Test: `tests/test_macro_engine.cpp`

**Interfaces:**
- Consumes: `src/macro/macro_types.hpp`, `src/state/bot_config.hpp`.
- Produces:
  - `aether::macro::BotMode { Idle, Recording, Playing }`
  - `aether::macro::PlayerFullSnapshot` (all `PlayerObject` physics/slope/dash/platformer fields from Spec Section 5.3)
  - `aether::macro::GameStateSnapshot` (`timeWarp`, `totalTime`, `levelTime`, `currentProgress`, `dualMode`, `rngSeed`)
  - `aether::macro::ExtendedCheckpointState { uint64_t tick; double accumulator; TPSMode tpsMode; HighTPSAccelMode accelMode; double targetTPS; uint32_t subTickDivisor; uint8_t heldMask; PlayerFullSnapshot p1; PlayerFullSnapshot p2; bool hasP2; GameStateSnapshot gameState; }`
  - `aether::macro::MacroEngine`:
    - `setMode(BotMode)`, `mode() const`
    - `loadMacro(MacroData)`, `macro() const -> const MacroData&`, `mutableMacro() -> MacroData&`
    - `onLevelReset()` (Tick Zero Contract)
    - `recordInput(uint64_t tick, uint32_t subOffset, uint8_t player, PlayerButton, bool down)`
    - `recordPhysicsFix(const PhysicsFix&)`
    - `recordTPSChange(const TPSChangeEvent&)`
    - `collectPlaybackActionsForTick(uint64_t tick) -> std::vector<InputAction>`
    - `findPhysicsFixForTick(uint64_t tick, FrameFixMode) -> std::optional<PhysicsFix>`
    - `findTPSChangeForTick(uint64_t tick) -> std::optional<TPSChangeEvent>`
    - `onCheckpointCreated(uintptr_t cpKey, const ExtendedCheckpointState&)`
    - `onCheckpointRemoved(uintptr_t cpKey)`
    - `onCheckpointLoaded(uintptr_t cpKey, uint8_t currentPhysicalHeldMask) -> CheckpointRestoreResult` (returns restored state + exact reconciliation `std::vector<InputAction>` + truncated future tail!)
  - `aether::macro::BackstepBuffer`:
    - `configure(size_t capacity, bool triggerSafeMode)`
    - `pushStep(const ExtendedCheckpointState&)`
    - `planBackstep(uint64_t currentTick, uint64_t stride, std::span<const std::pair<uintptr_t, uint64_t>> availableCheckpoints) -> BackstepPlan` (`Tier1RingRestore` vs `Tier2CheckpointRewind` with exact `checkpointKey` and `fastForwardTargetTick`).

- [ ] **Step 1: Write failing tests in `tests/test_macro_engine.cpp`**

Pin Review Focus #3 (Practice checkpoint truncation + held-input reconciliation + mid-level TPS-switch rollback) and Two-Tier Backstep planning:

```cpp
AETHER_TEST(playback_dispatches_actions_fixes_and_midlevel_tps_changes) {
    // Record inputs at ticks 10, 50, TPS change to 1,000,000 at tick 100, input at tick 150.
    // Playback ticks 0..160 -> verify exact actions, FrameFixMode::OnInput vs Off, and TPSChange at tick 100.
}

AETHER_TEST(practice_checkpoint_truncates_future_and_reconciles_held_inputs) {
    // Record actions at ticks 10, 40 (down), 80, 120 + TPSChange at tick 90.
    // Save checkpoint at tick 50 with heldMask = P1_Jump held, TPS = 240.
    // Load checkpoint while physical heldMask = 0 (user released finger before respawn):
    //   1) Actions at 80 & 120 and TPSChange at 90 are truncated.
    //   2) Restored TPS = 240.
    //   3) Reconciliation emits release event for P1_Jump so gameplay stays synced.
}

AETHER_TEST(backstep_buffer_selects_tier1_or_tier2_trigger_safe_rewind) {
    // With triggerSafeMode=false and snapshot in ring -> returns Tier1RingRestore.
    // With triggerSafeMode=true and checkpoints at ticks [0, 480, 960], stepping back
    // from tick 1000 by stride 100 -> returns Tier2CheckpointRewind(cp=480, target=900).
    // Stepping back past tick 0 clamps safely to tick 0.
}
```

- [ ] **Step 2: Run test to verify it fails**

Run: `clang++ -std=c++23 -Isrc -Itests tests/test_macro_engine.cpp src/macro/macro_engine.cpp src/macro/backstep_buffer.cpp -o $TMPDIR/test_macro_engine`
Expected: FAIL (missing `macro_engine` & `backstep_buffer`).

- [ ] **Step 3: Implement `macro_engine.hpp/.cpp` and `backstep_buffer.hpp/.cpp`**

- Maintain monotonic cursor indices (`m_actionCursor`, `m_fixCursor`, `m_tpsCursor`) for `O(1)` per-tick playback lookup even on 2,000,000-input Silent macros.
- Side-table `std::unordered_map<uintptr_t, ExtendedCheckpointState>` cleared on `onCheckpointRemoved` and `onLevelReset`.
- `BackstepBuffer` uses fixed-capacity ring array (`std::vector<ExtendedCheckpointState>`) with head/count indices (zero per-frame heap churn).

- [ ] **Step 4: Run test to verify it passes**

Run: `clang++ -std=c++23 -Wall -Wextra -Isrc -Itests tests/test_macro_engine.cpp src/macro/macro_engine.cpp src/macro/backstep_buffer.cpp -o $TMPDIR/test_macro_engine && $TMPDIR/test_macro_engine`
Expected: PASS.

- [ ] **Step 5: Commit**

```bash
git add src/macro/macro_engine.hpp src/macro/macro_engine.cpp src/macro/backstep_buffer.hpp src/macro/backstep_buffer.cpp tests/test_macro_engine.cpp
git commit -m "implement deterministic macro engine, practice fix and two-tier backstep buffer"
```

---

### Task 6: Support Tool Cores — Auto-Safe Mode, Hitbox Culler & Trajectory Planner

**Files:**
- Create: `src/tools/safe_mode_state.hpp`
- Create: `src/tools/safe_mode_state.cpp`
- Create: `src/tools/hitbox_culler.hpp`
- Create: `src/tools/hitbox_culler.cpp`
- Create: `src/tools/trajectory_sim.hpp`
- Create: `src/tools/trajectory_sim.cpp`
- Test: `tests/test_tools_core.cpp`

**Interfaces:**
- Consumes: `src/state/bot_config.hpp`, `src/macro/macro_types.hpp`.
- Produces:
  - `aether::tools::SafeModeInputs { bool recording; bool playing; bool usedFrameStepper; TPSMode tpsMode; double targetTPS; double speedhack; bool trajectoryEnabled; bool hitboxEnabled; bool forceSafeMode; }`
  - `aether::tools::SafeModeState`: `evaluate(const SafeModeInputs&) -> bool`, `onCleanReset(const SafeModeInputs&)`, `isActive() const -> bool`, `isLatched() const -> bool`.
  - `aether::tools::HitboxKind { Solid, Hazard, Passable, PlayerOuter, PlayerInner }`, `HitboxRect { float x, y, w, h, rotationDeg; HitboxKind kind; }`, `cullToCamera(std::span<const HitboxRect>, float camLeft, float camRight, float margin = 120.0f) -> std::vector<HitboxRect>`.
  - `aether::tools::ActivationRollbackLog`: `record(uintptr_t objectKey, bool prevP1, bool prevP2)` (deduplicates so only the *first* pre-simulation state is stored!), `drainForRestore() -> std::vector<ActivationEntry>`, `clear()`.
  - `aether::tools::computeTrajectoryHorizonSteps(TPSMode, double targetTPS, double requestedHorizonSec, double budgetMs = 1.5) -> uint32_t`.

- [ ] **Step 1: Write failing tests in `tests/test_tools_core.cpp`**

Pin Review Focus #4 (Safe Mode per-attempt latch prevents 99% toggle-off exploit) + Hitbox culling + Trajectory activation rollback deduplication:

```cpp
AETHER_TEST(safe_mode_latches_for_entire_attempt_even_if_tools_disabled_at_99_percent) {
    SafeModeState sm;
    SafeModeInputs clean{}; // 240Hz InputPrecision, 1.0x, no tools
    AETHER_EXPECT_TRUE(!sm.evaluate(clean));

    SafeModeInputs withSpeed = clean;
    withSpeed.speedhack = 0.5;
    AETHER_EXPECT_TRUE(sm.evaluate(withSpeed));
    AETHER_EXPECT_TRUE(sm.isLatched());

    // Turn off speedhack mid-attempt -> MUST stay active!
    AETHER_EXPECT_TRUE(sm.evaluate(clean));

    // Only clean resetLevel() with all tools off clears the latch:
    sm.onCleanReset(clean);
    AETHER_EXPECT_TRUE(!sm.isActive());
}

AETHER_TEST(hitbox_culler_filters_200k_objects_to_camera_window) {
    // 10,000 objects spanning x=[0..100000], camera=[5000..5600], margin=120.
    // Verify only rects intersecting [4880..5720] are returned.
}

AETHER_TEST(activation_rollback_preserves_original_state_across_multiple_touches) {
    // Object 0x100 starts (false, false), touched twice -> rollback returns (false, false) once.
}
```

- [ ] **Step 2: Run test to verify it fails**

Run: `clang++ -std=c++23 -Isrc -Itests tests/test_tools_core.cpp src/tools/safe_mode_state.cpp src/tools/hitbox_culler.cpp src/tools/trajectory_sim.cpp -o $TMPDIR/test_tools_core`
Expected: FAIL.

- [ ] **Step 3: Implement `safe_mode_state`, `hitbox_culler`, and `trajectory_sim`**

- `SafeModeState::evaluate`: checks every condition from Spec Section 5.5 (`recording || playing || usedFrameStepper || tpsMode == TrueHighTPS || std::abs(targetTPS - 240.0) > 1e-6 || std::abs(speedhack - 1.0) > 1e-6 || trajectoryEnabled || hitboxEnabled || forceSafeMode`) and latches `m_latched = true`.
- `ActivationRollbackLog`: uses `std::unordered_set<uintptr_t>` seen-set + vector of first-seen `(key, prevP1, prevP2)` so repeated touches inside one trajectory rollout never overwrite the true original flag.

- [ ] **Step 4: Run test to verify it passes**

Run: `clang++ -std=c++23 -Wall -Wextra -Isrc -Itests tests/test_tools_core.cpp src/tools/safe_mode_state.cpp src/tools/hitbox_culler.cpp src/tools/trajectory_sim.cpp -o $TMPDIR/test_tools_core && $TMPDIR/test_tools_core`
Expected: PASS.

- [ ] **Step 5: Commit**

```bash
git add src/tools/safe_mode_state.hpp src/tools/safe_mode_state.cpp src/tools/hitbox_culler.hpp src/tools/hitbox_culler.cpp src/tools/trajectory_sim.hpp src/tools/trajectory_sim.cpp tests/test_tools_core.cpp
git commit -m "implement auto-safe mode latch, hitbox viewport culler and trajectory rollback core"
```

---

### Task 7: Virtualized Mobile Macro Editor ViewModel

**Files:**
- Create: `src/ui/editor_viewmodel.hpp`
- Create: `src/ui/editor_viewmodel.cpp`
- Test: `tests/test_editor_viewmodel.cpp`

**Interfaces:**
- Consumes: `aether::MacroData`, `aether::InputAction`, `aether::Bookmark` from `src/macro/macro_types.hpp`.
- Produces:
  - `aether::ui::EditorFilter { All, P1Only, P2Only, Bookmarks }`
  - `aether::ui::VisibleRow { size_t sourceIndex; uint64_t tick; double timeSec; uint8_t player; PlayerButton button; bool down; bool selected; }`
  - `aether::ui::EditorViewModel`:
    - `bind(aether::MacroData*)`
    - `setFilter(EditorFilter)`
    - `totalFilteredRows() const -> size_t`
    - `sliceVisibleRows(size_t firstRow, size_t maxRows) const -> std::vector<VisibleRow>` (O(visible) windowing for 50k+ ILL macros!)
    - `selectRow(size_t filteredRow)`
    - `nudgeSelected(int64_t deltaTicks) -> bool` (clamps >= 0, re-sorts stably, pushes undo record)
    - `flipSelectedDown() -> bool`
    - `insertAction(uint64_t tick, uint8_t player, PlayerButton, bool down)`
    - `deleteSelected() -> bool`
    - `shiftTailFromTick(uint64_t fromTick, int64_t deltaTicks) -> size_t` (clamps >= 0, maintains sorted order, single atomic undo step)
    - `undo() -> bool`, `redo() -> bool`, `canUndo() const -> bool`

- [ ] **Step 1: Write failing tests in `tests/test_editor_viewmodel.cpp`**

Pin Review Focus #5 (50k-input virtual windowing, negative-tick underflow clamp at `0`, sorted order preservation, full undo/redo):

```cpp
AETHER_TEST(editor_virtualizes_50000_actions_and_filters) {
    // Populate 50,000 actions alternating P1/P2.
    // setFilter(P1Only) -> totalFilteredRows() == 25,000.
    // sliceVisibleRows(12000, 12) returns exactly 12 rows with matching ticks.
}

AETHER_TEST(editor_nudge_and_batch_shift_clamp_zero_and_undo_cleanly) {
    // Actions at ticks [3, 10, 25].
    // Select tick 3, nudge(-10) -> clamps to 0 (never uint64_t max!).
    // shiftTailFromTick(10, -20) -> ticks [10, 25] shift to [0, 5], list remains sorted [0, 0, 5].
    // undo() -> restores [0, 10, 25]; undo() -> restores [3, 10, 25].
}
```

- [ ] **Step 2: Run test to verify it fails**

Run: `clang++ -std=c++23 -Isrc -Itests tests/test_editor_viewmodel.cpp src/ui/editor_viewmodel.cpp -o $TMPDIR/test_editor_viewmodel`
Expected: FAIL.

- [ ] **Step 3: Implement `editor_viewmodel.hpp/.cpp`**

- Store filtered index map rebuilt lazily when `dirty` flag is set; `sliceVisibleRows` iterates only `[firstRow .. min(end, firstRow + maxRows))`.
- Use saturating signed-to-unsigned addition (`delta < 0 && uint64_t(-delta) > tick ? 0 : tick + delta`) everywhere so `uint64_t` wraparound is impossible.
- Cap undo stack at `64` snapshots/deltas to keep mobile RAM predictable.

- [ ] **Step 4: Run test to verify it passes**

Run: `clang++ -std=c++23 -Wall -Wextra -Isrc -Itests tests/test_editor_viewmodel.cpp src/ui/editor_viewmodel.cpp -o $TMPDIR/test_editor_viewmodel && $TMPDIR/test_editor_viewmodel`
Expected: PASS.

- [ ] **Step 5: Commit**

```bash
git add src/ui/editor_viewmodel.hpp src/ui/editor_viewmodel.cpp tests/test_editor_viewmodel.cpp
git commit -m "implement virtualized mobile macro editor viewmodel with undo and underflow guards"
```

---

### Task 8: Geode v6 / GD 2.209 Runtime Hooks, Speedhack FMOD Sync & Visual Overlays

**Files:**
- Create: `src/state/bot_runtime.hpp`
- Create: `src/state/bot_runtime.cpp`
- Create: `src/hooks/speedhack_audio.hpp`
- Create: `src/hooks/speedhack_audio.cpp`
- Create: `src/hooks/game_layer_hooks.cpp`
- Create: `src/hooks/play_layer_hooks.cpp`
- Create: `src/hooks/visual_overlays.hpp`
- Create: `src/hooks/visual_overlays.cpp`
- Create: `src/main.cpp`
- Test: `tests/test_integration_flow.cpp`

**Interfaces:**
- Consumes: All core modules from Tasks 1–7 (`BotConfig`, `TPSClock`, `DecimationScope`, `MacroEngine`, `BackstepBuffer`, `SafeModeState`, `HitboxCuller`, `ActivationRollbackLog`, `codec_registry`).
- Produces:
  - `aether::BotRuntime::get()` singleton owning `BotConfig`, `TPSClock`, `MacroEngine`, `BackstepBuffer`, `SafeModeState`, and atomic `asp::fs` macro save/load/import/export methods (`saveMacroAtomic`, `loadMacroFile`, `listSavedMacros`).
  - Geode v6 `$modify` hooks:
    - `GJBaseGameLayer`: `update(float)`, `getModifiedDelta(float)` (`g_bypassModifiedDelta` contract), `handleButton(bool, int, bool)`, `updateCamera(float)`, `updateVisibility(float)`
    - `PlayLayer`: `init(GJGameLevel*, bool, bool)`, `resetLevel()`, `createCheckpoint()`, `loadFromCheckpoint(CheckpointObject*)`, `removeCheckpoint(bool)`, `levelComplete()`, `showNewBest(...)`, `updateProgressbar()`, `updateAttempts()`, destructor cleanup
    - `GJGameLevel::savePercentage`, `GameStatsManager::incrementStat` (Auto-Safe Mode)
    - `CCParticleSystemQuad::update`, `CCMotionStreak::update` (intermediate-step decimation)
    - `FMODAudioEngine`: channel pitch scaling + RAII `FMOD_DSP_TYPE_PITCHSHIFT` when `preservePitch` enabled
    - `VisualOverlays`: `CCDrawNode` hitbox layer + shadow `PlayerObject` Hold/Release dual-path trajectory with `ActivationRollbackLog` restoration.

- [ ] **Step 1: Write failing host integration test `tests/test_integration_flow.cpp`**

Verify end-to-end orchestration across `BotConfig` + `TPSClock` + `MacroEngine` + `BackstepBuffer` + `SafeModeState` + `abm_codec` + `gdr2_codec` + `slc_codec` (simulate recording a 1M TPS Silent segment with a mid-level TPS switch from 240Hz -> 1M TPS, practice checkpoint reload with held-input mismatch, backstep rewind, save `.abm`, export `.gdr2` & `.slc`, reload `.abm`, replay deterministically):

```cpp
AETHER_TEST(full_silent_recording_checkpoint_backstep_save_and_replay_flow) {
    // 1. Start at 240Hz InputPrecision, record P1 inputs.
    // 2. Drop checkpoint at tick 100, switch to TrueHighTPS 1,000,000 at tick 120, record inputs.
    // 3. Reload checkpoint -> verify TPS reverted to 240Hz & future inputs truncated.
    // 4. Re-switch to 1,000,000 TPS at tick 120, step forward via Multi-Scale 1/240s stride (4167 ticks).
    // 5. Encode .abm -> decode .abm -> export .gdr2 & .slc -> verify tick & TPS parity.
    // 6. Verify SafeMode latched throughout attempt and clears only on clean reset.
}
```

- [ ] **Step 2: Run integration test to verify it fails**

Run: `clang++ -std=c++23 -Isrc -Itests tests/test_integration_flow.cpp src/state/bot_config.cpp src/formats/crc32.cpp src/formats/abm_codec.cpp src/formats/gdr2_codec.cpp src/formats/slc_codec.cpp src/formats/codec_registry.cpp src/engine/tps_clock.cpp src/engine/decimation_guard.cpp src/macro/macro_engine.cpp src/macro/backstep_buffer.cpp src/tools/safe_mode_state.cpp -o $TMPDIR/test_integration_flow`
Expected: FAIL (until `test_integration_flow.cpp` assertions and runtime hooks are wired).

- [ ] **Step 3: Implement `bot_runtime`, `speedhack_audio`, `game_layer_hooks`, `play_layer_hooks`, `visual_overlays`, and `src/main.cpp`**

- Strictly use `asp::fs::Path`, `asp::fs::createDirAll`, `asp::fs::rename` (atomic `.tmp` -> `.abm`), and `geode::utils::file::pick` for external Android import/export.
- In `game_layer_hooks.cpp`: guard every `DecimationScope` / `BypassDeltaScope` with RAII; ensure `TurboPlayerSubstep` triggers full `GJBaseGameLayer::update` on the 240Hz cadence ticks and player-substep path on intermediate ticks; never drop ticks on CPU budget exhaustion (`clampAfterBudgetHit()`).
- In `speedhack_audio.cpp`: release FMOD pitch-shift DSP on disable and `PlayLayer` exit (zero leaked DSP handles).
- In `visual_overlays.cpp`: isolate trajectory simulation behind `g_inTrajectorySim` flag + shadow `PlayerObject` + `ActivationRollbackLog` atomic restore.

- [ ] **Step 4: Run full host unit + integration test suite**

Run: `clang++ -std=c++23 -Wall -Wextra -Isrc -Itests tests/test_integration_flow.cpp src/state/bot_config.cpp src/formats/crc32.cpp src/formats/abm_codec.cpp src/formats/gdr2_codec.cpp src/formats/slc_codec.cpp src/formats/codec_registry.cpp src/engine/tps_clock.cpp src/engine/decimation_guard.cpp src/macro/macro_engine.cpp src/macro/backstep_buffer.cpp src/tools/safe_mode_state.cpp -o $TMPDIR/test_integration_flow && $TMPDIR/test_integration_flow`
Expected: PASS.

- [ ] **Step 5: Commit**

```bash
git add src/state/bot_runtime.hpp src/state/bot_runtime.cpp src/hooks/speedhack_audio.hpp src/hooks/speedhack_audio.cpp src/hooks/game_layer_hooks.cpp src/hooks/play_layer_hooks.cpp src/hooks/visual_overlays.hpp src/hooks/visual_overlays.cpp src/main.cpp tests/test_integration_flow.cpp
git commit -m "implement geode v6 hooks, fmod speedhack sync, visual overlays and bot runtime"
```

---

### Task 9: Touch-First Native Glass UI, Quick Dock, Control Hub & Mobile Macro Editor

**Files:**
- Create: `src/ui/glass_theme.hpp`
- Create: `src/ui/glass_theme.cpp`
- Create: `src/ui/touch_blocker.hpp`
- Create: `src/ui/touch_blocker.cpp`
- Create: `src/ui/floating_pill.hpp`
- Create: `src/ui/floating_pill.cpp`
- Create: `src/ui/quick_dock.hpp`
- Create: `src/ui/quick_dock.cpp`
- Create: `src/ui/control_hub.hpp`
- Create: `src/ui/control_hub.cpp`
- Create: `src/ui/macro_editor_drawer.hpp`
- Create: `src/ui/macro_editor_drawer.cpp`
- Create: `src/ui/pause_clean_exit.cpp`
- Modify: `src/hooks/play_layer_hooks.cpp` (mount/unmount `AetherOverlayLayer` cleanly on `PlayLayer::init` / destructor)
- Modify: `scripts/run_host_tests.sh` (ensure all 8 host test binaries are registered)

**Interfaces:**
- Consumes: `aether::BotRuntime`, `aether::ui::EditorViewModel`, `aether::BotConfig`, Geode v6 `geode::Label`, Cocos2d-x `CCLayer` / `CCDrawNode` / `CCScale9Sprite`.
- Produces:
  - `aether::ui::AetherOverlayLayer` mounted at high Z-order on `PlayLayer`:
    - Passive top-left Status Pill (`REC`/`PLAY`/`STEP`, `T:...`, active TPS + accel mode + amber CPU throttle indicator, `SAFE` shield)
    - Draggable edge-snapping `FloatingPill` (`44x44pt`, 2s idle fade to 35%, tap opens `ControlHub`, 0.6s long-press toggles Showcase Clean Mode)
    - Edge `QuickDock` (Left/Right selectable, `48x44pt` buttons: `Pause/Run`, `-Step`, `+Step`, `Stride 1T/10T/100T/1kT/1/240s`, `P1 Hold` / dynamic `P2 Hold` / Platformer `[◀][▶][▲]`, `CP`, Speedhack pill)
    - 5-tab `ControlHub` (`Macro`, `Engine` with unlocked numeric TPS input + `240/1k/10k/100k/1M` presets + `Decimation`/`Turbo`/`Strict` selector with warning label, `Visuals`, `Editor`, `Layout`)
    - Virtualized `MacroEditorDrawer` backed by `EditorViewModel`
    - `PauseLayer` hook (`pause_clean_exit.cpp`) displaying `Exit Clean Mode` chip + 3-finger recovery tap handler.

- [ ] **Step 1: Create `scripts/run_host_tests.sh` and verify all existing host tests pass via one command**

Run: `bash scripts/run_host_tests.sh`
Expected: PASS across `test_config_types`, `test_abm_codec`, `test_interop_codecs`, `test_tps_clock`, `test_macro_engine`, `test_tools_core`, `test_editor_viewmodel`, `test_integration_flow`.

- [ ] **Step 2: Implement `glass_theme`, `touch_blocker` (`priority = -500`), `floating_pill`, `quick_dock`, `control_hub`, `macro_editor_drawer`, and `pause_clean_exit`**

- Use `geode::Label` everywhere (zero `CCLabelBMFont`), procedural rounded glass panels via `CCDrawNode` + `CCLayerColor` so the mod works cleanly without external texture atlas dependencies.
- Register and unregister `TouchBlocker` cleanly in `onEnter` / `onExit` (strict reverse-path discipline so switching scenes never leaves dangling touch delegates).
- Mount `AetherOverlayLayer` in `PlayLayer::init` and tear down cleanly on `PlayLayer` exit.

- [ ] **Step 3: Audit Geode v6 compliance across entire `src/` tree**

Run: `grep -rnE "std::filesystem|Task\.hpp|CCLabelBMFont" src/ || echo "CLEAN"`
Expected: `CLEAN` (zero forbidden v5/legacy API usages).

- [ ] **Step 4: Run complete host test suite and verify `CMakeLists.txt` lists all source files**

Run: `bash scripts/run_host_tests.sh`
Expected: All 8 test binaries compile cleanly with `-Wall -Wextra` and PASS 100%.

- [ ] **Step 5: Commit**

```bash
git add src/ui/ src/hooks/play_layer_hooks.cpp scripts/run_host_tests.sh CMakeLists.txt
git commit -m "implement touch-first native glass ui, quick dock, control hub and macro editor drawer"
```

---

## Self-Review Verification Notes
- Spec coverage: All 7 sections of `docs/superpowers/specs/2026-12-20-aetherbot-design.md` mapped 1:1 across Tasks 1–9.
- Host verifiability: 8 independent C++23 test suites run natively on Android Termux `clang++ 21.1.8` and inside `.github/workflows/build.yml` before Android NDK cross-compilation.
- On-device verification: After pushing to GitHub, download universal `aether.aetherbot.geode` artifact from GitHub Actions (`Android64` + `Android32`) and run the Section 6 checklist on GD 2.209 Android.
