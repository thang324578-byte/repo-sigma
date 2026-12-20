// src/ui/macro_editor_drawer.hpp
// C++23 / Geode v6 / Virtualized Mobile Macro Editor Drawer (50k+ actions) / GD 2.209 Android

#pragma once

#include <Geode/Geode.hpp>
#include <cstddef>
#include <functional>

namespace aether::ui {

class MacroEditorDrawer : public cocos2d::CCLayer {
public:
    static constexpr size_t kRowsPerPage = 8u;

    static MacroEditorDrawer* create(std::function<void()> onClose);

    void rebuild();

protected:
    bool initWithCallback(std::function<void()> onClose);

private:
    std::function<void()> m_onClose;
    size_t                m_firstRow = 0;
};

} // namespace aether::ui
