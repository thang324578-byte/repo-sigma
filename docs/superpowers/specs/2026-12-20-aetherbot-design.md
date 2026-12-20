# AetherBot — Technical Design Specification

- **Date:** 2026-12-20
- **Mod Name / ID:** `AetherBot` (`aether.aetherbot`) *(builder/user-configurable before release)*
- **Target Platform:** Geometry Dash `2.209` on Android (`Android64` arm64-v8a & `Android32` armeabi-v7a)
- **Framework:** Geode SDK `v6.0.0+` (C++23, `asp::fs`, `geode::Label`, GitHub Actions CI `geode-sdk/build-geode-mod@v6`)
- **Primary Macro Format:** `.abm` (Aether Binary Macro v1) + Import/Export `.gdr2` & `.slc`

---

## 1. Intent & Why

Mobile Geometry Dash players building macros for **Impossible Level List (ILL)** levels and recording **showcases** on Android currently face three broken trade-offs:
1. PC-class macro bots (Silicate, TBot) either do not exist on Android GD 2.209 or have clunky desktop/ImGui overlays unusable with thumbs.
2. Pulling TPS Bypass to extreme values (10k, 100k, or 1,000,000+ TPS for Silent/ILL levels) on mobile ARM hardware freezes or crashes naive implementations because brute-forcing full visual/camera/particle/visibility work hundreds of thousands of times per second saturates the CPU and breaks touch responsiveness.
3. Long levels, Practice Mode checkpoints, speedhack changes, and TPS changes routinely cause silent macro desyncs.

**AetherBot** solves all three natively on Android Geode v6: deterministic Silicate/TBot-grade accuracy, an unlocked **3-tier High-TPS engine (240 -> 100k -> 1M+ TPS)** built specifically for Silent/ILL levels on mobile ARM budgets, and a touch-first translucent glass UI with a Multi-Scale Frame-Step dock.

---

## 2. Goals, Non-Goals & Anti-Goals

### Goals (v1)
- **Zero-Desync Accuracy:** Deterministic tick-indexed recording & playback across long levels, Practice Mode checkpoints, speedhack (`0.05x–5.0x`), Dual mode, Platformer inputs, and TPS changes.
- **Unlocked 3-Tier High-TPS Engine (No Artificial Ceiling — 240 to 100k / 1M / 10M+ TPS):**
  - **Tier 1 — `InputPrecision` (Unlocked 1,000,000+ Hz, 0% Lag at 1.0x Realtime):** 240Hz vanilla physics with `uint32_t` sub-tick input resolution up to 1M+ Hz (1 µs click granularity) for Silent click/spam timings with zero FPS loss.
  - **Tier 2 — `TrueHighTPS` Unlocked + `Lock-Delta` & Selective Decimation:** Genuine physics at arbitrary numeric TPS (`240`, `10k`, `100k`, `1M+`, preserving Silent ship/gravity/float-precision quirks) with Selective Non-Physics Decimation + `Lock-Delta` 18ms frame-time budget (keeps UI/touch silky 60fps via deterministic virtual slowdown, never drops ticks) + 1-tap `Strict Full-Tick` fallback.
  - **Tier 3 — `Turbo Player-Substep` (Optional Classic Silent Accelerator):** Runs level triggers & spatial grid at 240Hz while sub-stepping `PlayerObject::update(1/TPS)` + local static collisions at 100k–1M+ TPS (20x–50x faster on classic low-trigger Silent levels; clearly flagged with warning for heavy 2.2 trigger levels).
- **Native `.abm` Format + Ecosystem Interop:** Compact, checksummed binary `.abm` supporting `uint64_t` ticks, `uint32_t` sub-tick resolution, frame fixes, mid-level TPS switch events, and bookmarks, plus bidirectional `.gdr2` and `.slc` import/export.
- **Complete Macro Authoring Toolset (v1):**
  - Multi-Scale Forward & Backward Frame Stepper (`1T`, `100T`, `1kT`, `1/240s` stride + Ring-Buffer snapshots + Trigger-Safe Checkpoint Rewind)
  - Full Practice Fix (extended checkpoint state)
  - Smooth Speedhack with FMOD Audio Speed Sync & optional Pitch Preservation
  - Auto-Safe Mode (prevents accidental leaderboard/stat submission)
  - Dual-path Trajectory Preview (Hold vs Release) & Viewport-Culled Hitbox Viewer
  - On-Device Touch Macro Editor (inspect, nudge, insert, delete, batch-shift, undo)
- **Touch-First Glass UI:** Native Cocos2d-x + Geode v6 translucent UI (zero ImGui), Floating Pill, Edge Quick Dock with touch-swallowing & `Hold P1/P2` latches, Showcase Clean Mode.
- **Automated Android CI Build:** GitHub Actions building universal `.geode` (`Android64` + `Android32`).

### Non-Goals (Deferred to v2)
- Internal FFmpeg video renderer (v2 — v1 leaves a clean render-hook seam in `PlayLayer::update` / frame-lock clock).
- Clickbot / synthesized click audio overlays (v2 — v1 exposes clean `onMacroActionDispatched(Action)` event hooks).
- Windows / macOS / iOS builds (v1 targets Android first; C++ core stays platform-agnostic so desktop targets can be enabled in CI matrix later).

