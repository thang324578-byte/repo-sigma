// src/tools/hitbox_culler.hpp
// C++23 / portable core / Viewport-culled hitbox classifier / AetherBot

#pragma once

#include <cstdint>
#include <span>
#include <vector>

namespace aether::tools {

enum class HitboxKind : uint8_t {
    Solid = 0,
    Hazard = 1,
    Passable = 2,
    PlayerOuter = 3,
    PlayerInner = 4,
};

struct HitboxRect {
    float      x = 0.0f;
    float      y = 0.0f;
    float      w = 0.0f;
    float      h = 0.0f;
    float      rotationDeg = 0.0f;
    HitboxKind kind = HitboxKind::Solid;
};

struct RgbaColor {
    float r = 1.0f;
    float g = 1.0f;
    float b = 1.0f;
    float a = 1.0f;
};

RgbaColor               strokeColorForKind(HitboxKind kind) noexcept;
std::vector<HitboxRect> cullToCamera(
    std::span<const HitboxRect> objects,
    float camLeft,
    float camRight,
    float margin = 120.0f
);

} // namespace aether::tools
