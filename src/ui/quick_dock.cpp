// src/ui/quick_dock.cpp
// C++23 / Geode v6 / Edge Quick Frame-Step & Multi-Scale Stride Dock / GD 2.209 Android

#include "ui/quick_dock.hpp"
#include "state/bot_runtime.hpp"
#include "ui/glass_theme.hpp"
#include "ui/touch_blocker.hpp"

#include <cstdio>

using namespace geode::prelude;

namespace aether::ui {

QuickDock* QuickDock::create() {
    auto* ret = new QuickDock();
    if (ret && ret->init()) {
        ret->autorelease();
        return ret;
    }
    CC_SAFE_DELETE(ret);
    return nullptr;
}

const char* QuickDock::strideShortLabel(StepStrideKind kind) noexcept {
    switch (kind) {
        case StepStrideKind::OneTick:       return "1T";
        case StepStrideKind::TenTicks:      return "10T";
        case StepStrideKind::HundredTicks:  return "100T";
        case StepStrideKind::ThousandTicks: return "1kT";
        case StepStrideKind::OneFrame240:   return "1/240";
    }
    return "1T";
}

bool QuickDock::init() {
    if (!CCLayer::init()) return false;
    rebuildLayout();
    return true;
}

void QuickDock::rebuildLayout() {
    this->removeAllChildren();
    m_panel = nullptr;
    m_menu = nullptr;

    auto& rt = BotRuntime::get();
    const auto& cfg = rt.config();
    auto* pl = rt.activePlayLayer();
    bool isDual = pl && pl->m_levelSettings && pl->m_levelSettings->m_twoPlayerMode;
    bool isPlat = pl && pl->m_levelSettings && pl->m_levelSettings->m_platformerMode;

    m_lastDualState = isDual;
    m_lastPlatformerState = isPlat;
    m_lastDockLeft = cfg.dockOnLeft;

    struct BtnSpec {
        std::string label;
        PillTone tone;
        std::function<void()> cb;
    };

    std::vector<BtnSpec> specs;
    specs.push_back({
        rt.isSteppingPaused() ? "RUN" : "STEP",
        rt.isSteppingPaused() ? PillTone::Warn : PillTone::Default,
        [this]() {
            BotRuntime::get().toggleSteppingPaused();
            rebuildLayout();
        }
    });
    specs.push_back({
        "-STEP",
        PillTone::Default,
        []() { BotRuntime::get().requestStepBackward(); }
    });
    specs.push_back({
        "+STEP",
        PillTone::Accent,
        []() { BotRuntime::get().requestStepForward(); }
    });
    specs.push_back({
        strideShortLabel(cfg.stepStride),
        PillTone::Default,
        [this]() {
            auto& runtime = BotRuntime::get();
            auto nextCfg = runtime.config();
            uint8_t nextKind = (static_cast<uint8_t>(nextCfg.stepStride) + 1u) % 5u;
            nextCfg.stepStride = static_cast<StepStrideKind>(nextKind);
            runtime.applyConfig(nextCfg);
            rebuildLayout();
        }
    });

    if (isPlat) {
        specs.push_back({
            "<",
            rt.isButtonLatched(0, PlayerButton::Left) ? PillTone::Accent : PillTone::Default,
            [this]() {
                BotRuntime::get().toggleLatch(0, PlayerButton::Left);
                rebuildLayout();
            }
        });
        specs.push_back({
            ">",
            rt.isButtonLatched(0, PlayerButton::Right) ? PillTone::Accent : PillTone::Default,
            [this]() {
                BotRuntime::get().toggleLatch(0, PlayerButton::Right);
                rebuildLayout();
            }
        });
        specs.push_back({
            "^",
            rt.isButtonLatched(0, PlayerButton::Jump) ? PillTone::Accent : PillTone::Default,
            [this]() {
                BotRuntime::get().toggleLatch(0, PlayerButton::Jump);
                rebuildLayout();
            }
        });
    } else {
        specs.push_back({
            "P1 HLD",
            rt.isButtonLatched(0, PlayerButton::Jump) ? PillTone::Accent : PillTone::Default,
            [this]() {
                BotRuntime::get().toggleLatch(0, PlayerButton::Jump);
                rebuildLayout();
            }
        });
        if (isDual) {
            specs.push_back({
                "P2 HLD",
                rt.isButtonLatched(1, PlayerButton::Jump) ? PillTone::Accent : PillTone::Default,
                [this]() {
                    BotRuntime::get().toggleLatch(1, PlayerButton::Jump);
                    rebuildLayout();
                }
            });
        }
    }

    specs.push_back({
        "CP",
        PillTone::Default,
        []() {
            auto& runtime = BotRuntime::get();
            if (auto* activePl = runtime.activePlayLayer()) {
                if (activePl->m_isPracticeMode) {
                    activePl->markCheckpoint();
                }
            }
            runtime.macroEngine().addBookmark(runtime.clock().currentTick(), "CP");
        }
    });

    char spdBuf[16];
    std::snprintf(spdBuf, sizeof(spdBuf), "%.2gx", cfg.speedhack);
    specs.push_back({
        spdBuf,
        (std::fabs(cfg.speedhack - 1.0) > 1e-3) ? PillTone::Warn : PillTone::Default,
        [this]() {
            static constexpr double kPresets[4] = {1.0, 0.5, 0.25, 0.1};
            auto& runtime = BotRuntime::get();
            auto nextCfg = runtime.config();
            int nextIdx = 1;
            for (int i = 0; i < 4; ++i) {
                if (std::fabs(nextCfg.speedhack - kPresets[i]) < 0.02) {
                    nextIdx = (i + 1) % 4;
                    break;
                }
            }
            nextCfg.speedhack = kPresets[nextIdx];
            runtime.applyConfig(nextCfg);
            rebuildLayout();
        }
    });

    constexpr float kDockW = 58.0f;
    constexpr float kPad = 5.0f;
    constexpr float kGap = 4.0f;
    float winH = CCDirector::sharedDirector()->getWinSize().height;
    float maxDockH = winH - 76.0f;
    float btnH = std::min(44.0f, std::max(26.0f, (maxDockH - kPad * 2.0f - kGap * (specs.size() - 1)) / specs.size()));
    float dockH = kPad * 2.0f + btnH * specs.size() + kGap * (specs.size() - 1);

    auto win = CCDirector::sharedDirector()->getWinSize();
    float dockX = cfg.dockOnLeft
        ? safeAreaMarginX()
        : (win.width - safeAreaMarginX() - kDockW);
    float dockY = (win.height - dockH) * 0.5f - 16.0f;

    ccColor4F glassFill = palette::kGlassBg;
    glassFill.a = cfg.uiOpacity;

    m_panel = CCNode::create();
    m_panel->setContentSize({kDockW, dockH});
    m_panel->setPosition({dockX, dockY});
    m_panel->addChild(makeRoundedPanel({kDockW, dockH}, 12.0f, glassFill, palette::kGlassBorder, 1.0f), 0);

    // High-priority touch blocker claims touches inside the dock so clicks never trigger jumps
    auto* blocker = TouchBlockerLayer::create(false);
    blocker->setBoundNode(m_panel);
    this->addChild(blocker, 0);

    m_menu = CCMenu::create();
    m_menu->setPosition({0.0f, 0.0f});
    m_menu->setTouchPriority(TouchBlockerLayer::kTouchPriority - 5);
    m_panel->addChild(m_menu, 1);

    float curY = dockH - kPad - btnH * 0.5f;
    for (auto& sp : specs) {
        auto* btn = makeGlassButton(sp.label, {kDockW - kPad * 2.0f, btnH}, sp.tone, std::move(sp.cb), 0.34f);
        btn->setPosition({kDockW * 0.5f, curY});
        m_menu->addChild(btn);
        curY -= (btnH + kGap);
    }

    this->addChild(m_panel, 1);
}

void QuickDock::refreshLabels() {
    auto& rt = BotRuntime::get();
    auto* pl = rt.activePlayLayer();
    bool isDual = pl && pl->m_levelSettings && pl->m_levelSettings->m_twoPlayerMode;
    bool isPlat = pl && pl->m_levelSettings && pl->m_levelSettings->m_platformerMode;
    if (isDual != m_lastDualState || isPlat != m_lastPlatformerState || rt.config().dockOnLeft != m_lastDockLeft) {
        rebuildLayout();
    }
}

} // namespace aether::ui