### Anti-Goals (Failure Conditions Even If Features Technically Work)
- **Silent Tick Skipping:** Never drop or warp physics ticks when mobile CPU slows down — slowdown is deterministic; skipping ticks causes desync and is strictly forbidden.
- **Touch Bleed-Through:** Tapping UI controls or dragging the floating pill must *never* trigger an accidental jump in gameplay.
- **Accidental Legit Account Flagging:** Playing a macro, using speedhack, or toggling hitboxes must *never* submit level completion, orbs, or new-best percentages while Auto-Safe Mode is active.
- **Geode v6 API Violations:** No `std::filesystem`, no removed `Task.hpp`, no fragile raw memory offset tables when Geode Broma bindings exist.

---

## 3. Hard Constraints

1. **Android ARM Single-Thread Physics Budget:** GD's `GJBaseGameLayer` loop runs on the main GL/game thread. At 100,000–1,000,000+ TPS, real-time 1.0x execution of full GD ticks exceeds both mobile and desktop single-core budgets (at 1M TPS, 1 real second leaves ~3,000 CPU cycles/tick). Therefore, the architecture MUST support: (a) 0%-lag event-driven `InputPrecision` up to 1M+ Hz when vanilla 240Hz physics suffice, (b) `Lock-Delta` CPU budget capping (`18ms/frame`) for `TrueHighTPS` so Android UI stays 60fps while physics step deterministically without ever dropping ticks, and (c) optional `Turbo Player-Substep` for classic Silent layouts. For 1.0x 60fps showcase capture of `TrueHighTPS` 100k–1M runs in v1, users screen-record/speed-up or export `.gdr2`/`.slc` to PC renderers (Internal Offline Video Renderer is scoped to v2).
2. **Geode v6 + GD 2.209 Platform Constraints:**
   - All paths use `asp::fs::Path` (remember: `.extension()` returns `"abm"`, *without* leading `.`).
   - All labels use `geode::Label`.
   - Android filesystem sandbox: default macro storage is `Mod::get()->getSaveDir() / "macros"`; external import/export uses Geode's async file picker (`geode::utils::file::pick`).
   - Build runs via GitHub Actions `geode-sdk/build-geode-mod@v6` (`Android64`, `Android32`) + `geode-sdk/build-geode-mod/combine@v6`.
3. **Mobile Screen Ergonomics:** Landscape phone screens (typical 16:9 to 21:9, notch/gesture insets) require >= `44pt` touch targets, edge-docked controls leaving >= `75%` central playfield clear, and instant 1-tap Showcase Hide-UI.

---

## 4. Architecture Approaches Considered

| Approach | Summary | Trade-offs | Status |
|---|---|---|---|
| **A. Decoupled 3-Tier Engine + Selective Decimation & Turbo Sub-Step** | Unlocked TPS (`240` -> `1M+`): event-driven 1M+ Hz sub-steps in `InputPrecision` (0% lag), true `1/targetTPS` steps in `TrueHighTPS` with visual decimation + `Lock-Delta` budget guard + optional `Turbo Player-Substep` for classic Silent layouts, plus 1-tap `Strict Full-Tick` fallback. | Covers both 0%-lag 1M+ Hz click precision and genuine 100k–1M+ Silent physics on mobile without freezing touch/UI, while maintaining `.gdr2`/`.slc` parity. Requires disciplined visual-hook whitelist & clear warning label on Turbo mode. | **Selected** |
| **B. Strict Full-Tick Engine** | Same `InputPrecision` mode, but `TrueHighTPS` always runs 100% of `GJBaseGameLayer::processCommands` including camera/particles/visibility every tick, relying purely on auto-slowdown. | Zero risk of visual/trigger side-effects, but 10k TPS at 1.0x speed stalls heavily on phones even on medium-object levels. | Retained as fallback toggle inside Approach A |
| **C. Custom Shadow Physics Simulator** | Re-implements `PlayerObject` physics in standalone C++ at 10k–100k Hz outside Cocos2d-x and syncs back at 60–240Hz. | <1ms CPU at 100k TPS, but cannot match GD 2.209 edge cases (slopes, spider/dash orbs, area/move/rotate triggers) bit-for-bit -> severe desync & broken `.gdr2`/`.slc` interop. | Rejected |

---

## 5. Detailed System Design

### 5.1 Module Layout

