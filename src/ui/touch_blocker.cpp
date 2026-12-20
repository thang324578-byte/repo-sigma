// src/ui/touch_blocker.cpp
// C++23 / Geode v6 / High-priority -500 touch-swallowing guard (zero gameplay bleed) / GD 2.209 Android

#include "ui/touch_blocker.hpp"

using namespace geode::prelude;

namespace aether::ui {

TouchBlockerLayer* TouchBlockerLayer::create(bool swallowAll) {
    auto* ret = new TouchBlockerLayer();
    if (ret && ret->initWithMode(swallowAll)) {
        ret->autorelease();
        return ret;
    }
    CC_SAFE_DELETE(ret);
    return nullptr;
}

bool TouchBlockerLayer::initWithMode(bool swallowAll) {
    if (!CCLayer::init()) return false;
    m_swallowAll = swallowAll;
    return true;
}

void TouchBlockerLayer::onEnter() {
    CCLayer::onEnter();
    if (!m_registered) {
        CCDirector::sharedDirector()->getTouchDispatcher()->addTargetedDelegate(this, kTouchPriority, true);
        m_registered = true;
    }
}

void TouchBlockerLayer::onExit() {
    if (m_registered) {
        CCDirector::sharedDirector()->getTouchDispatcher()->removeDelegate(this);
        m_registered = false;
    }
    CCLayer::onExit();
}

bool TouchBlockerLayer::ccTouchBegan(CCTouch* touch, CCEvent*) {
    if (!this->isVisible() || !touch) return false;

    if (m_boundNode && m_boundNode->isVisible()) {
        CCPoint local = m_boundNode->convertToNodeSpace(touch->getLocation());
        CCSize sz = m_boundNode->getContentSize();
        bool inside = (local.x >= 0.0f && local.y >= 0.0f && local.x <= sz.width && local.y <= sz.height);
        if (inside) return true;
        if (m_swallowAll) {
            if (m_onTapOutside) m_onTapOutside();
            return true;
        }
        return false;
    }

    return m_swallowAll;
}

void TouchBlockerLayer::ccTouchEnded(CCTouch*, CCEvent*) {}

} // namespace aether::ui
