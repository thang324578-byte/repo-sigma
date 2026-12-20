// src/macro/macro_engine.hpp
// C++23 / portable core / Deterministic MacroEngine & Practice Fix state / AetherBot

#pragma once

#include "macro/macro_types.hpp"

#include <cstdint>
#include <optional>
#include <unordered_map>
#include <utility>
#include <vector>

namespace aether::macro {

enum class BotMode : uint8_t {
    Idle = 0,
    Recording = 1,
    Playing = 2,
};

struct PlayerFullSnapshot {
    double x = 0.0;
    double y = 0.0;
    double yVelocity = 0.0;
    double platformerXVelocity = 0.0;
    float  rotation = 0.0f;
    float  gravityMod = 1.0f;
    float  vehicleSize = 1.0f;
    float  slopeAngle = 0.0f;
    double slopeStartTime = 0.0;
    float  dashAngle = 0.0f;
    bool   isOnSlope = false;
    bool   wasOnSlope = false;
    bool   isDashing = false;
    bool   isUpsideDown = false;
    bool   isHolding = false;
    bool   hasJustHeld = false;
    bool   isOnGround = false;
    bool   wasJumpBuffered = false;
    uint16_t stateFlags = 0;
};

struct GameStateSnapshot {
    float    timeWarp = 1.0f;
    double   totalTime = 0.0;
    double   levelTime = 0.0;
    uint32_t currentProgress = 0;
    bool     dualMode = false;
    uint32_t rngSeed = 0;
};

struct ExtendedCheckpointState {
    uint64_t           tick = 0;
    double             accumulator = 0.0;
    TPSMode            tpsMode = TPSMode::InputPrecision;
    HighTPSAccelMode   accelMode = HighTPSAccelMode::Decimation;
    double             targetTPS = 240.0;
    uint32_t           subTickDivisor = 4167u;
    uint8_t            heldMask = 0u;
    PlayerFullSnapshot p1{};
    PlayerFullSnapshot p2{};
    bool               hasP2 = false;
    GameStateSnapshot  gameState{};
};

struct CheckpointRestoreResult {
    bool                     found = false;
    ExtendedCheckpointState  state{};
    std::vector<InputAction> reconcileActions;
};

class MacroEngine {
public:
    void    setMode(BotMode mode) noexcept { m_mode = mode; }
    BotMode mode() const noexcept { return m_mode; }

    void            loadMacro(MacroData data);
    void            clearMacro();
    const MacroData& macro() const noexcept { return m_macro; }
    MacroData&       mutableMacro() noexcept { return m_macro; }

    void onLevelReset() noexcept;
    void seekCursorsToTick(uint64_t tick) noexcept;
    void truncateAfterTick(uint64_t tick);

    void recordInput(uint64_t tick, uint32_t subOffset, uint8_t player, PlayerButton button, bool down);
    void recordPhysicsFix(const PhysicsFix& fix);
    void recordTPSChange(const TPSChangeEvent& ev);
    void addBookmark(uint64_t tick, std::string label);

    std::vector<InputAction>      collectPlaybackActionsForTick(uint64_t tick);
    std::optional<PhysicsFix>     findPhysicsFixForTick(uint64_t tick, FrameFixMode mode, bool tickHadInput = true);
    std::optional<TPSChangeEvent> findTPSChangeForTick(uint64_t tick);

    void onCheckpointCreated(uintptr_t cpKey, const ExtendedCheckpointState& state);
    void onCheckpointRemoved(uintptr_t cpKey);
    void clearCheckpoints() noexcept;
    CheckpointRestoreResult onCheckpointLoaded(uintptr_t cpKey, uint8_t currentPhysicalHeldMask);

    std::vector<std::pair<uintptr_t, uint64_t>> listCheckpoints() const;
    std::optional<ExtendedCheckpointState>      getCheckpointState(uintptr_t cpKey) const;

private:
    BotMode   m_mode = BotMode::Idle;
    MacroData m_macro{};

    size_t    m_actionCursor = 0;
    size_t    m_fixCursor = 0;
    size_t    m_tpsCursor = 0;

    std::unordered_map<uintptr_t, ExtendedCheckpointState> m_checkpoints;
};

} // namespace aether::macro