```text
aetherbot/
├── CMakeLists.txt                     # C++23, setup_geode_mod, GLOB src/*.cpp
├── mod.json                           # Geode v6.0.0+, gd.android = "2.209"
├── .github/workflows/build.yml        # Android64 + Android32 + combine@v6
├── resources/                         # Minimal vector/PNG icons for Glass UI
└── src/
    ├── main.cpp                       # Mod entry, settings init, event wiring
    ├── state/
    │   └── bot_config.hpp/.cpp        # Persisted settings (Mod::get()->getSettingValue / JSON via asp::fs)
    ├── engine/
    │   ├── tps_engine.hpp/.cpp        # Dual-mode accumulator, InputPrecision sub-stepper, TrueHighTPS decimation & CPU guard
    │   ├── decimation_guard.hpp/.cpp  # Scoped intermediate-step suppression for visual-only hooks
    │   └── speedhack.hpp/.cpp         # Delta scaling + FMOD audio pitch/speed sync
    ├── macro/
    │   ├── macro_types.hpp            # InputAction, PhysicsFix, Bookmark, MacroMetadata, MacroData
    │   ├── macro_engine.hpp/.cpp      # Deterministic tick clock, Record/Playback state machine, Frame Fix application
    │   ├── practice_fix.hpp/.cpp      # ExtendedCheckpointState table + CheckpointObject hooks
    │   └── frame_stepper.hpp/.cpp     # Forward/Backward stepper, Ring-Buffer snapshots, Trigger-Safe rewind
    ├── formats/
    │   ├── codec_registry.hpp/.cpp    # Dispatch by extension ("abm", "gdr2", "slc") via asp::fs
    │   ├── abm_codec.hpp/.cpp         # Native binary v1 format (varint + CRC32 + atomic write)
    │   ├── gdr2_codec.hpp/.cpp        # GDReplayFormat v2 import/export
    │   └── slc_codec.hpp/.cpp         # Silicate (.slc v2/v3) import/export
    ├── tools/
    │   ├── safe_mode.hpp/.cpp         # Auto-Safe Mode hooks (levelComplete, stats, savePercentage)
    │   ├── trajectory.hpp/.cpp        # Sandboxed Hold/Release path simulation + CCDrawNode renderer
    │   └── hitbox.hpp/.cpp            # Viewport-culled object & player hitbox renderer
    └── ui/
        ├── glass_theme.hpp/.cpp       # Translucent dark glass styling, scale helpers, safe-area insets
        ├── touch_blocker.hpp/.cpp     # Priority touch delegate swallowing UI touches before UILayer
        ├── floating_pill.hpp/.cpp     # Draggable edge-snapping launcher pill + idle fade
        ├── quick_dock.hpp/.cpp        # Thumb-friendly edge Frame-Step dock (-1F, +1F, Pause, Hold P1/P2, CP, Speed)
        ├── control_hub.hpp/.cpp       # 5-tab Glass modal menu (Macro, Engine, Visuals, Editor, Layout)
        └── macro_editor.hpp/.cpp      # On-device touch timeline editor (nudge, insert, delete, batch-shift, undo)
```

---

### 5.2 Unlocked 3-Tier TPS & Decimation Architecture (`engine/`)

#### Fixed-Point / Double-Precision Tick Clock
- `GJBaseGameLayer::update(float dt)` is hooked as the single entry point for time progression.
- Wall `dt` is first clamped (`std::min(dt, 0.1f)`) to prevent spiral-of-death on Android app switch, then scaled by `Speedhack::getMultiplier()` (default `1.0`).
- Accumulation uses `double m_accumulator` with `uint64_t currentTick` — zero drift across `1,000,000 TPS` runs lasting hours (`1M TPS × 3600s = 3.6×10^9` ticks, far below `uint64_t` max `1.8×10^19`).
- **No Artificial TPS Cap:** `targetTPS` accepts arbitrary numeric input (`>= 60.0`, tested up to `10,000,000+ TPS`) via direct numeric keypad input plus quick presets (`240 / 1k / 10k / 100k / 1M`).

#### Tier 1: `InputPrecision` (240Hz Base + Unlocked 1,000,000+ Hz Sub-Tick Inputs, 0% Lag)
- Base step: `constexpr double BASE_DT = 1.0 / 240.0;`.
- `uint32_t subTickDivisor`: computed from target input frequency `std::max<uint32_t>(1, round(targetInputHz / 240.0))` (e.g., `42` = `10,080 Hz`, `4,167` = `1,000,080 Hz`, up to `4,166,667` = `1 GHz`), storing `uint32_t subOffset ∈ [0, subTickDivisor)`.
- **Live Touch Timestamp Capture:** Touch events (`UILayer::ccTouchBegan` / `ccTouchEnded` and `GJBaseGameLayer::handleButton`) record `steady_clock::now()`. Fractional position within the current frame window maps linearly to `subOffset`.
- **Sub-Step Splitting:** During `processTick(uint64_t tick)`:
  - If no queued inputs fall strictly inside `(0, subTickDivisor)` for this tick, execute **1 normal `1/240s` step** (0% extra CPU even when configured for `1,000,000 Hz`!).
  - If inputs exist at sorted offsets `0 < s_1 < s_2 < ... < subTickDivisor`:
    - Split the tick into mini-steps `dt_k = BASE_DT * (s_k - s_{k-1}) / subTickDivisor`, dispatching `handleButton` at each exact boundary.
    - Guarantee `sum(dt_k) == BASE_DT` in `double` precision so overall level time stays 100% locked to 240Hz.

#### Tier 2 & 3: `TrueHighTPS` (Unlocked 240 -> 100k -> 1M+ TPS Real Physics)
- Base step: `double stepDt = 1.0 / targetTPS;` (e.g. `1e-4` at `10k TPS`, `1e-6` at `1,000,000 TPS`).
- **Exact GD 2.209 Hook Contract (Zero Raw Byte Patches):**
  - Vanilla `GJBaseGameLayer::getModifiedDelta(float dt)` quantizes `dt` to `1/240s` and swallows smaller deltas into `m_leftOver` (returning `0.0f`).
  - Inside AetherBot's `GJBaseGameLayer::update(float dt)` fixed-step loop, AetherBot sets `g_bypassModifiedDelta = true`, zeroes `m_leftOver`, and invokes original `GJBaseGameLayer::update(static_cast<float>(stepDt))`.
  - Hooked `GJBaseGameLayer::getModifiedDelta(float dt)` checks `g_bypassModifiedDelta`: when `true`, it returns `dt` unmodified. Inside GD's update, `steps = std::max(1, (int)round(stepDt * 240))` evaluates to `1`, feeding exact `stepDt = 1.0 / targetTPS` straight into `processCommands` and `PlayerObject::update` on both `Android64` and `Android32`.
