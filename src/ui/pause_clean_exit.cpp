// src/ui/pause_clean_exit.cpp
// C++23 / Geode v6 / AetherOverlayLayer root, passive status pill, 3-finger & PauseLayer Clean Mode recovery / GD 2.209 Android

#include "state/bot_runtime.hpp"
#include "ui/control_hub.hpp"
#include "ui/floating_pill.hpp"
#include "ui/glass_theme.hpp"
#include "ui/macro_editor_drawer.hpp"
#include "ui/quick_dock.hpp"

#include <Geode/modify/PauseLayer.hpp>
#include <cstdio>

using namespace geode::prelude;

namespace aether::ui {

namespace {
constexpr int kOverlayZOrder = 4000;

class AetherOverlayLayer : public CCLayer {
public:
    static AetherOverlayLayer* create() {
        auto* ret = new AetherOverlayLayer();
        if (ret && ret->init()) {
            ret->autorelease();
            return ret;
        }
        CC_SAFE_DELETE(ret);
        return nullptr;
    }

    bool init() override {
        if (!CCLayer::init()) return false;
        this->setID("aetherbot-overlay"_spr);
        this->setTouchEnabled(true);
        this->setTouchMode(kCCTouchesAllAtOnce);

        auto win = CCDirector::sharedDirector()->getWinSize();

        // Top-left passive tap-through status pill
        m_statusBg = makeRoundedPanel({240.0f, 22.0f}, 11.0f, palette::kGlassBg, palette::kGlassBorder, 1.0f);
        m_statusBg->setPosition({safeAreaMarginX(), win.height - 30.0f});
        this->addChild(m_statusBg, 1);

        m_statusLabel = makeGlassLabel("IDLE | T:0 | 240Hz", 0.34f, palette::kTextPrimary);
        if (m_statusLabel) {
            m_statusLabel->setAnchorPoint({0.0f, 0.5f});
            m_statusLabel->setPosition({safeAreaMarginX() + 10.0f, win.height - 19.0f});
            this->addChild(m_statusLabel, 2);
        }

        m_dock = QuickDock::create();
        this->addChild(m_dock, 5);

        m_pill = FloatingPill::create(
            [this]() { toggleControlHub(); },
            [this]() { toggleShowcaseCleanMode(); }
        );
        this->addChild(m_pill, 10);

        syncVisibility();
        this->scheduleUpdate();
        return true;
    }

    void update(float) override {
        auto& rt = BotRuntime::get();
        const auto& cfg = rt.config();
        bool clean = cfg.showcaseCleanMode;

        if (m_statusBg) m_statusBg->setVisible(!clean);
        if (m_statusLabel) m_statusLabel->setVisible(!clean);
        if (m_pill) m_pill->setVisible(!clean);
        if (m_dock) {
            m_dock->setVisible(!clean && cfg.dockVisible);
            if (!clean && cfg.dockVisible) m_dock->refreshLabels();
        }

        if (!clean && m_statusLabel) {
            const char* modeTxt = rt.isSteppingPaused() ? "STEP"
                : (rt.macroEngine().mode() == macro::BotMode::Recording ? "REC"
                : (rt.macroEngine().mode() == macro::BotMode::Playing ? "PLAY" : "IDLE"));

            char buf[128];
            if (rt.clock().mode() == TPSMode::InputPrecision) {
                std::string hzLbl = formatFrequencyLabel(240.0 * static_cast<double>(rt.clock().subTickDivisor()));
                std::snprintf(buf, sizeof(buf), "%s | T:%llu | 240+%s | %s",
                              modeTxt,
                              static_cast<unsigned long long>(rt.clock().currentTick()),
                              hzLbl.c_str(),
                              rt.safeMode().isActive() ? "SAFE" : "OK");
            } else {
                std::string tpsLbl = formatFrequencyLabel(rt.clock().effectiveTPS());
                const char* accelTxt = (rt.clock().accelMode() == HighTPSAccelMode::TurboPlayerSubstep) ? "Turbo"
                                     : (rt.clock().accelMode() == HighTPSAccelMode::StrictFullTick) ? "Strict" : "Decim";
                std::snprintf(buf, sizeof(buf), "%s | T:%llu | %s %s%s | %s",
                              modeTxt,
                              static_cast<unsigned long long>(rt.clock().currentTick()),
                              tpsLbl.c_str(),
                              accelTxt,
                              rt.isCpuThrottled() ? "*" : "",
                              rt.safeMode().isActive() ? "SAFE" : "OK");
            }
            m_statusLabel->setString(buf);
            m_statusLabel->setColor(rt.isCpuThrottled() ? palette::kTextWarn : palette::kTextPrimary);
        }
    }

