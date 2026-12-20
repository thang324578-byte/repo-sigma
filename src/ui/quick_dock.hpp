// src/ui/quick_dock.hpp
// C++23 / Geode v6 / Edge Quick Frame-Step & Multi-Scale Stride Dock / GD 2.209 Android

#pragma once

#include "macro/macro_types.hpp"

#include <Geode/Geode.hpp>
#include <Geode/ui/Label.hpp>

namespace aether::ui {

class QuickDock : public cocos2d::CCLayer {
public:
    static QuickDock* create();

    void rebuildLayout();
    void refreshLabels();

protected:
    bool init() override;

private:
    static const char* strideShortLabel(aether::StepStrideKind kind) noexcept;

    cocos2d::CCNode* m_panel = nullptr;
    cocos2d::CCMenu* m_menu = nullptr;
    bool             m_lastDualState = false;
    bool             m_lastPlatformerState = false;
    bool             m_lastDockLeft = false;
};

} // namespace aether::ui