- **Dynamic Mid-Level TPS Support & Playback Auto-Lock:**
  - Changing TPS/mode during recording emits a `TPSChangeEvent { tick, tpsMode, accelMode, targetTPS, subTickDivisor }` into the macro stream — ideal for running normal sections at `240Hz / InputPrecision 1M Hz` and switching to `True 1M TPS` only inside Silent ship/bug corridors.
  - During playback, AetherBot automatically locks the engine to the macro's recorded TPS schedule (ignoring unrelated global UI slider changes) and restores the user's prior TPS setting on stop/exit.
- **3 Acceleration Sub-Modes (`HighTPSAccelMode`):**
  1. **`Decimation` (Default — Safe Balanced):** Runs full `processCommands` / triggers / collisions every tick, deferring strictly visual-only calls (`updateCamera`, `updateVisibility` with `180px` safety threshold, `updateProgressbar`, `updateAttempts`, particle/trail emissions) to the final sub-step of the render frame.
  2. **`TurboPlayerSubstep` (Tier 3 — Optional Classic Silent Accelerator):** Designed for classic 1.9/2.0/2.1 Silent layouts with light 2.2 trigger logic. Runs level triggers & spatial-grid updates on a `240Hz` outer cadence while executing `PlayerObject::update(stepDt)` + local static hitbox collision checks at full `targetTPS` (`100k–1M+ TPS`), yielding **20x–50x throughput** on mobile ARM. Displays a clear warning tag in the Engine tab noting that dense 2.2 move/collision-trigger levels should use `Decimation` or `StrictFullTick`.
  3. **`StrictFullTick` (Fallback — 100% Vanilla Fidelity):** Disables all decimation so every tick executes 100% of GD's update path verbatim.
- **`Lock-Delta` & CPU Budget Guard (Prevents Android Freeze at 100k–1M+ TPS):**
  - Compute `uint64_t stepsToRun = static_cast<uint64_t>(m_accumulator / stepDt);` (or fixed `lockDeltaTicksPerFrame` when `Lock-Delta` is explicitly enabled for steady slow-motion Silent botting).
  - Track `frameStart = steady_clock::now()`. Check elapsed wall time every `16` sub-steps (or every `64` in `TurboPlayerSubstep`). Once elapsed reaches `cpuBudgetMs` (default `18.0 ms`, configurable `10–33 ms` or `Unlimited`):
    - Stop running further sub-steps for *this* render frame and clamp leftover `m_accumulator` to `0.0` (deterministic smooth virtual slow-motion: UI & touch remain 55–60fps, physics ticks stay 100% deterministic with zero skipped ticks).
    - Set `g_cpuThrottled = true` for subtle amber HUD indicator showing live effective speed ratio (e.g., `1M TPS · 0.04x eff`).

---

### 5.3 Zero-Desync Macro Engine, Practice Fix & Frame Stepper (`macro/`)

#### Data Model (`macro_types.hpp`)
```cpp
enum class TPSMode : uint8_t { InputPrecision = 0, TrueHighTPS = 1 };
enum class HighTPSAccelMode : uint8_t { Decimation = 0, TurboPlayerSubstep = 1, StrictFullTick = 2 };
enum class PlayerButton : uint8_t { Jump = 1, Left = 2, Right = 3 };
enum class FrameFixMode : uint8_t { Off = 0, OnInput = 1, EveryFix = 2 };

struct InputAction {
    uint64_t tick;            // Absolute deterministic tick from level start (0-indexed)
    uint32_t subOffset;       // 0 in TrueHighTPS; [0..subTickDivisor-1] in InputPrecision (up to 1GHz)
    uint8_t  player;          // 0 = P1, 1 = P2
    PlayerButton button;      // Jump / Left / Right
    bool     down;            // true = press, false = release
};

struct PlayerStateFix {
    double x, y;
    double yVelocity;
    float  xVelocity;         // Platformer support
    float  rotation;
    uint16_t flags;           // bit0: upsideDown, bit1: mini, bit2: onGround,
                              // bit3: dashing, bit4: holding, bit5..7: gamemode,
                              // bit8: onSlope, bit9: dualActive
};

struct PhysicsFix {
    uint64_t tick;
    bool hasP2;
    PlayerStateFix p1;
    PlayerStateFix p2;
};

struct Bookmark {
    uint64_t tick;
    std::string label;
};

struct TPSChangeEvent {
    uint64_t tick;
    TPSMode  mode;
    HighTPSAccelMode accelMode;
    double   targetTPS;
    uint32_t subTickDivisor;
};
```

#### Deterministic Playback & Frame Fix Rules
- **Tick Zero Contract:** `PlayLayer::resetLevel()` resets `currentTick = 0`, `m_accumulator = 0.0`, `actionCursor = 0`, `fixCursor = 0`, releases any latched inputs, and clears the transient Backstep Ring Buffer.
- **Playback Input Isolation:** While `State == Playing`, physical player touch inputs on `UILayer` are ignored for gameplay (`handleButton` only accepts calls tagged with `g_botInjectingInput == true`).
- **Frame Fix Application:**
  - During `Recording`: emits a `PhysicsFix` on every `InputAction` tick (plus every `fixInterval` ticks, default `60`, configurable `0` = input-only / `1` = every tick).
  - During `Playback`: applies `PhysicsFix` immediately after the physics step at matching `tick` according to `FrameFixMode` (`OnInput` default), setting `PlayerObject` position, `m_yVelocity`, `m_rotation`, and slope/ground state cleanly without re-triggering death/portal side effects.

