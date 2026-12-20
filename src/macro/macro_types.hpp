// src/macro/macro_types.hpp
// C++23 / portable core / AetherBot canonical macro and engine types / GD 2.209 Geode v6

#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace aether {

enum class TPSMode : uint8_t {
    InputPrecision = 0,
    TrueHighTPS = 1,
};

enum class HighTPSAccelMode : uint8_t {
    Decimation = 0,
    TurboPlayerSubstep = 1,
    StrictFullTick = 2,
};

enum class PlayerButton : uint8_t {
    Jump = 1,
    Left = 2,
    Right = 3,
};

enum class FrameFixMode : uint8_t {
    Off = 0,
    OnInput = 1,
    EveryFix = 2,
};

enum class StepStrideKind : uint8_t {
    OneTick = 0,
    TenTicks = 1,
    HundredTicks = 2,
    ThousandTicks = 3,
    OneFrame240 = 4,
};

enum class HitboxDisplayMode : uint8_t {
    Off = 0,
    Always = 1,
    OnDeath = 2,
    OnlyWhileStepping = 3,
};

namespace state_flags {
    constexpr uint16_t kUpsideDown = 1u << 0;
    constexpr uint16_t kMini       = 1u << 1;
    constexpr uint16_t kOnGround   = 1u << 2;
    constexpr uint16_t kDashing    = 1u << 3;
    constexpr uint16_t kHolding    = 1u << 4;
    constexpr uint16_t kGamemodeShift = 5u;
    constexpr uint16_t kGamemodeMask  = 0x7u << kGamemodeShift;
    constexpr uint16_t kOnSlope    = 1u << 8;
    constexpr uint16_t kDualActive = 1u << 9;
} // namespace state_flags

namespace held_mask {
    constexpr uint8_t kP1Jump  = 1u << 0;
    constexpr uint8_t kP1Left  = 1u << 1;
    constexpr uint8_t kP1Right = 1u << 2;
    constexpr uint8_t kP2Jump  = 1u << 3;
    constexpr uint8_t kP2Left  = 1u << 4;
    constexpr uint8_t kP2Right = 1u << 5;

    inline uint8_t bitFor(uint8_t player, PlayerButton btn) noexcept {
        uint8_t base = (player == 0) ? 0u : 3u;
        switch (btn) {
            case PlayerButton::Jump:  return static_cast<uint8_t>(1u << (base + 0u));
            case PlayerButton::Left:  return static_cast<uint8_t>(1u << (base + 1u));
            case PlayerButton::Right: return static_cast<uint8_t>(1u << (base + 2u));
        }
        return 0u;
    }
} // namespace held_mask

struct InputAction {
    uint64_t tick = 0;        // Absolute deterministic tick from level start (0-indexed)
    uint32_t subOffset = 0;   // 0 in TrueHighTPS; [0..subTickDivisor-1] in InputPrecision
    uint8_t  player = 0;      // 0 = P1, 1 = P2
    PlayerButton button = PlayerButton::Jump;
    bool     down = false;

    bool operator==(const InputAction&) const = default;
};

struct PlayerStateFix {
    double   x = 0.0;
    double   y = 0.0;
    double   yVelocity = 0.0;
    float    xVelocity = 0.0f;
    float    rotation = 0.0f;
    uint16_t flags = 0;

    bool operator==(const PlayerStateFix&) const = default;
};

struct PhysicsFix {
    uint64_t       tick = 0;
    bool           hasP2 = false;
    PlayerStateFix p1{};
    PlayerStateFix p2{};

    bool operator==(const PhysicsFix&) const = default;
};

struct Bookmark {
    uint64_t    tick = 0;
    std::string label;

    bool operator==(const Bookmark&) const = default;
};

struct TPSChangeEvent {
    uint64_t         tick = 0;
    TPSMode          mode = TPSMode::InputPrecision;
    HighTPSAccelMode accelMode = HighTPSAccelMode::Decimation;
    double           targetTPS = 240.0;
    uint32_t         subTickDivisor = 4167;

    bool operator==(const TPSChangeEvent&) const = default;
};

struct MacroMetadata {
    TPSMode          initialTpsMode = TPSMode::InputPrecision;
    HighTPSAccelMode initialAccelMode = HighTPSAccelMode::Decimation;
    double           initialTPS = 240.0;
    uint32_t         initialSubTickDivisor = 4167;
    uint32_t         fixInterval = 60;
    bool             platformer = false;
    int64_t          levelId = 0;
    uint64_t         totalTicks = 0;
    uint64_t         createdEpochSec = 0;
    uint32_t         rngSeed = 0;
    std::string      levelName;
    std::string      author = "aether";
    std::string      botVersion = "AetherBot 1.0.0";

    bool operator==(const MacroMetadata&) const = default;
};

struct MacroData {
    MacroMetadata               metadata{};
    std::vector<InputAction>    actions;
    std::vector<PhysicsFix>     fixes;
    std::vector<Bookmark>       bookmarks;
    std::vector<TPSChangeEvent> tpsChanges;

    bool operator==(const MacroData&) const = default;
};

} // namespace aether