    // 3-finger tap recovery when Showcase Clean Mode hides all controls on Android
    void ccTouchesBegan(CCSet* touches, CCEvent*) override {
        if (!touches) return;
        m_activeTouches += static_cast<int>(touches->count());
        if (m_activeTouches >= 3 && BotRuntime::get().config().showcaseCleanMode) {
            auto c = BotRuntime::get().config();
            c.showcaseCleanMode = false;
            BotRuntime::get().applyConfig(c);
            syncVisibility();
        }
    }

    void ccTouchesEnded(CCSet* touches, CCEvent*) override {
        if (!touches) return;
        m_activeTouches = std::max(0, m_activeTouches - static_cast<int>(touches->count()));
    }

    void ccTouchesCancelled(CCSet* touches, CCEvent* e) override {
        ccTouchesEnded(touches, e);
    }

    void syncVisibility() {
        const auto& cfg = BotRuntime::get().config();
        bool clean = cfg.showcaseCleanMode;
        if (m_statusBg) m_statusBg->setVisible(!clean);
        if (m_statusLabel) m_statusLabel->setVisible(!clean);
        if (m_pill) m_pill->setVisible(!clean);
        if (m_dock) {
            m_dock->setVisible(!clean && cfg.dockVisible);
            m_dock->rebuildLayout();
        }
        if (clean) {
            closeHub();
            closeEditor();
        }
    }

private:
    void toggleShowcaseCleanMode() {
        auto c = BotRuntime::get().config();
        c.showcaseCleanMode = !c.showcaseCleanMode;
        BotRuntime::get().applyConfig(c);
        syncVisibility();
    }

    void toggleControlHub() {
        if (m_hub) {
            closeHub();
        } else {
            closeEditor();
            m_hub = ControlHub::create(
                [this]() { closeHub(); },
                [this]() { closeHub(); openEditor(); },
                [this]() { syncVisibility(); }
            );
            this->addChild(m_hub, 20);
        }
    }

    void closeHub() {
        if (m_hub) {
            m_hub->removeFromParent();
            m_hub = nullptr;
        }
    }

    void openEditor() {
        closeEditor();
        m_editor = MacroEditorDrawer::create([this]() { closeEditor(); });
        this->addChild(m_editor, 25);
    }

    void closeEditor() {
        if (m_editor) {
            m_editor->removeFromParent();
            m_editor = nullptr;
        }
    }

    CCDrawNode*        m_statusBg = nullptr;
    geode::Label*      m_statusLabel = nullptr;
    FloatingPill*      m_pill = nullptr;
    QuickDock*         m_dock = nullptr;
    ControlHub*        m_hub = nullptr;
    MacroEditorDrawer* m_editor = nullptr;
    int                m_activeTouches = 0;
};

AetherOverlayLayer* g_activeOverlay = nullptr;
} // namespace

void detachOverlayFromPlayLayer(PlayLayer*) {
    if (g_activeOverlay) {
        g_activeOverlay->removeFromParent();
        g_activeOverlay = nullptr;
    }
}

void attachOverlayToPlayLayer(PlayLayer* playLayer) {
    detachOverlayFromPlayLayer(playLayer);
    if (!playLayer) return;
    g_activeOverlay = AetherOverlayLayer::create();
    if (g_activeOverlay) {
        playLayer->addChild(g_activeOverlay, kOverlayZOrder);
    }
}

} // namespace aether::ui

// Foolproof Android Showcase Clean Mode recovery chip inside native PauseLayer
class $modify(AetherPauseCleanExit, PauseLayer) {
    void customSetup() {
        PauseLayer::customSetup();
        auto& rt = aether::BotRuntime::get();
        if (!rt.config().showcaseCleanMode) return;

        auto win = CCDirector::sharedDirector()->getWinSize();
        auto* menu = CCMenu::create();
        menu->setPosition({0.0f, 0.0f});
        menu->setID("aetherbot-clean-exit-menu"_spr);

        auto* exitChip = aether::ui::makeGlassButton(
            "Exit AetherBot Clean Mode",
            {180.0f, 30.0f},
            aether::ui::PillTone::Accent,
            [menu]() {
                auto c = aether::BotRuntime::get().config();
                c.showcaseCleanMode = false;
                aether::BotRuntime::get().applyConfig(c);
                aether::BotRuntime::get().saveConfigToDisk();
                menu->removeFromParent();
            },
            0.38f
        );
        exitChip->setPosition({win.width * 0.5f, 30.0f});
        menu->addChild(exitChip);
        this->addChild(menu, 100);
    }
};