#### Practice Fix (`practice_fix.hpp`)
- Side-table `std::unordered_map<CheckpointObject*, ExtendedCheckpointState>` cleaned up on `PlayLayer::removeCheckpoint`, `PlayLayer::resetLevel`, and `PlayLayer::~PlayLayer` (paired reverse path — zero leaks or dangling pointers!).
- `ExtendedCheckpointState` captures:
  - `uint64_t tick`, `double accumulator`, `uint32_t rngSeed`
  - Held button bitmask `(P1 Jump/Left/Right, P2 Jump/Left/Right)`
  - Full `PlayerFullSnapshot` for `m_player1` and `m_player2`: position, `m_yVelocity`, `m_rotation`, `m_isOnSlope`, `m_wasOnSlope`, `m_slopeAngle`, `m_slopeStartTime`, `m_isDashing`, `m_dashAngle`, `m_gravityMod`, `m_vehicleSize`, `m_isUpsideDown`, `m_isHolding`, `m_hasJustHeld`, `m_isOnGround`, `m_platformerXVelocity`, `m_wasJumpBuffered`.
  - Relevant `GJGameState` fields (`m_timeWarp`, `m_totalTime`, `m_levelTime`, `m_currentProgress`, `m_dualMode`).
- **On `PlayLayer::loadFromCheckpoint(cp)`:**
  1. Let vanilla `PlayLayer::loadFromCheckpoint(cp)` run first.
  2. Overlay `ExtendedCheckpointState` onto `m_player1`, `m_player2`, `m_gameState`, and AetherBot's `currentTick` + `accumulator`.
  3. If `State == Recording`: truncate all recorded `InputAction` and `PhysicsFix` entries with `tick > cp.tick`.
  4. **Held-Input Alignment:** Compare currently physically held fingers (or latched `Hold P1/P2` buttons) against `cp.heldMask` and emit explicit edge transitions so holding across respawn matches single-attempt normal mode 100%.

#### Frame Stepper Tiến & Lùi — Multi-Scale (`frame_stepper.hpp`)
- **Freeze Mechanism:** When `FrameStepper::isPaused()`, `GJBaseGameLayer::update` skips physics progression while keeping Cocos2d-x UI, Trajectory, Hitbox, and touch input fully responsive at 60fps.
- **Multi-Scale Step Stride (Essential for 100k–1M+ TPS Silent Levels):**
  - Users can tap a stride cycle chip on the Quick Dock: `1T` (exact 1 tick = `1 µs` at 1M TPS), `10T`, `100T`, `1kT`, or `1/240s` (auto-computes `round(targetTPS / 240.0)`, e.g. `4,167` ticks at 1M TPS in 1 tap!).
- **Step Forward (`+Step`):** Sets `pendingSteps += currentStride`. Before stepping, syncs `Hold P1` / `Hold P2` latch toggles into `handleButton` transitions so a mobile user never has to hold the screen while tapping `+Step`. Batch steps > 1 run inside `DecimationScope` so jumping `1/240s` at 1M TPS stays snappy.
- **Step Backward (`-1F` / `-NF`) — Two-Tier Strategy:**
  - **Tier 1 (Instant Ring-Buffer Restore, `<1ms`):** Circular buffer of `N` `StepSnapshot`s (default `240` frames, configurable `60–600`, ~`12–20 MB` RAM). When stepping backward inside the buffer on static/player-only windows, restores full `PlayerFullSnapshot` + `GJGameState` + truncates macro tail to `targetTick`.
  - **Tier 2 (Trigger-Safe Checkpoint Rewind — Automatic when dynamic triggers exist or target precedes buffer):**
    - Whenever the user enables `Trigger-Safe Backstep` (default **ON** for 2.2 levels with move/spawn/toggle triggers), stepping backward to `targetTick`:
      1. Locates the latest `CheckpointObject` (or auto-saved internal checkpoint) with `cp.tick <= targetTick`.
      2. Calls `loadFromCheckpoint(cp)` with rendering, audio, and particles muted.
      3. Silently fast-forwards deterministic recorded inputs up to `targetTick` (using `DecimationScope` so fast-forward of 240–1000 ticks completes in ~5–25ms!).
      4. Re-freezes cleanly at `targetTick` and redraws Trajectory + Hitbox.
    - Auto-places lightweight invisible internal checkpoints every `480` ticks while Frame-Stepping (capped to a small rolling pool) so backstepping anywhere in a 5-minute ILL level stays instant!

---

### 5.4 Macro Binary Format `.abm` & `.gdr2` / `.slc` Codecs (`formats/`)

