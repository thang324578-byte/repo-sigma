// src/tools/hitbox_culler.cpp
// C++23 / portable core / Viewport-culled hitbox classifier / AetherBot

#include "tools/hitbox_culler.hpp"

#include <algorithm>
#include <cmath>

namespace aether::tools {

RgbaColor strokeColorForKind(HitboxKind kind) noexcept {
    switch (kind) {
        case HitboxKind::Solid:       return {0.231f, 0.510f, 0.965f, 0.90f}; // #3B82F6
        case HitboxKind::Hazard:      return {0.937f, 0.267f, 0.267f, 0.95f}; // #EF4444
        case HitboxKind::Passable:    return {0.063f, 0.725f, 0.506f, 0.90f}; // #10B981
        case HitboxKind::PlayerOuter: return {0.980f, 0.800f, 0.082f, 0.95f}; // #FACC15
        case HitboxKind::PlayerInner: return {0.925f, 0.282f, 0.600f, 0.95f}; // #EC4899
    }
    return {1.0f, 1.0f, 1.0f, 1.0f};
}

std::vector<HitboxRect> cullToCamera(
    std::span<const HitboxRect> objects,
    float camLeft,
    float camRight,
    float margin
) {
    float minX = std::min(camLeft, camRight) - std::fabs(margin);
    float maxX = std::max(camLeft, camRight) + std::fabs(margin);

    std::vector<HitboxRect> out;
    out.reserve(std::min<size_t>(objects.size(), 256u));

    for (const auto& r : objects) {
        // Conservative half-extent covers rotated bounding boxes without trig per object
        float halfSpan = std::max(std::fabs(r.w), std::fabs(r.h)) * 0.75f;
        if (r.x + halfSpan >= minX && r.x - halfSpan <= maxX) {
            out.push_back(r);
        }
    }
    return out;
}

} // namespace aether::tools
