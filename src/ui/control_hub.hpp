// src/ui/control_hub.hpp
// C++23 / Geode v6 / 5-Tab Glass Control Hub (Macro, Engine, Visuals, Editor, Layout) / GD 2.209 Android

#pragma once

#include <Geode/Geode.hpp>
#include <functional>

namespace aether::ui {

enum class HubTab : uint8_t {
    Macro = 0,
    Engine = 1,
    Visuals = 2,
    Editor = 3,
    Layout = 4,
};

class ControlHub : public cocos2d::CCLayer {
public:
    static ControlHub* create(
        std::function<void()> onClose,
        std::function<void()> onOpenEditor,
        std::function<void()> onLayoutChanged
    );

    void rebuild();

protected:
    bool initWithCallbacks(
        std::function<void()> onClose,
        std::function<void()> onOpenEditor,
        std::function<void()> onLayoutChanged
    );

private:
    std::function<void()> m_onClose;
    std::function<void()> m_onOpenEditor;
    std::function<void()> m_onLayoutChanged;
    HubTab                m_activeTab = HubTab::Engine;
};

} // namespace aether::ui