#### `.abm` v1 Binary Layout (Little-Endian)
```text
[Header — fixed 72 bytes + length-prefixed strings]
  char     magic[4]         = "ABM1"
  uint16_t formatVersion    = 1
  uint16_t flags            // bit0: hasPhysicsFixes, bit1: hasBookmarks, bit2: platformer, bit3: hasTPSChanges
  uint8_t  tpsMode          // 0 = InputPrecision, 1 = TrueHighTPS
  uint8_t  accelMode        // 0 = Decimation, 1 = TurboPlayerSubstep, 2 = StrictFullTick
  uint8_t  reserved[2]
  double   targetTPS        // Unlocked: 60.0 .. 10,000,000+ (initial TPS)
  uint32_t subTickDivisor   // 1 .. 4,166,667+ (InputPrecision resolution, e.g. 4167 = 1M Hz)
  uint32_t fixInterval
  int64_t  levelId
  uint64_t totalTicks
  uint64_t createdEpochSec
  uint32_t inputCount
  uint32_t fixCount
  uint32_t bookmarkCount
  uint32_t tpsChangeCount
  uint32_t rngSeed
  str16    levelName        // uint16 len + UTF-8 bytes
  str16    author
  str16    botVersion       // e.g. "AetherBot 1.0.0"

[Section 1: InputStream]
  Repeated inputCount times:
    varint64 deltaTick      // tick - prevTick
    varint32 subOffset      // omitted/0 when tpsMode == TrueHighTPS
    uint8_t  packed         // bit0: down, bit1: player(0/1), bits2..4: button(1..3)

[Section 2: PhysicsFixStream (if flags & bit0)]
  Repeated fixCount times:
    varint64 deltaTick
    uint8_t  hasP2
    PlayerStateFix p1       // fixed binary fields (38 bytes)
    [PlayerStateFix p2]     // present if hasP2 != 0

[Section 3: Bookmarks (if flags & bit1)]
  Repeated bookmarkCount times:
    varint64 tick
    str16    label

[Section 4: TPSChangeStream (if flags & bit3)]
  Repeated tpsChangeCount times:
    varint64 deltaTick
    uint8_t  tpsMode
    uint8_t  accelMode
    uint32_t subTickDivisor
    double   newTargetTPS

[Footer — 4 bytes]
  uint32_t crc32            // IEEE CRC32 over all preceding bytes
```
- **Atomic Persistence:** Write to `<name>.abm.tmp`, flush & verify size, then `asp::fs::rename` over `<name>.abm` so a mid-write crash or app kill on Android never corrupts a hours-long ILL macro.

#### `.gdr2` & `.slc` Interop Rules
- **`.gdr2` (GDReplayFormat v2):**
  - Import: reads header (`framerate` -> `targetTPS`, level metadata), decodes varint delta input stream + optional `PhysicsInput` blocks into `MacroData`.
  - Export: writes strict GDR2 binary (when exporting from `InputPrecision` with sub-ticks, maps `(tick, subOffset)` to effective `framerate = 240 * subTickDivisor` or snaps to `240` with an explicit user warning pill in Export dialog).
- **`.slc` (Silicate v2 / v3):**
  - Import: detects SLC header magic/version (supports v2 flat stream & v3 atom header), converts TPS + inputs into `MacroData`.
  - Export: emits valid `.slc` v2/v3 stream matching selected target TPS so macros created on phone play directly in Silicate on PC.

---

### 5.5 Support Tools (`tools/`)

#### Smooth Speedhack & FMOD Audio Sync (`speedhack.hpp`)
- Multiplies game delta cleanly (`0.05x–5.0x`) upstream of `GJBaseGameLayer::update` without altering `stepDt` (physics remain 100% identical at `0.1x` and `1.0x`).
- Hooks `FMODAudioEngine` master/music channel group to apply `setPitch(speed)` when `Sync Audio` is enabled.
- Optional `Preserve Pitch` attaches a single `FMOD_DSP_TYPE_PITCHSHIFT` (`1.0f / speed` pitch compensation) to the music channel group; always detached and released cleanly when disabled or on level exit (strict reverse-path discipline).

#### Auto-Safe Mode (`safe_mode.hpp`)
- Active whenever `isBotFeatureEngaged() || config.forceSafeMode`:
  - `isBotFeatureEngaged()` is `true` if: Recording, Playback, Frame Stepper used in attempt, `TPS != 240` or `TPSMode == TrueHighTPS`, `Speedhack != 1.0`, Trajectory enabled, or Hitbox enabled.
  - **Latched Per-Attempt:** Once triggered during an attempt, Safe Mode stays latched until the *next* clean `resetLevel()` with all bot tools off (prevents toggling off at 99% to submit a cheated completion!).
- Hooks `PlayLayer::levelComplete()`, `PlayLayer::showNewBest()`, `GJGameLevel::savePercentage()`, and `GameStatsManager::incrementStat()` to skip official persistence while still showing a clean non-saving Practice/Bot completion banner.

#### Dual-Path Trajectory Preview (`trajectory.hpp`)
- Draws two predicted player trajectories ahead of the player using a dedicated `CCDrawNode` in `PlayLayer::m_objectLayer`:
  - **Hold Path:** Translucent Cyan (`#38BDF8`, alpha `0.85`), 2px anti-aliased polyline + impact marker `X` if fatal collision occurs within horizon.
  - **Release Path:** Translucent Soft Coral/White (`#FB7185`, alpha `0.70`), dashed polyline + impact marker `X`.
  - In Dual mode, renders P2 paths in subtle Violet (`#C084FC`) / Amber (`#FBBF24`).
