// src/ui/control_hub.cpp
// C++23 / Geode v6 / 5-Tab Glass Control Hub (Macro, Engine, Visuals, Editor, Layout) / GD 2.209 Android

#include "ui/control_hub.hpp"
#include "state/bot_runtime.hpp"
#include "ui/glass_theme.hpp"
#include "ui/touch_blocker.hpp"

#include <Geode/ui/TextInput.hpp>
#include <cmath>
#include <cstdio>
#include <cstdlib>

using namespace geode::prelude;

namespace aether::ui {

ControlHub* ControlHub::create(
    std::function<void()> onClose,
    std::function<void()> onOpenEditor,
    std::function<void()> onLayoutChanged
) {
    auto* ret = new ControlHub();
    if (ret && ret->initWithCallbacks(std::move(onClose), std::move(onOpenEditor), std::move(onLayoutChanged))) {
        ret->autorelease();
        return ret;
    }
    CC_SAFE_DELETE(ret);
    return nullptr;
}

bool ControlHub::initWithCallbacks(
    std::function<void()> onClose,
    std::function<void()> onOpenEditor,
    std::function<void()> onLayoutChanged
) {
    if (!CCLayer::init()) return false;
    m_onClose = std::move(onClose);
    m_onOpenEditor = std::move(onOpenEditor);
    m_onLayoutChanged = std::move(onLayoutChanged);
    rebuild();
    return true;
}

void ControlHub::rebuild() {
    this->removeAllChildren();

    auto& rt = BotRuntime::get();
    const auto& cfg = rt.config();
    auto win = CCDirector::sharedDirector()->getWinSize();

    CCSize cardSz{win.width * 0.78f, win.height * 0.84f};
    CCPoint origin{(win.width - cardSz.width) * 0.5f, (win.height - cardSz.height) * 0.5f};

    auto* dim = CCLayerColor::create({4, 8, 16, 105}, win.width, win.height);
    this->addChild(dim, 0);

    ccColor4F fill = palette::kGlassBgDeep;
    fill.a = std::min(0.95f, cfg.uiOpacity + 0.12f);

    auto* card = CCNode::create();
    card->setContentSize(cardSz);
    card->setPosition(origin);
    card->addChild(makeRoundedPanel(cardSz, 14.0f, fill, palette::kGlassBorder, 1.2f), 0);

    auto* blocker = TouchBlockerLayer::create(true);
    blocker->setBoundNode(card);
    blocker->setTapOutsideCallback([this]() {
        BotRuntime::get().saveConfigToDisk();
        if (m_onClose) m_onClose();
    });
    this->addChild(blocker, 1);
    this->addChild(card, 2);

    auto* menu = CCMenu::create();
    menu->setPosition({0.0f, 0.0f});
    menu->setTouchPriority(TouchBlockerLayer::kTouchPriority - 10);
    card->addChild(menu, 2);

    // Left Tab Rail (92pt wide)
    constexpr float kRailW = 88.0f;
    if (auto* brand = makeGlassLabel("AETHERBOT", 0.44f, palette::kTextCyan)) {
        brand->setPosition({kRailW * 0.5f, cardSz.height - 18.0f});
        card->addChild(brand, 3);
    }

    struct TabDef { const char* name; HubTab tab; };
    static constexpr TabDef kTabs[5] = {
        {"Macro",   HubTab::Macro},
        {"Engine",  HubTab::Engine},
        {"Visuals", HubTab::Visuals},
        {"Editor",  HubTab::Editor},
        {"Layout",  HubTab::Layout},
    };
    float ty = cardSz.height - 46.0f;
    for (const auto& td : kTabs) {
        auto* tb = makeGlassButton(
            td.name,
            {kRailW - 14.0f, 28.0f},
            m_activeTab == td.tab ? PillTone::Accent : PillTone::Default,
            [this, tab = td.tab]() {
                m_activeTab = tab;
                rebuild();
            },
            0.38f
        );
        tb->setPosition({kRailW * 0.5f, ty});
        menu->addChild(tb);
        ty -= 34.0f;
    }

    // Close button top-right
    auto* closeBtn = makeGlassButton("X", {26.0f, 24.0f}, PillTone::Danger, [this]() {
        BotRuntime::get().saveConfigToDisk();
        if (m_onClose) m_onClose();
    }, 0.36f);
    closeBtn->setPosition({cardSz.width - 20.0f, cardSz.height - 18.0f});
    menu->addChild(closeBtn);

    // Right Pane layout helpers
    float paneX = kRailW + 14.0f;
    float paneW = cardSz.width - kRailW - 28.0f;
    float rowY = cardSz.height - 26.0f;

    auto addHeader = [&](const std::string& text) {
        if (auto* lbl = makeGlassLabel(text, 0.40f, palette::kTextMuted)) {
            lbl->setAnchorPoint({0.0f, 0.5f});
            lbl->setPosition({paneX, rowY});
            card->addChild(lbl, 3);
        }
        rowY -= 22.0f;
    };

    auto addChipRow = [&](const std::string& label, const std::vector<std::tuple<std::string, PillTone, std::function<void()>>>& chips) {
        if (auto* lbl = makeGlassLabel(label, 0.38f, palette::kTextPrimary)) {
            lbl->setAnchorPoint({0.0f, 0.5f});
            lbl->setPosition({paneX, rowY});
            card->addChild(lbl, 3);
        }
        float cx = paneX + paneW;
        for (auto it = chips.rbegin(); it != chips.rend(); ++it) {
            const auto& [txt, tone, cb] = *it;
            float w = std::max(40.0f, static_cast<float>(txt.size()) * 6.5f + 14.0f);
            cx -= w * 0.5f;
            auto* b = makeGlassButton(txt, {w, 24.0f}, tone, cb, 0.33f);
            b->setPosition({cx, rowY});
            menu->addChild(b);
            cx -= (w * 0.5f + 5.0f);
        }
        rowY -= 30.0f;
    };

    if (m_activeTab == HubTab::Macro) {
        addHeader("MACRO CONTROL (.ABM / .GDR2 / .SLC)");
        auto mode = rt.macroEngine().mode();
        addChipRow("Mode", {
            {"IDLE", mode == macro::BotMode::Idle ? PillTone::Accent : PillTone::Default, [this]() {
                BotRuntime::get().macroEngine().setMode(macro::BotMode::Idle);
                BotRuntime::get().restoreUserTPSAfterPlayback();
                rebuild();
            }},
            {"REC", mode == macro::BotMode::Recording ? PillTone::Danger : PillTone::Default, [this]() {
                auto& r = BotRuntime::get();
                r.macroEngine().setMode(macro::BotMode::Recording);
                r.restoreUserTPSAfterPlayback();
                r.refreshSafeMode();
                rebuild();
            }},
            {"PLAY", mode == macro::BotMode::Playing ? PillTone::Accent : PillTone::Default, [this]() {
                auto& r = BotRuntime::get();
                r.macroEngine().setMode(macro::BotMode::Playing);
                r.lockPlaybackTPSFromMacro();
                r.refreshSafeMode();
                rebuild();
            }},
        });

        addChipRow("Frame Fixes", {
            {"Off", cfg.frameFixMode == FrameFixMode::Off ? PillTone::Accent : PillTone::Default, [this]() {
                auto c = BotRuntime::get().config(); c.frameFixMode = FrameFixMode::Off; BotRuntime::get().applyConfig(c); rebuild();
            }},
            {"OnInput", cfg.frameFixMode == FrameFixMode::OnInput ? PillTone::Accent : PillTone::Default, [this]() {
                auto c = BotRuntime::get().config(); c.frameFixMode = FrameFixMode::OnInput; BotRuntime::get().applyConfig(c); rebuild();
            }},
            {"Every", cfg.frameFixMode == FrameFixMode::EveryFix ? PillTone::Accent : PillTone::Default, [this]() {
                auto c = BotRuntime::get().config(); c.frameFixMode = FrameFixMode::EveryFix; BotRuntime::get().applyConfig(c); rebuild();
            }},
        });

        std::string saveName = rt.macroEngine().macro().metadata.levelName;
        if (saveName.empty()) saveName = "aether_macro";
        addChipRow("Save / Export", {
            {"Save .abm", PillTone::Accent, [this, saveName]() {
                auto res = BotRuntime::get().saveMacroAtomic(saveName, formats::MacroFormat::Abm);
                if (!res) BotRuntime::get().setStatusMessage("Err: " + res.error());
                rebuild();
            }},
            {".gdr2", PillTone::Default, [this, saveName]() {
                std::string warn;
                auto res = BotRuntime::get().saveMacroAtomic(saveName, formats::MacroFormat::Gdr2, {}, &warn);
                if (!res) BotRuntime::get().setStatusMessage("Err: " + res.error());
                else if (!warn.empty()) BotRuntime::get().setStatusMessage(warn);
                rebuild();
            }},
            {".slc", PillTone::Default, [this, saveName]() {
                std::string warn;
                auto res = BotRuntime::get().saveMacroAtomic(saveName, formats::MacroFormat::Slc, {}, &warn);
                if (!res) BotRuntime::get().setStatusMessage("Err: " + res.error());
                else if (!warn.empty()) BotRuntime::get().setStatusMessage(warn);
                rebuild();
            }},
        });

        addHeader("SAVED MACROS (TAP TO LOAD)");
        auto saved = rt.listSavedMacros();
        size_t maxShow = std::min<size_t>(saved.size(), 3u);
        for (size_t i = 0; i < maxShow; ++i) {
            auto entry = saved[i];
            auto* b = makeGlassButton(entry.name, {paneW, 22.0f}, PillTone::Default, [this, path = entry.path]() {
                auto res = BotRuntime::get().loadMacroFromPath(path);
                if (!res) BotRuntime::get().setStatusMessage("Err: " + res.error());
                rebuild();
            }, 0.34f);
            b->setPosition({paneX + paneW * 0.5f, rowY});
            menu->addChild(b);
            rowY -= 25.0f;
        }

        if (!rt.lastStatusMessage().empty()) {
            if (auto* stLbl = makeGlassLabel(rt.lastStatusMessage(), 0.34f, palette::kTextCyan)) {
                stLbl->setAnchorPoint({0.0f, 0.5f});
                stLbl->setPosition({paneX, 16.0f});
                card->addChild(stLbl, 3);
            }
        }
    } else if (m_activeTab == HubTab::Engine) {
        addHeader("UNLOCKED 3-TIER TPS ENGINE (60 -> 1M+ TPS)");
        addChipRow("TPS Mode", {
            {"Input 1M+Hz", cfg.tpsMode == TPSMode::InputPrecision ? PillTone::Accent : PillTone::Default, [this]() {
                auto c = BotRuntime::get().config(); c.tpsMode = TPSMode::InputPrecision; BotRuntime::get().applyConfig(c); rebuild();
            }},
            {"True High-TPS", cfg.tpsMode == TPSMode::TrueHighTPS ? PillTone::Accent : PillTone::Default, [this]() {
                auto c = BotRuntime::get().config(); c.tpsMode = TPSMode::TrueHighTPS; BotRuntime::get().applyConfig(c); rebuild();
            }},
        });

        // Direct unlocked numeric TPS input + Silent presets (240 / 1k / 10k / 100k / 1M)
        char tpsStr[32];
        std::snprintf(tpsStr, sizeof(tpsStr), "%.0f", cfg.targetTPS);
        if (auto* lbl = makeGlassLabel("Custom TPS:", 0.38f, palette::kTextPrimary)) {
            lbl->setAnchorPoint({0.0f, 0.5f});
            lbl->setPosition({paneX, rowY});
            card->addChild(lbl, 3);
        }
        if (auto* tpsInput = geode::TextInput::create(110.0f, "240 .. 1000000+")) {
            tpsInput->setFilter("0123456789.");
            tpsInput->setString(tpsStr);
            tpsInput->setPosition({paneX + 128.0f, rowY});
            tpsInput->setCallback([](const std::string& val) {
                char* end = nullptr;
                double v = std::strtod(val.c_str(), &end);
                if (end != val.c_str() && std::isfinite(v) && v >= 60.0) {
                    auto c = BotRuntime::get().config();
                    c.targetTPS = v;
                    c.subTickDivisor = computeSubTickDivisor(v);
                    BotRuntime::get().applyConfig(c);
                }
            });
            card->addChild(tpsInput, 4);
        }
        rowY -= 30.0f;

        addChipRow("Presets", {
            {"240",  std::fabs(cfg.targetTPS - 240.0) < 1.0 ? PillTone::Accent : PillTone::Default, [this]() { auto c = BotRuntime::get().config(); c.targetTPS = 240.0; BotRuntime::get().applyConfig(c); rebuild(); }},
            {"1k",   std::fabs(cfg.targetTPS - 1000.0) < 1.0 ? PillTone::Accent : PillTone::Default, [this]() { auto c = BotRuntime::get().config(); c.targetTPS = 1000.0; BotRuntime::get().applyConfig(c); rebuild(); }},
            {"10k",  std::fabs(cfg.targetTPS - 10000.0) < 1.0 ? PillTone::Accent : PillTone::Default, [this]() { auto c = BotRuntime::get().config(); c.targetTPS = 10000.0; BotRuntime::get().applyConfig(c); rebuild(); }},
            {"100k", std::fabs(cfg.targetTPS - 100000.0) < 1.0 ? PillTone::Accent : PillTone::Default, [this]() { auto c = BotRuntime::get().config(); c.targetTPS = 100000.0; BotRuntime::get().applyConfig(c); rebuild(); }},
            {"1M",   std::fabs(cfg.targetTPS - 1000000.0) < 1.0 ? PillTone::Accent : PillTone::Default, [this]() { auto c = BotRuntime::get().config(); c.targetTPS = 1000000.0; BotRuntime::get().applyConfig(c); rebuild(); }},
        });

        addChipRow("Accel", {
            {"Decim", cfg.accelMode == HighTPSAccelMode::Decimation ? PillTone::Accent : PillTone::Default, [this]() {
                auto c = BotRuntime::get().config(); c.accelMode = HighTPSAccelMode::Decimation; BotRuntime::get().applyConfig(c); rebuild();
            }},
            {"Turbo*", cfg.accelMode == HighTPSAccelMode::TurboPlayerSubstep ? PillTone::Warn : PillTone::Default, [this]() {
                auto c = BotRuntime::get().config(); c.accelMode = HighTPSAccelMode::TurboPlayerSubstep; BotRuntime::get().applyConfig(c); rebuild();
            }},
            {"Strict", cfg.accelMode == HighTPSAccelMode::StrictFullTick ? PillTone::Accent : PillTone::Default, [this]() {
                auto c = BotRuntime::get().config(); c.accelMode = HighTPSAccelMode::StrictFullTick; BotRuntime::get().applyConfig(c); rebuild();
            }},
        });

        if (cfg.accelMode == HighTPSAccelMode::TurboPlayerSubstep) {
            if (auto* warn = makeGlassLabel("*Turbo: 20-50x for classic Silent; use Decim/Strict on dense 2.2 triggers", 0.30f, palette::kTextWarn)) {
                warn->setAnchorPoint({0.0f, 0.5f});
                warn->setPosition({paneX, rowY + 8.0f});
                card->addChild(warn, 3);
            }
            rowY -= 14.0f;
        }

        addChipRow("Speedhack", {
            {"0.1x",  std::fabs(cfg.speedhack - 0.1) < 0.01 ? PillTone::Warn : PillTone::Default, [this]() { auto c = BotRuntime::get().config(); c.speedhack = 0.1; BotRuntime::get().applyConfig(c); rebuild(); }},
            {"0.25x", std::fabs(cfg.speedhack - 0.25) < 0.01 ? PillTone::Warn : PillTone::Default, [this]() { auto c = BotRuntime::get().config(); c.speedhack = 0.25; BotRuntime::get().applyConfig(c); rebuild(); }},
            {"0.5x",  std::fabs(cfg.speedhack - 0.5) < 0.01 ? PillTone::Warn : PillTone::Default, [this]() { auto c = BotRuntime::get().config(); c.speedhack = 0.5; BotRuntime::get().applyConfig(c); rebuild(); }},
            {"1.0x",  std::fabs(cfg.speedhack - 1.0) < 0.01 ? PillTone::Accent : PillTone::Default, [this]() { auto c = BotRuntime::get().config(); c.speedhack = 1.0; BotRuntime::get().applyConfig(c); rebuild(); }},
        });

        addChipRow("Audio & Backstep", {
            {"SyncAud", cfg.syncAudioSpeed ? PillTone::Accent : PillTone::Default, [this]() {
                auto c = BotRuntime::get().config(); c.syncAudioSpeed = !c.syncAudioSpeed; BotRuntime::get().applyConfig(c); rebuild();
            }},
            {"KeepPitch", cfg.preserveAudioPitch ? PillTone::Accent : PillTone::Default, [this]() {
                auto c = BotRuntime::get().config(); c.preserveAudioPitch = !c.preserveAudioPitch; BotRuntime::get().applyConfig(c); rebuild();
            }},
            {"TrigSafe", cfg.triggerSafeBackstep ? PillTone::Accent : PillTone::Default, [this]() {
                auto c = BotRuntime::get().config(); c.triggerSafeBackstep = !c.triggerSafeBackstep; BotRuntime::get().applyConfig(c); rebuild();
            }},
        });
    } else if (m_activeTab == HubTab::Visuals) {
        addHeader("TRAJECTORY, HITBOX & SHOWCASE");
        addChipRow("Trajectory", {
            {cfg.trajectoryEnabled ? "ON" : "OFF", cfg.trajectoryEnabled ? PillTone::Accent : PillTone::Default, [this]() {
                auto c = BotRuntime::get().config(); c.trajectoryEnabled = !c.trajectoryEnabled; BotRuntime::get().applyConfig(c); rebuild();
            }},
            {"0.5s", std::fabs(cfg.trajectoryHorizonSec - 0.5) < 0.05 ? PillTone::Accent : PillTone::Default, [this]() {
                auto c = BotRuntime::get().config(); c.trajectoryHorizonSec = 0.5; BotRuntime::get().applyConfig(c); rebuild();
            }},
            {"1.0s", std::fabs(cfg.trajectoryHorizonSec - 1.0) < 0.05 ? PillTone::Accent : PillTone::Default, [this]() {
                auto c = BotRuntime::get().config(); c.trajectoryHorizonSec = 1.0; BotRuntime::get().applyConfig(c); rebuild();
            }},
        });

        addChipRow("Hitbox", {
            {"Off",    cfg.hitboxMode == HitboxDisplayMode::Off ? PillTone::Accent : PillTone::Default, [this]() { auto c = BotRuntime::get().config(); c.hitboxMode = HitboxDisplayMode::Off; BotRuntime::get().applyConfig(c); rebuild(); }},
            {"Always", cfg.hitboxMode == HitboxDisplayMode::Always ? PillTone::Accent : PillTone::Default, [this]() { auto c = BotRuntime::get().config(); c.hitboxMode = HitboxDisplayMode::Always; BotRuntime::get().applyConfig(c); rebuild(); }},
            {"Death",  cfg.hitboxMode == HitboxDisplayMode::OnDeath ? PillTone::Accent : PillTone::Default, [this]() { auto c = BotRuntime::get().config(); c.hitboxMode = HitboxDisplayMode::OnDeath; BotRuntime::get().applyConfig(c); rebuild(); }},
            {"Step",   cfg.hitboxMode == HitboxDisplayMode::OnlyWhileStepping ? PillTone::Accent : PillTone::Default, [this]() { auto c = BotRuntime::get().config(); c.hitboxMode = HitboxDisplayMode::OnlyWhileStepping; BotRuntime::get().applyConfig(c); rebuild(); }},
        });

        addChipRow("Showcase", {
            {"Hide All UI (Clean Mode)", PillTone::Warn, [this]() {
                auto c = BotRuntime::get().config();
                c.showcaseCleanMode = true;
                BotRuntime::get().applyConfig(c);
                if (m_onLayoutChanged) m_onLayoutChanged();
                if (m_onClose) m_onClose();
            }},
        });
    } else if (m_activeTab == HubTab::Editor) {
        addHeader("ON-DEVICE MOBILE MACRO EDITOR");
        const auto& m = rt.macroEngine().macro();
        char statsBuf[96];
        std::snprintf(statsBuf, sizeof(statsBuf), "Actions: %zu | Fixes: %zu | Marks: %zu | TPS Changes: %zu",
                      m.actions.size(), m.fixes.size(), m.bookmarks.size(), m.tpsChanges.size());
        if (auto* info = makeGlassLabel(statsBuf, 0.36f, palette::kTextPrimary)) {
            info->setAnchorPoint({0.0f, 0.5f});
            info->setPosition({paneX, rowY});
            card->addChild(info, 3);
        }
        rowY -= 36.0f;
        auto* openBtn = makeGlassButton("Open Virtualized Timeline Editor", {paneW, 34.0f}, PillTone::Accent, [this]() {
            if (m_onOpenEditor) m_onOpenEditor();
        }, 0.40f);
        openBtn->setPosition({paneX + paneW * 0.5f, rowY});
        menu->addChild(openBtn);
    } else {
        addHeader("MOBILE ERGONOMICS & SAFETY");
        addChipRow("Quick Dock", {
            {cfg.dockVisible ? "Visible" : "Hidden", cfg.dockVisible ? PillTone::Accent : PillTone::Default, [this]() {
                auto c = BotRuntime::get().config(); c.dockVisible = !c.dockVisible; BotRuntime::get().applyConfig(c);
                if (m_onLayoutChanged) m_onLayoutChanged();
                rebuild();
            }},
            {"Left",  cfg.dockOnLeft ? PillTone::Accent : PillTone::Default, [this]() {
                auto c = BotRuntime::get().config(); c.dockOnLeft = true; BotRuntime::get().applyConfig(c);
                if (m_onLayoutChanged) m_onLayoutChanged();
                rebuild();
            }},
            {"Right", !cfg.dockOnLeft ? PillTone::Accent : PillTone::Default, [this]() {
                auto c = BotRuntime::get().config(); c.dockOnLeft = false; BotRuntime::get().applyConfig(c);
                if (m_onLayoutChanged) m_onLayoutChanged();
                rebuild();
            }},
        });

        addChipRow("Glass Opacity", {
            {"55%", std::fabs(cfg.uiOpacity - 0.55f) < 0.05f ? PillTone::Accent : PillTone::Default, [this]() {
                auto c = BotRuntime::get().config(); c.uiOpacity = 0.55f; BotRuntime::get().applyConfig(c);
                if (m_onLayoutChanged) m_onLayoutChanged();
                rebuild();
            }},
            {"72%", std::fabs(cfg.uiOpacity - 0.72f) < 0.05f ? PillTone::Accent : PillTone::Default, [this]() {
                auto c = BotRuntime::get().config(); c.uiOpacity = 0.72f; BotRuntime::get().applyConfig(c);
                if (m_onLayoutChanged) m_onLayoutChanged();
                rebuild();
            }},
            {"88%", std::fabs(cfg.uiOpacity - 0.88f) < 0.05f ? PillTone::Accent : PillTone::Default, [this]() {
                auto c = BotRuntime::get().config(); c.uiOpacity = 0.88f; BotRuntime::get().applyConfig(c);
                if (m_onLayoutChanged) m_onLayoutChanged();
                rebuild();
            }},
        });

        addChipRow("Auto-Safe Mode", {
            {cfg.forceSafeMode ? "LOCKED ON" : "Auto", cfg.forceSafeMode ? PillTone::Warn : PillTone::Accent, [this]() {
                auto c = BotRuntime::get().config(); c.forceSafeMode = !c.forceSafeMode; BotRuntime::get().applyConfig(c); rebuild();
            }},
        });
    }
}

} // namespace aether::ui
