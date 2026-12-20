// src/hooks/visual_overlays.hpp
// C++23 / Geode v6 / Viewport-culled Hitbox + Shadow-Clone Dual-Path Trajectory / GD 2.209 Android

#pragma once

#include "macro/macro_engine.hpp"
#include "tools/hitbox_culler.hpp"

#include <Geode/Geode.hpp>

namespace aether::hooks {

// Snapshot helpers shared between PracticeFix, BackstepBuffer, and Trajectory
macro::PlayerFullSnapshot capturePlayerSnapshot(const PlayerObject* player) noexcept;
void                      applyPlayerSnapshot(PlayerObject* player, const macro::PlayerFullSnapshot& snap) noexcept;
PlayerStateFix            capturePlayerFix(const PlayerObject* player, bool dualActive) noexcept;
void                      applyPlayerFix(PlayerObject* player, const PlayerStateFix& fix) noexcept;
macro::GameStateSnapshot  captureGameStateSnapshot(const GJBaseGameLayer* layer) noexcept;
void                      applyGameStateSnapshot(GJBaseGameLayer* layer, const macro::GameStateSnapshot& snap) noexcept;

class VisualOverlays {
public:
    static VisualOverlays& get() noexcept;

    void attachTo(PlayLayer* playLayer);
    void detach();
    void renderFrame(PlayLayer* playLayer, bool playerDead);

private:
    VisualOverlays() = default;

    void renderHitboxes(PlayLayer* playLayer, bool playerDead);
    void renderTrajectory(PlayLayer* playLayer);

    cocos2d::CCDrawNode* m_hitboxNode = nullptr;
    cocos2d::CCDrawNode* m_trajectoryNode = nullptr;
    uint64_t             m_frameCounter = 0;
};

} // namespace aether::hooks
