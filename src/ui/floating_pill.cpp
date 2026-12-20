// src/ui/floating_pill.cpp
// C++23 / Geode v6 / Draggable edge-snapping launcher pill + 0.6s Clean Mode trigger / GD 2.209 Android

#include "ui/floating_pill.hpp"
#include "state/bot_runtime.hpp"
#include "ui/glass_theme.hpp"
#include "ui/touch_blocker.hpp"

#include <algorithm>
#include <cmath>

using namespace geode::prelude;

namespace aether::ui {

FloatingPill* FloatingPill::create(
    std::function<void()> onTap,
    std::function<void()> onLongPressCleanMode
) {
    auto* ret = new FloatingPill();
    if (ret && ret->initWithCallbacks(std::move(onTap), std::move(onLongPressCleanMode))) {
        ret->autorelease();
        return ret;
    }
    CC_SAFE_DELETE(ret);
    return nullptr;
}

bool FloatingPill::initWithCallbacks(std::function<void()> onTap, std::function<void()> onLongPress) {
    if (!CCLayer::init()) return false;
    m_onTap = std::move(onTap);
    m_onLongPress = std::move(onLongPress);

    m_visual = CCNode::create();
    m_visual->setContentSize({kPillSize, kPillSize});
    m_visual->setAnchorPoint({0.5f, 0.5f});

    m_bgActive = makeRoundedPanel(
        {kPillSize, kPillSize},
        kPillSize * 0.5f,
        palette::kGlassBgDeep,
        palette::kCyanBorder,
        1.4f
    );
    m_visual->addChild(m_bgActive, 0);

    ccColor4F idleFill = palette::kGlassBgDeep;
    idleFill.a = 0.30f;
    ccColor4F idleBorder = palette::kCyanBorder;
    idleBorder.a = 0.35f;
    m_bgIdle = makeRoundedPanel({kPillSize, kPillSize}, kPillSize * 0.5f, idleFill, idleBorder, 1.0f);
    m_bgIdle->setVisible(false);
    m_visual->addChild(m_bgIdle, 0);

    m_glyph = makeGlassLabel("A", 0.72f, palette::kTextCyan);
    if (m_glyph) {
        m_glyph->setPosition({kPillSize * 0.5f, kPillSize * 0.5f});
        m_visual->addChild(m_glyph, 1);
    }

    this->addChild(m_visual);
    applySavedPosition();
    this->scheduleUpdate();
    return true;
}

void FloatingPill::applySavedPosition() {
    auto win = CCDirector::sharedDirector()->getWinSize();
    const auto& cfg = BotRuntime::get().config();
    float margin = safeAreaMarginX() + kPillSize * 0.5f;
    float x = (cfg.pillPosX >= 0.0f) ? std::clamp(cfg.pillPosX, margin, win.width - margin) : (win.width - margin);
    float y = (cfg.pillPosY >= 0.0f) ? std::clamp(cfg.pillPosY, margin, win.height - margin) : (win.height - margin);
    if (m_visual) {
        m_visual->setPosition({x, y});
    }
}

void FloatingPill::onEnter() {
    CCLayer::onEnter();
    if (!m_registered) {
        CCDirector::sharedDirector()->getTouchDispatcher()->addTargetedDelegate(
            this, TouchBlockerLayer::kTouchPriority - 20, true
        );
        m_registered = true;
    }
}

void FloatingPill::onExit() {
    if (m_registered) {
        CCDirector::sharedDirector()->getTouchDispatcher()->removeDelegate(this);
        m_registered = false;
    }
    CCLayer::onExit();
}

void FloatingPill::setIdleVisualState(bool idle) {
    if (m_isIdle == idle) return;
    m_isIdle = idle;
    if (m_bgActive) m_bgActive->setVisible(!idle);
    if (m_bgIdle) m_bgIdle->setVisible(idle);
    if (m_glyph) m_glyph->setOpacity(idle ? 95 : 255);
}

void FloatingPill::update(float dt) {
    if (!m_visual || !this->isVisible()) return;
    if (m_dragging) {
        m_idleTimer = 0.0f;
        setIdleVisualState(false);
        if (!m_moved && !m_longPressFired) {
            double heldSec = std::chrono::duration<double>(
                std::chrono::steady_clock::now() - m_pressStart
            ).count();
            if (heldSec >= kLongPressSec) {
                m_longPressFired = true;
                if (m_onLongPress) m_onLongPress();
            }
        }
        return;
    }

    m_idleTimer += dt;
    if (m_idleTimer >= kIdleFadeSec) {
        setIdleVisualState(true);
    }
}

bool FloatingPill::ccTouchBegan(CCTouch* touch, CCEvent*) {
    if (!this->isVisible() || !m_visual || !touch) return false;
    CCPoint local = m_visual->convertToNodeSpace(touch->getLocation());
    if (local.x < 0.0f || local.y < 0.0f || local.x > kPillSize || local.y > kPillSize) {
        return false;
    }

    m_dragging = true;
    m_moved = false;
    m_longPressFired = false;
    m_idleTimer = 0.0f;
    m_touchStartWorld = touch->getLocation();
    m_pillStartPos = m_visual->getPosition();
    m_pressStart = std::chrono::steady_clock::now();
    m_visual->setScale(0.92f);
    return true;
}

void FloatingPill::ccTouchMoved(CCTouch* touch, CCEvent*) {
    if (!m_dragging || !m_visual || !touch) return;
    CCPoint delta = touch->getLocation() - m_touchStartWorld;
    if (std::hypot(delta.x, delta.y) > 8.0f) {
        m_moved = true;
    }
    if (m_moved) {
        auto win = CCDirector::sharedDirector()->getWinSize();
        float margin = safeAreaMarginX() + kPillSize * 0.5f;
        float nx = std::clamp(m_pillStartPos.x + delta.x, margin, win.width - margin);
        float ny = std::clamp(m_pillStartPos.y + delta.y, margin, win.height - margin);
        m_visual->setPosition({nx, ny});
    }
}

void FloatingPill::ccTouchEnded(CCTouch*, CCEvent*) {
    if (!m_dragging) return;
    m_dragging = false;
    if (m_visual) m_visual->setScale(1.0f);

    if (m_moved) {
        snapToNearestEdge();
    } else if (!m_longPressFired && m_onTap) {
        m_onTap();
    }
}

void FloatingPill::ccTouchCancelled(CCTouch* t, CCEvent* e) {
    ccTouchEnded(t, e);
}

void FloatingPill::snapToNearestEdge() {
    if (!m_visual) return;
    auto win = CCDirector::sharedDirector()->getWinSize();
    float margin = safeAreaMarginX() + kPillSize * 0.5f;
    CCPoint pos = m_visual->getPosition();
    float targetX = (pos.x < win.width * 0.5f) ? margin : (win.width - margin);
    m_visual->setPosition({targetX, pos.y});

    auto& rt = BotRuntime::get();
    auto cfg = rt.config();
    cfg.pillPosX = targetX;
    cfg.pillPosY = pos.y;
    rt.applyConfig(cfg);
    rt.saveConfigToDisk();
}

} // namespace aether::ui
