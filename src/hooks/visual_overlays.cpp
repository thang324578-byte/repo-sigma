// src/hooks/visual_overlays.cpp
// C++23 / Geode v6 / Viewport-culled Hitbox + Shadow-Clone Dual-Path Trajectory / GD 2.209 Android

#include "hooks/visual_overlays.hpp"
#include "state/bot_runtime.hpp"
#include "tools/trajectory_sim.hpp"

#include <Geode/modify/EffectGameObject.hpp>
#include <Geode/modify/GameObject.hpp>
#include <Geode/modify/GJBaseGameLayer.hpp>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <vector>

using namespace geode::prelude;

namespace aether::hooks {

macro::PlayerFullSnapshot capturePlayerSnapshot(const PlayerObject* p) noexcept {
    macro::PlayerFullSnapshot s{};
    if (!p) return s;
    s.x = p->m_position.x;
    s.y = p->m_position.y;
    s.yVelocity = p->m_yVelocity;
    s.platformerXVelocity = p->m_platformerXVelocity;
    s.rotation = p->getRotation();
    s.gravityMod = p->m_gravityMod;
    s.vehicleSize = p->m_vehicleSize;
    s.slopeAngle = p->m_slopeAngle;
    s.slopeStartTime = p->m_slopeStartTime;
    s.dashAngle = static_cast<float>(p->m_dashAngle);
    s.isOnSlope = p->m_isOnSlope;
    s.wasOnSlope = p->m_wasOnSlope;
    s.isDashing = p->m_isDashing;
    s.isUpsideDown = p->m_isUpsideDown;
    auto holdIt = p->m_holdingButtons.find(1);
    s.isHolding = (holdIt != p->m_holdingButtons.end() && holdIt->second);
    s.hasJustHeld = p->m_holdingLeft || p->m_holdingRight;
    s.isOnGround = p->m_isOnGround;
    s.wasJumpBuffered = p->m_wasJumpBuffered;

    uint16_t flags = 0;
    if (p->m_isUpsideDown) flags |= state_flags::kUpsideDown;
    if (p->m_vehicleSize < 0.8f) flags |= state_flags::kMini;
    if (p->m_isOnGround) flags |= state_flags::kOnGround;
    if (p->m_isDashing) flags |= state_flags::kDashing;
    if (s.isHolding) flags |= state_flags::kHolding;
    if (p->m_isOnSlope) flags |= state_flags::kOnSlope;
    s.stateFlags = flags;
    return s;
}

void applyPlayerSnapshot(PlayerObject* p, const macro::PlayerFullSnapshot& s) noexcept {
    if (!p) return;
    p->m_position.x = static_cast<float>(s.x);
    p->m_position.y = static_cast<float>(s.y);
    p->setPosition({static_cast<float>(s.x), static_cast<float>(s.y)});
    p->m_yVelocity = s.yVelocity;
    p->m_platformerXVelocity = s.platformerXVelocity;
    p->setRotation(s.rotation);
    p->m_gravityMod = s.gravityMod;
    p->m_vehicleSize = s.vehicleSize;
    p->m_slopeAngle = s.slopeAngle;
    p->m_slopeStartTime = s.slopeStartTime;
    p->m_dashAngle = static_cast<double>(s.dashAngle);
    p->m_isOnSlope = s.isOnSlope;
    p->m_wasOnSlope = s.wasOnSlope;
    p->m_isDashing = s.isDashing;
    p->m_isUpsideDown = s.isUpsideDown;
    p->m_holdingButtons[1] = s.isHolding;
    p->m_isOnGround = s.isOnGround;
    p->m_wasJumpBuffered = s.wasJumpBuffered;
}

PlayerStateFix capturePlayerFix(const PlayerObject* p, bool dualActive) noexcept {
    PlayerStateFix f{};
    if (!p) return f;
    f.x = p->m_position.x;
    f.y = p->m_position.y;
    f.yVelocity = p->m_yVelocity;
    f.xVelocity = static_cast<float>(p->m_platformerXVelocity);
    f.rotation = p->getRotation();

    auto holdIt = p->m_holdingButtons.find(1);
    bool holdingJump = (holdIt != p->m_holdingButtons.end() && holdIt->second);

    uint16_t flags = 0;
    if (p->m_isUpsideDown) flags |= state_flags::kUpsideDown;
    if (p->m_vehicleSize < 0.8f) flags |= state_flags::kMini;
    if (p->m_isOnGround) flags |= state_flags::kOnGround;
    if (p->m_isDashing) flags |= state_flags::kDashing;
    if (holdingJump) flags |= state_flags::kHolding;
    if (p->m_isOnSlope) flags |= state_flags::kOnSlope;
    if (dualActive) flags |= state_flags::kDualActive;
    f.flags = flags;
    return f;
}

void applyPlayerFix(PlayerObject* p, const PlayerStateFix& f) noexcept {
    if (!p) return;
    p->m_position.x = static_cast<float>(f.x);
    p->m_position.y = static_cast<float>(f.y);
    p->setPosition({static_cast<float>(f.x), static_cast<float>(f.y)});
    p->m_yVelocity = f.yVelocity;
    p->m_platformerXVelocity = f.xVelocity;
    p->setRotation(f.rotation);
    p->m_isUpsideDown = (f.flags & state_flags::kUpsideDown) != 0u;
    p->m_isOnGround = (f.flags & state_flags::kOnGround) != 0u;
    p->m_isOnSlope = (f.flags & state_flags::kOnSlope) != 0u;
}

macro::GameStateSnapshot captureGameStateSnapshot(const GJBaseGameLayer* layer) noexcept {
    macro::GameStateSnapshot gs{};
    if (!layer) return gs;
    gs.timeWarp = layer->m_gameState.m_timeWarp;
    gs.totalTime = layer->m_gameState.m_totalTime;
    gs.levelTime = layer->m_gameState.m_levelTime;
    gs.currentProgress = layer->m_gameState.m_currentProgress;
    gs.dualMode = layer->m_gameState.m_isDualMode;
    return gs;
}

void applyGameStateSnapshot(GJBaseGameLayer* layer, const macro::GameStateSnapshot& gs) noexcept {
    if (!layer) return;
    layer->m_gameState.m_timeWarp = gs.timeWarp;
    layer->m_gameState.m_totalTime = gs.totalTime;
    layer->m_gameState.m_levelTime = gs.levelTime;
    layer->m_gameState.m_currentProgress = gs.currentProgress;
    layer->m_gameState.m_isDualMode = gs.dualMode;
}

namespace {
tools::HitboxKind classifyGameObject(GameObject* obj) noexcept {
    switch (obj->m_objectType) {
        case GameObjectType::Solid:
        case GameObjectType::Slope:
            return tools::HitboxKind::Solid;
        case GameObjectType::Hazard:
        case GameObjectType::AnimatedHazard:
            return tools::HitboxKind::Hazard;
        default:
            return tools::HitboxKind::Passable;
    }
}

void drawRect(CCDrawNode* node, const tools::HitboxRect& r, float fillAlpha) {
    auto stroke = tools::strokeColorForKind(r.kind);
    ccColor4F border{stroke.r, stroke.g, stroke.b, stroke.a};
    ccColor4F fill{stroke.r, stroke.g, stroke.b, fillAlpha};

    float hw = r.w * 0.5f;
    float hh = r.h * 0.5f;
    CCPoint verts[4] = {
        {r.x - hw, r.y - hh},
        {r.x + hw, r.y - hh},
        {r.x + hw, r.y + hh},
        {r.x - hw, r.y + hh},
    };
    node->drawPolygon(verts, 4, fill, 0.85f, border);
}
} // namespace

VisualOverlays& VisualOverlays::get() noexcept {
    static VisualOverlays inst;
    return inst;
}

void VisualOverlays::attachTo(PlayLayer* playLayer) {
    detach();
    if (!playLayer || !playLayer->m_objectLayer) return;

    m_hitboxNode = CCDrawNode::create();
    m_hitboxNode->setID("aetherbot-hitboxes"_spr);
    playLayer->m_objectLayer->addChild(m_hitboxNode, 1500);

    m_trajectoryNode = CCDrawNode::create();
    m_trajectoryNode->setID("aetherbot-trajectory"_spr);
    playLayer->m_objectLayer->addChild(m_trajectoryNode, 1501);
    m_frameCounter = 0;
}

void VisualOverlays::detach() {
    if (m_hitboxNode) {
        m_hitboxNode->removeFromParent();
        m_hitboxNode = nullptr;
    }
    if (m_trajectoryNode) {
        m_trajectoryNode->removeFromParent();
        m_trajectoryNode = nullptr;
    }
}

void VisualOverlays::renderFrame(PlayLayer* playLayer, bool playerDead) {
    if (!playLayer) return;
    auto& rt = BotRuntime::get();
    const auto& cfg = rt.config();

    if (cfg.showcaseCleanMode) {
        if (m_hitboxNode) m_hitboxNode->clear();
        if (m_trajectoryNode) m_trajectoryNode->clear();
        return;
    }

    ++m_frameCounter;
    renderHitboxes(playLayer, playerDead);
    renderTrajectory(playLayer);
}

void VisualOverlays::renderHitboxes(PlayLayer* playLayer, bool playerDead) {
    if (!m_hitboxNode) return;
    m_hitboxNode->clear();

    auto& rt = BotRuntime::get();
    const auto& cfg = rt.config();

    bool shouldDraw = false;
    switch (cfg.hitboxMode) {
        case HitboxDisplayMode::Off:               shouldDraw = false; break;
        case HitboxDisplayMode::Always:            shouldDraw = true; break;
        case HitboxDisplayMode::OnDeath:           shouldDraw = playerDead; break;
        case HitboxDisplayMode::OnlyWhileStepping: shouldDraw = rt.isSteppingPaused(); break;
    }
    if (!shouldDraw || !playLayer->m_player1) return;

    float px = playLayer->m_player1->getPositionX();
    auto winSize = CCDirector::sharedDirector()->getWinSize();
    float zoom = std::max(0.25f, playLayer->m_gameState.m_cameraZoom);
    float halfViewW = (winSize.width * 0.65f) / zoom;
    float camLeft = px - halfViewW;
    float camRight = px + halfViewW;

    std::vector<tools::HitboxRect> candidates;
    size_t activeCount = std::min<size_t>(
        playLayer->m_activeObjects.size(),
        static_cast<size_t>(std::max(0, playLayer->m_activeObjectsCount))
    );
    if (activeCount > 0) {
        candidates.reserve(activeCount);
        for (size_t i = 0; i < activeCount; ++i) {
            GameObject* obj = playLayer->m_activeObjects[i];
            if (!obj || obj->m_isDecoration || obj->m_isDecoration2) continue;
            auto rect = obj->getObjectRect();
            if (rect.size.width <= 0.1f || rect.size.height <= 0.1f) continue;
            candidates.push_back(tools::HitboxRect{
                .x = rect.getMidX(),
                .y = rect.getMidY(),
                .w = rect.size.width,
                .h = rect.size.height,
                .rotationDeg = obj->getRotation(),
                .kind = classifyGameObject(obj),
            });
        }
    }

    auto visible = tools::cullToCamera(candidates, camLeft, camRight, 120.0f);
    for (const auto& r : visible) {
        drawRect(m_hitboxNode, r, cfg.hitboxFillOpacity);
    }

    auto drawPlayer = [&](PlayerObject* p) {
        if (!p) return;
        auto outer = p->getObjectRect();
        drawRect(m_hitboxNode, tools::HitboxRect{
            outer.getMidX(), outer.getMidY(), outer.size.width, outer.size.height,
            p->getRotation(), tools::HitboxKind::PlayerOuter
        }, cfg.hitboxFillOpacity * 0.5f);

        auto inner = p->getObjectRect(0.3f, 0.3f);
        drawRect(m_hitboxNode, tools::HitboxRect{
            inner.getMidX(), inner.getMidY(), inner.size.width, inner.size.height,
            p->getRotation(), tools::HitboxKind::PlayerInner
        }, cfg.hitboxFillOpacity * 0.8f);
    };
    drawPlayer(playLayer->m_player1);
    if (playLayer->m_gameState.m_isDualMode) {
        drawPlayer(playLayer->m_player2);
    }
}

void VisualOverlays::renderTrajectory(PlayLayer* playLayer) {
    if (!m_trajectoryNode) return;
    auto& rt = BotRuntime::get();
    const auto& cfg = rt.config();

    if (!cfg.trajectoryEnabled || !playLayer->m_player1) {
        m_trajectoryNode->clear();
        return;
    }

    // Update every frame when stepping/paused, throttled to ~30Hz in live play
    if (!rt.isSteppingPaused() && (m_frameCounter % 2u) != 0u) {
        return;
    }
    m_trajectoryNode->clear();

    uint32_t maxSteps = tools::computeTrajectoryHorizonSteps(
        rt.clock().mode(),
        rt.clock().effectiveTPS(),
        cfg.trajectoryHorizonSec,
        1.5
    );
    float simDt = static_cast<float>(
        (rt.clock().mode() == TPSMode::InputPrecision)
            ? (1.0 / 240.0)
            : std::min(1.0 / 240.0, rt.clock().stepDt())
    );

    // Shadow-clone simulation on PlayerObject with atomic activation rollback
    auto simulatePath = [&](PlayerObject* realPlayer, bool holdButton, ccColor4F color, bool dashed) {
        if (!realPlayer) return;
        auto snap = capturePlayerSnapshot(realPlayer);
        auto gsSnap = captureGameStateSnapshot(playLayer);

        // Create transient shadow PlayerObject without attaching to scene graph
        auto* shadow = PlayerObject::create(1, 1, playLayer, playLayer->m_objectLayer, false);
        if (!shadow) return;
        applyPlayerSnapshot(shadow, snap);
        if (holdButton) {
            shadow->pushButton(::PlayerButton::Jump);
        } else {
            shadow->releaseButton(::PlayerButton::Jump);
        }

        rt.setInTrajectorySim(true);
        rt.trajectoryRollback().clear();
        auto simStart = std::chrono::steady_clock::now();

        CCPoint prevPt{static_cast<float>(snap.x), static_cast<float>(snap.y)};
        for (uint32_t i = 0; i < maxSteps; ++i) {
            if ((i & 15u) == 15u) {
                double ms = std::chrono::duration<double, std::milli>(
                    std::chrono::steady_clock::now() - simStart
                ).count();
                if (ms >= 1.5) break;
            }
            shadow->update(simDt);
            CCPoint nextPt = shadow->getPosition();
            if (!dashed || (i % 4u) < 2u) {
                m_trajectoryNode->drawSegment(prevPt, nextPt, 1.4f, color);
            }
            prevPt = nextPt;
        }

        // Atomic rollback of any object activation flags touched during simulation
        for (const auto& entry : rt.trajectoryRollback().drainForRestore()) {
            auto* obj = reinterpret_cast<GameObject*>(entry.objectKey);
            if (obj) {
                obj->m_isActivated = entry.prevIsActivated;
                if (auto* enh = typeinfo_cast<EnhancedGameObject*>(obj)) {
                    enh->m_activatedByPlayer1 = entry.prevActivatedP1;
                    enh->m_activatedByPlayer2 = entry.prevActivatedP2;
                }
            }
        }
        applyGameStateSnapshot(playLayer, gsSnap);
        rt.setInTrajectorySim(false);
    };

    // P1 Hold (Cyan #38BDF8) vs Release (Coral #FB7185 dashed)
    simulatePath(playLayer->m_player1, true,  {0.220f, 0.741f, 0.973f, 0.85f}, false);
    simulatePath(playLayer->m_player1, false, {0.984f, 0.443f, 0.522f, 0.72f}, true);

    if (playLayer->m_gameState.m_isDualMode && playLayer->m_player2) {
        // P2 Hold (Violet #C084FC) vs Release (Amber #FBBF24 dashed)
        simulatePath(playLayer->m_player2, true,  {0.753f, 0.518f, 0.988f, 0.82f}, false);
        simulatePath(playLayer->m_player2, false, {0.984f, 0.749f, 0.141f, 0.72f}, true);
    }
}

} // namespace aether::hooks

// Suppress real level triggers/orb activation mutations during shadow trajectory simulation
class $modify(AetherTrajectoryObjectGuard, GameObject) {
    void activateObject() {
        auto& rt = aether::BotRuntime::get();
        if (rt.isInTrajectorySim()) {
            bool p1 = false;
            bool p2 = false;
            if (auto* enh = typeinfo_cast<EnhancedGameObject*>(this)) {
                p1 = enh->m_activatedByPlayer1;
                p2 = enh->m_activatedByPlayer2;
            }
            rt.trajectoryRollback().record(
                reinterpret_cast<uintptr_t>(this),
                this->m_isActivated,
                p1,
                p2
            );
            return;
        }
        GameObject::activateObject();
    }
};

class $modify(AetherTrajectoryTriggerGuard, EffectGameObject) {
    void triggerObject(GJBaseGameLayer* layer, int uniqueID, std::vector<int> const* remapKeys) {
        if (aether::BotRuntime::get().isInTrajectorySim()) {
            return;
        }
        EffectGameObject::triggerObject(layer, uniqueID, remapKeys);
    }
};
