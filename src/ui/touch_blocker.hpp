// src/ui/touch_blocker.hpp
// C++23 / Geode v6 / High-priority -500 touch-swallowing guard (zero gameplay bleed) / GD 2.209 Android

#pragma once

#include <Geode/Geode.hpp>
#include <functional>

namespace aether::ui {

class TouchBlockerLayer : public cocos2d::CCLayer {
public:
    static constexpr int kTouchPriority = -500;

    static TouchBlockerLayer* create(bool swallowAll = false);

    void setSwallowAll(bool swallowAll) noexcept { m_swallowAll = swallowAll; }
    void setTapOutsideCallback(std::function<void()> cb) { m_onTapOutside = std::move(cb); }
    void setBoundNode(cocos2d::CCNode* node) noexcept { m_boundNode = node; }

    void onEnter() override;
    void onExit() override;
    bool ccTouchBegan(cocos2d::CCTouch* touch, cocos2d::CCEvent* event) override;
    void ccTouchEnded(cocos2d::CCTouch* touch, cocos2d::CCEvent* event) override;

protected:
    bool initWithMode(bool swallowAll);

private:
    bool                  m_swallowAll = false;
    bool                  m_registered = false;
    cocos2d::CCNode*      m_boundNode = nullptr;
    std::function<void()> m_onTapOutside;
};

} // namespace aether::ui
