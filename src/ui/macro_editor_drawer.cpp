// src/ui/macro_editor_drawer.cpp
// C++23 / Geode v6 / Virtualized Mobile Macro Editor Drawer (50k+ actions) / GD 2.209 Android

#include "ui/macro_editor_drawer.hpp"
#include "state/bot_runtime.hpp"
#include "ui/glass_theme.hpp"
#include "ui/touch_blocker.hpp"

#include <algorithm>
#include <cstdio>

using namespace geode::prelude;

namespace aether::ui {

MacroEditorDrawer* MacroEditorDrawer::create(std::function<void()> onClose) {
    auto* ret = new MacroEditorDrawer();
    if (ret && ret->initWithCallback(std::move(onClose))) {
        ret->autorelease();
        return ret;
    }
    CC_SAFE_DELETE(ret);
    return nullptr;
}

bool MacroEditorDrawer::initWithCallback(std::function<void()> onClose) {
    if (!CCLayer::init()) return false;
    m_onClose = std::move(onClose);
    rebuild();
    return true;
}

void MacroEditorDrawer::rebuild() {
    this->removeAllChildren();

    auto& rt = BotRuntime::get();
    auto& vm = rt.editorModel();
    vm.invalidate();

    auto win = CCDirector::sharedDirector()->getWinSize();
    CCSize cardSz{win.width * 0.84f, win.height * 0.88f};
    CCPoint cardOrigin{(win.width - cardSz.width) * 0.5f, (win.height - cardSz.height) * 0.5f};

    auto* dim = CCLayerColor::create({4, 8, 16, 125}, win.width, win.height);
    this->addChild(dim, 0);

    auto* card = CCNode::create();
    card->setContentSize(cardSz);
    card->setPosition(cardOrigin);
    card->addChild(makeRoundedPanel(cardSz, 14.0f, palette::kGlassBgDeep, palette::kGlassBorder, 1.2f), 0);

    auto* blocker = TouchBlockerLayer::create(true);
    blocker->setBoundNode(card);
    blocker->setTapOutsideCallback([this]() {
        if (m_onClose) m_onClose();
    });
    this->addChild(blocker, 1);
    this->addChild(card, 2);

    auto* menu = CCMenu::create();
    menu->setPosition({0.0f, 0.0f});
    menu->setTouchPriority(TouchBlockerLayer::kTouchPriority - 10);
    card->addChild(menu, 2);

    size_t totalRows = vm.totalFilteredRows();
    if (m_firstRow >= totalRows) {
        m_firstRow = (totalRows > kRowsPerPage) ? (totalRows - kRowsPerPage) : 0;
    }

    // Header + Filter Bar
    float topY = cardSz.height - 20.0f;
    char titleBuf[96];
    std::snprintf(titleBuf, sizeof(titleBuf), "Macro Editor (%zu rows)", totalRows);
    if (auto* title = makeGlassLabel(titleBuf, 0.44f, palette::kTextCyan)) {
        title->setAnchorPoint({0.0f, 0.5f});
        title->setPosition({14.0f, topY});
        card->addChild(title, 3);
    }

    auto addTopBtn = [&](const std::string& txt, float x, float w, PillTone tone, std::function<void()> fn) {
        auto* b = makeGlassButton(txt, {w, 24.0f}, tone, std::move(fn), 0.34f);
        b->setPosition({x, topY});
        menu->addChild(b);
    };

    float rightX = cardSz.width - 28.0f;
    addTopBtn("X", rightX, 28.0f, PillTone::Danger, [this]() { if (m_onClose) m_onClose(); });
    addTopBtn("Redo", rightX - 44.0f, 44.0f, vm.canRedo() ? PillTone::Default : PillTone::Default, [this]() {
        BotRuntime::get().editorModel().redo();
        rebuild();
    });
    addTopBtn("Undo", rightX - 94.0f, 44.0f, vm.canUndo() ? PillTone::Accent : PillTone::Default, [this]() {
        BotRuntime::get().editorModel().undo();
        rebuild();
    });
    addTopBtn("+Add", rightX - 144.0f, 44.0f, PillTone::Accent, [this]() {
        auto& runtime = BotRuntime::get();
        runtime.editorModel().insertAction(runtime.clock().currentTick(), 0u, PlayerButton::Jump, true);
        rebuild();
    });

    // Filter row
    float filterY = topY - 28.0f;
    struct FilterChip { const char* name; EditorFilter f; };
    static constexpr FilterChip kFilters[4] = {
        {"All", EditorFilter::All},
        {"P1", EditorFilter::P1Only},
        {"P2", EditorFilter::P2Only},
        {"Marks", EditorFilter::Bookmarks},
    };
    float fx = 36.0f;
    for (const auto& fc : kFilters) {
        auto* btn = makeGlassButton(
            fc.name, {48.0f, 22.0f},
            vm.filter() == fc.f ? PillTone::Accent : PillTone::Default,
            [this, f = fc.f]() {
                BotRuntime::get().editorModel().setFilter(f);
                m_firstRow = 0;
                rebuild();
            },
            0.33f
        );
        btn->setPosition({fx, filterY});
        menu->addChild(btn);
        fx += 54.0f;
    }

    // Virtualized page controls
    auto* pgUp = makeGlassButton("PgUp", {44.0f, 22.0f}, PillTone::Default, [this]() {
        m_firstRow = (m_firstRow >= kRowsPerPage) ? (m_firstRow - kRowsPerPage) : 0;
        rebuild();
    }, 0.32f);
    pgUp->setPosition({cardSz.width - 80.0f, filterY});
    menu->addChild(pgUp);

    auto* pgDn = makeGlassButton("PgDn", {44.0f, 22.0f}, PillTone::Default, [this, totalRows]() {
        if (m_firstRow + kRowsPerPage < totalRows) m_firstRow += kRowsPerPage;
        rebuild();
    }, 0.32f);
    pgDn->setPosition({cardSz.width - 30.0f, filterY});
    menu->addChild(pgDn);

    // Virtualized visible rows (O(kRowsPerPage) nodes regardless of 50k+ macro size)
    auto rows = vm.sliceVisibleRows(m_firstRow, kRowsPerPage);
    float listTopY = filterY - 26.0f;
    float rowH = std::max(20.0f, (listTopY - 42.0f) / static_cast<float>(kRowsPerPage));
    float rowW = cardSz.width - 28.0f;

    for (size_t i = 0; i < rows.size(); ++i) {
        const auto& r = rows[i];
        size_t filteredIdx = m_firstRow + i;
        char rowTxt[128];
        if (r.isBookmark) {
            std::snprintf(rowTxt, sizeof(rowTxt), "#%zu | T:%llu (%.3fs) | MARK: %s",
                          filteredIdx + 1,
                          static_cast<unsigned long long>(r.tick),
                          r.timeSec,
                          r.label.c_str());
        } else {
            const char* btnName = (r.button == PlayerButton::Left) ? "LEFT"
                                : (r.button == PlayerButton::Right) ? "RIGHT" : "JUMP";
            std::snprintf(rowTxt, sizeof(rowTxt), "#%zu | T:%llu (%.3fs) | P%u %s %s",
                          filteredIdx + 1,
                          static_cast<unsigned long long>(r.tick),
                          r.timeSec,
                          static_cast<unsigned>(r.player + 1u),
                          btnName,
                          r.down ? "DOWN" : "UP");
        }

        auto* rowBtn = makeGlassButton(
            rowTxt,
            {rowW, rowH - 3.0f},
            r.selected ? PillTone::Accent : PillTone::Default,
            [this, filteredIdx]() {
                BotRuntime::get().editorModel().selectRow(filteredIdx);
                rebuild();
            },
            0.34f
        );
        rowBtn->setPosition({cardSz.width * 0.5f, listTopY - (static_cast<float>(i) + 0.5f) * rowH});
        menu->addChild(rowBtn);
    }

    // Bottom Touch Action Bar
    float barY = 20.0f;
    struct EditAct { const char* label; PillTone tone; std::function<void()> fn; };
    std::vector<EditAct> acts = {
        {"-10T", PillTone::Default, [this]() { BotRuntime::get().editorModel().nudgeSelected(-10); rebuild(); }},
        {"-1T",  PillTone::Default, [this]() { BotRuntime::get().editorModel().nudgeSelected(-1); rebuild(); }},
        {"+1T",  PillTone::Default, [this]() { BotRuntime::get().editorModel().nudgeSelected(1); rebuild(); }},
        {"+10T", PillTone::Default, [this]() { BotRuntime::get().editorModel().nudgeSelected(10); rebuild(); }},
        {"Flip", PillTone::Accent,  [this]() { BotRuntime::get().editorModel().flipSelectedDown(); rebuild(); }},
        {"Shf-10", PillTone::Warn,  [this]() {
            auto& m = BotRuntime::get().editorModel();
            if (auto t = m.selectedTick()) { m.shiftTailFromTick(*t, -10); rebuild(); }
        }},
        {"Shf+10", PillTone::Warn,  [this]() {
            auto& m = BotRuntime::get().editorModel();
            if (auto t = m.selectedTick()) { m.shiftTailFromTick(*t, 10); rebuild(); }
        }},
        {"Del",  PillTone::Danger,  [this]() { BotRuntime::get().editorModel().deleteSelected(); rebuild(); }},
    };

    float btnW = (cardSz.width - 28.0f - 4.0f * (acts.size() - 1)) / static_cast<float>(acts.size());
    float ax = 14.0f + btnW * 0.5f;
    for (auto& a : acts) {
        auto* b = makeGlassButton(a.label, {btnW, 26.0f}, a.tone, std::move(a.fn), 0.31f);
        b->setPosition({ax, barY});
        menu->addChild(b);
        ax += btnW + 4.0f;
    }
}

} // namespace aether::ui