- **Safe Side-Effect-Free Simulation Strategy:**
  - Uses a sandboxed shadow `PlayerObject` clone initialized from `PlayerFullSnapshot` (never mutating the real `m_player1` / `m_player2`), sets `g_inTrajectorySim = true`, suppresses death/audio/particle/trigger dispatch hooks (`destroyPlayer`, `triggerObject`, `activateObjectControlTrigger`, `playEffect`), and records an activation rollback log (`std::vector<std::pair<GameObject*, bool>>`) for any pad/orb/portal `m_hasBeenActivated` bits touched during collision queries—restoring every bit atomically before the simulation exits so real gameplay orbs and triggers are never pre-consumed.
  - Steps up to `horizonSteps` (default `120` steps at 240Hz; dynamically scaled when `TrueHighTPS > 240` under a strict `1.5ms` per-frame CPU budget).
  - Refresh policy: updates every frame when Paused/Frame-Stepping, throttled to `30Hz` during live gameplay to preserve mobile 60/120fps.

#### Hitbox Viewer (`hitbox.hpp`)
- Dedicated `CCDrawNode` in `PlayLayer::m_objectLayer` (inherits camera zoom/rotation/position automatically).
- **Viewport Culling:** Only iterates `m_activeObjects` / visible section range within `[camLeft - 120, camRight + 120]` -> draws ~50–150 nearby objects (<0.3ms even on 200k-object ILL levels).
- Color palette: Solid `#3B82F6`, Hazard `#EF4444`, Passable/Portal/Orb/Pad `#10B981`, Player Outer `#FACC15`, Player Inner `#EC4899` (stroke width & fill opacity configurable).
- Modes: `Off`, `Always`, `On Death`, `Only While Stepping`.

---

### 5.6 Touch-First Glass UI & Mobile Layout (`ui/`)

- **100% Native Cocos2d-x + Geode v6** (`CCScale9Sprite` + translucent dark fill `rgba(12, 16, 26, 0.72)` + crisp `1px` glass border `rgba(255, 255, 255, 0.16)` + accent cyan `#38BDF8` + `geode::Label`). No ImGui dependency.
- **Touch Isolation (`TouchBlocker`):** Every interactive UI panel registers a high-priority targeted touch handler (`priority = -500`) that claims touches inside its bounding box so taps/drags **never** bleed into GD's `UILayer` jump input.
- **Safe-Area Awareness:** Respects Android landscape camera cutout / gesture bar insets (`12–20pt` horizontal margin).

#### Screen Layout Overview (Landscape Phone)
```text
┌──────────────────────────────────────────────────────────────────────────┐
│ [● REC | T:14,280 | 1M TPS · Decim | 🛡]               [◎ Aether Pill]   │
│                                                                          │
│                                                              ┌─────────┐ │
│                                                              │  ▶ / ❚❚ │ │
│               Clear Gameplay Viewport (>= 78%)               │  -Step  │ │
│                 (Trajectory + Hitboxes here)                 │  +Step  │ │
│                                                              │ [1/240s]│ │
│                                                              │ [P1 HLD]│ │
│                                                              │  ★ CP   │ │
│                                                              │  0.25x  │ │
│                                                              └─────────┘ │
└──────────────────────────────────────────────────────────────────────────┘
```
1. **Top-Left Micro Status Pill (Passive, Tap-Through):** Compact single line showing state (`REC` / `PLAY` / `STEP`), deterministic tick counter, active TPS + CPU throttle dot, and Safe Mode shield. Fully hidden in Showcase Clean Mode.
2. **Floating Launcher Pill (`44x44pt`):** Draggable translucent circle with Aether glyph; snaps to nearest screen edge on release; fades to `35%` opacity after 2s idle; tap opens Control Hub; long-press (`0.6s`) toggles Showcase Clean Mode instantly.
3. **Edge Quick Frame-Step Dock (Left or Right edge selectable, collapsible):**
   - `48x44pt` thumb-sized buttons with clear haptic/visual active highlight:
     - `Pause / Resume` (freezes physics into Frame Step mode)
     - `-Step` (instant step back by active stride; hold to rewind continuously)
     - `+Step` (step forward by active stride; hold to step continuously)
     - `Stride` micro-chip (`1T` / `100T` / `1kT` / `1/240s` — lets Silent botters step both 1 microsecond and 1 full 240Hz frame effortlessly at 1M TPS)
     - `P1 Hold` latch toggle (stays lit cyan while latched; `P2 Hold` dynamically appears in 2-Player Dual mode; in 2.2 Platformer levels automatically switches to a compact `[◀] [▶] [▲]` latch trio)
     - `CP` (drop Practice Checkpoint / Bookmark)
     - Compact Speedhack toggle pill (`1.0x` -> cycles `0.5x / 0.25x / 0.1x / 1.0x`, or swipe vertically on pill for fine speed)
4. **Showcase Clean Mode & Android Recovery:**
   - Activated via Floating Pill long-press (`0.6s`) or Visuals tab: hides ALL overlays, pills, docks, hitboxes, and trajectories for clean showcase capture.
   - Foolproof Android recovery (no keyboard required): pausing GD automatically reveals a translucent `Exit Clean Mode` chip inside `PauseLayer`, plus a 3-finger tap anywhere toggles Clean Mode back off.
