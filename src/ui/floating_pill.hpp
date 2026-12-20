// src/ui/floating_pill.hpp
// C++23 / Geode v6 / Draggable edge-snapping launcher pill + 0.6s Clean Mode trigger / GD 2.209 Android

#pragma once

#include <Geode/Geode.hpp>
#include <Geode/ui/Label.hpp>
#include <chrono>
#include <functional>

namespace aether::ui {

class FloatingPill : public cocos2d::CCLayer {
public:
    static constexpr float kPillSize = 44.0f;
    static constexpr double kLongPressSec = 0.6;
    static constexpr float kIdleFadeSec = 2.0f;

    static FloatingPill* create(
        std::function<void()> onTap,
        std::function<void()> onLongPressCleanMode
    );

    void onEnter() override;
    void onExit() override;
    void update(float dt) override;

    bool ccTouchBegan(cocos2d::CCTouch* touch, cocos2d::CCEvent* event) override;
    void ccTouchMoved(cocos2d::CCTouch* touch, cocos2d::CCEvent* event) override;
    void ccTouchEnded(cocos2d::CCTouch* touch, cocos2d::CCEvent* event) override;
    void ccTouchCancelled(cocos2d::CCTouch* touch, cocos2d::CCEvent* event) override;

    void applySavedPosition();

protected:
    bool initWithCallbacks(std::function<void()> onTap, std::function<void()> onLongPress);

private:
    void snapToNearestEdge();
    void setIdleVisualState(bool idle);

    std::function<void()> m_onTap;
    std::function<void()> m_onLongPress;

    cocos2d::CCNode*     m_visual = nullptr;
    cocos2d::CCDrawNode* m_bgActive = nullptr;
    cocos2d::CCDrawNode* m_bgIdle = nullptr;
    geode::Label*        m_glyph = nullptr;
    bool                 m_isIdle = false;
    bool                 m_registered = false;
    bool             m_dragging = false;
    bool             m_moved = false;
    bool             m_longPressFired = false;
    float            m_idleTimer = 0.0f;
    cocos2d::CCPoint m_touchStartWorld{};
    cocos2d::CCPoint m_pillStartPos{};
    std::chrono::steady_clock::time_point m_pressStart{};
};

} // namespace aether::ui
