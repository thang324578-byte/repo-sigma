// src/ui/glass_theme.hpp
// C++23 / Geode v6 / Touch-first native Glass UI theme & procedural widgets / GD 2.209 Android

#pragma once

#include <Geode/Geode.hpp>
#include <Geode/ui/Label.hpp>
#include <functional>
#include <string>

namespace aether::ui {

namespace palette {
    constexpr cocos2d::ccColor4F kGlassBg      = {0.043f, 0.063f, 0.110f, 0.72f};
    constexpr cocos2d::ccColor4F kGlassBgDeep  = {0.024f, 0.039f, 0.075f, 0.84f};
    constexpr cocos2d::ccColor4F kGlassBorder  = {1.000f, 1.000f, 1.000f, 0.16f};
    constexpr cocos2d::ccColor4F kCyanFill     = {0.220f, 0.741f, 0.973f, 0.24f};
    constexpr cocos2d::ccColor4F kCyanBorder   = {0.220f, 0.741f, 0.973f, 0.90f};
    constexpr cocos2d::ccColor4F kWarnFill     = {0.961f, 0.620f, 0.043f, 0.24f};
    constexpr cocos2d::ccColor4F kWarnBorder   = {0.961f, 0.620f, 0.043f, 0.90f};
    constexpr cocos2d::ccColor4F kDangerFill   = {0.957f, 0.247f, 0.369f, 0.24f};
    constexpr cocos2d::ccColor4F kDangerBorder = {0.957f, 0.247f, 0.369f, 0.90f};
    constexpr cocos2d::ccColor4F kBtnFill      = {1.000f, 1.000f, 1.000f, 0.06f};

    constexpr cocos2d::ccColor3B kTextPrimary  = {226, 232, 240};
    constexpr cocos2d::ccColor3B kTextMuted    = {148, 163, 184};
    constexpr cocos2d::ccColor3B kTextCyan     = {125, 211, 252};
    constexpr cocos2d::ccColor3B kTextWarn     = {252, 211, 77};
    constexpr cocos2d::ccColor3B kTextSafe     = {52, 211, 153};
    constexpr cocos2d::ccColor3B kTextRose     = {251, 113, 133};
} // namespace palette

enum class PillTone : uint8_t {
    Default = 0,
    Accent = 1,
    Warn = 2,
    Danger = 3,
};

float safeAreaMarginX() noexcept;

cocos2d::CCDrawNode* makeRoundedPanel(
    cocos2d::CCSize size,
    float radius,
    cocos2d::ccColor4F fill,
    cocos2d::ccColor4F border,
    float borderWidth = 1.0f
);

geode::Label* makeGlassLabel(
    const std::string& text,
    float scale = 0.42f,
    cocos2d::ccColor3B color = palette::kTextPrimary
);

CCMenuItemSpriteExtra* makeGlassButton(
    const std::string& title,
    cocos2d::CCSize size,
    PillTone tone,
    std::function<void()> onTap,
    float fontScale = 0.38f
);

} // namespace aether::ui