5. **Main Glass Control Hub (`74% W × 82% H` centered glass card):**
   - Left vertical icon+label tab rail (`Macro`, `Engine`, `Visuals`, `Editor`, `Layout`) + scrollable right content pane with large touch toggles, sliders with `[-]` `[+]` fine steppers (so you don't struggle hitting `10000` or `0.25` with a finger!), and preset chips.
6. **Mobile Macro Editor Drawer (Full-height side/modal sheet):**
   - Top bar: Search/Filter (`All / P1 / P2 / Bookmarks`), `Jump to Current Tick`, `Add Action`, `Undo`, `Save`.
   - Center: Virtualized scrollable list of actions (`#idx | Tick | Time | P1/P2 | ▼/▲`) — only instantiates visible rows so a 50,000-input ILL macro scrolls at 60fps on Android!
   - Bottom Action Bar (when a row is selected): `[-10T]` `[-1T]` `[+1T]` `[+10T]` `[Flip ▼/▲]` `[Shift Tail...]` `[Jump Here]` `[Delete]`.

---

### 5.7 CI Build & Packaging (`.github/workflows/build.yml`)

- Uses `geode-sdk/build-geode-mod@v6` across matrix:
  - `Android64` (`ubuntu-latest`)
  - `Android32` (`ubuntu-latest`)
  - Combined into a single universal `aether.aetherbot.geode` via `geode-sdk/build-geode-mod/combine@v6` and uploaded as GitHub Actions artifact (plus GitHub Release upload on version tags `v*`).
- `mod.json` targets `"geode": "v6.0.0"` and `"gd": { "android": "2.209" }`.

---

## 6. Verification & Testing Strategy

Because Android Geode mods cannot execute GD's proprietary runtime inside Linux CI alone, verification is split into two concrete layers:
1. **Host C++ Unit Test Suite (runs natively on Linux CI & locally via `clang++`):**
   - `.abm` binary round-trip serialization, varint edge cases, CRC32 corruption rejection, atomic write safety.
   - `.gdr2` and `.slc` cross-format import/export fidelity tests (including sub-tick mapping).
   - `TPSEngine` deterministic `double` accumulator precision test (`1,000,000 TPS × 10 minutes = 600,000,000 ticks` with zero drift) + `InputPrecision` 1M Hz sub-step partition sum invariant (`sum(dt_k) == 1/240`) + `Lock-Delta` CPU budget cap monotonicity test.
   - `MacroEngine` tick cursor, checkpoint truncation, held-input reconciliation, mid-level `TPSChangeEvent` transitions, and `MacroEditor` batch-shift / undo invariants.
2. **On-Device Android GD 2.209 Verification Checklist:**
   - Install `.geode` artifact into Geode Android launcher on GD 2.209.
   - Verify 240Hz + 1,000,000 Hz `InputPrecision` recording & playback across a 3+ minute level with Practice checkpoints (zero desync, 0% FPS drop).
   - Verify `TrueHighTPS` at `10,000` / `100,000` / `1,000,000 TPS` (Silent ship physics + `Decimation`, `TurboPlayerSubstep`, and `StrictFullTick` fallback) confirming smooth 60fps UI/touch under `Lock-Delta` and zero tick skipping.
   - Verify Multi-Scale Frame Stepper (`1T` / `100T` / `1/240s`) forward & backward across a 2.2 move/spawn trigger segment.
   - Verify Auto-Safe Mode blocks star/percentage submission at 100%.
   - Verify touch-swallowing (rapid UI dock taps never cause unintended player jump).

---

## 7. Design Calls Left to Builder vs Settled Here

### Calls Settled in This Spec (for user verification)
- **Mod name & native format:** `AetherBot` (`aether.aetherbot`) and `.abm` (easy to rename in one place before scaffold).
- **Unlocked TPS & `subTickDivisor`:** No artificial ceiling on `targetTPS` (`240` -> `100k` -> `1M` -> `10M+` via numeric input + presets); `InputPrecision` uses `uint32_t subTickDivisor` (default `4,167` = `1,000,080 Hz` resolution, 0% lag between clicks).
- **3-Tier Acceleration:** `Decimation` (default), `TurboPlayerSubstep` (optional classic Silent 20x–50x turbo with heavy-trigger warning), and `StrictFullTick` fallback.
- **Multi-Scale Frame Stepper:** Stride chip on Quick Dock (`1T` / `10T` / `100T` / `1kT` / `1/240s`) for ergonomic Silent botting at 100k–1M+ TPS.
- **Default `FrameFixMode`:** `OnInput` (best trade-off between tiny `.abm` file size and zero long-level drift).
- **Default Backstep Mode:** `Trigger-Safe Backstep` ON with auto internal checkpoints every `480` ticks during Frame-Stepping.
- **Default `TrueHighTPS` CPU Budget Guard:** `18.0 ms` per render frame (maintains responsive ~50–60fps Android UI & touch even on 100k+ object ILL levels without ever skipping ticks).
- **Macro Editor performance:** Virtualized row recycling (mandatory for 50k+ input ILL macros on Android).
- **Mid-Level TPS Changes:** Supported natively in `.abm` via `Section 4: TPSChangeStream` plus automatic Playback TPS lock.
- **Trajectory Orb/Trigger Isolation:** Shadow `PlayerObject` clone + atomic `m_hasBeenActivated` rollback log so preview paths never pre-trigger real orbs/portals.
- **Showcase Clean Mode Recovery:** Automatic `Exit Clean Mode` chip in `PauseLayer` + 3-finger tap toggle so mobile users can never get locked out of UI.

### Explicitly Left to Builder (Implementation Details)
- Exact CMake target naming and helper source splitting within the module layout above.
- Exact Broma method parameter adjustments if GD 2.209 minor patch (`2.209` vs `2.2091`) tweaks an overload signature in Geode v6 headers.
- Specific visual sprite asset generation (procedural `CCDrawNode` / minimal icon PNGs) following the Glass palette defined in Section 5.6.
