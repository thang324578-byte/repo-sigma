// src/ui/glass_theme.cpp
// C++23 / Geode v6 / Touch-first native Glass UI theme & procedural widgets / GD 2.209 Android

#include "ui/glass_theme.hpp"

#include <cmath>
#include <vector>

using namespace geode::prelude;

namespace aether::ui {

namespace {
class CallbackProxy : public CCObject {
public:
    std::function<void()> fn;

    static CallbackProxy* create(std::function<void()> cb) {
        auto* p = new CallbackProxy();
        p->fn = std::move(cb);
        p->autorelease();
        return p;
    }

    void invoke(CCObject*) {
        if (fn) fn();
    }
};
} // namespace

float safeAreaMarginX() noexcept {
    return 16.0f;
}

CCDrawNode* makeRoundedPanel(
    CCSize size,
    float radius,
    ccColor4F fill,
    ccColor4F border,
    float borderWidth
) {
    auto* node = CCDrawNode::create();
    node->setContentSize(size);
    float r = std::min(radius, std::min(size.width, size.height) * 0.45f);
    constexpr int kSegs = 6;
    std::vector<CCPoint> pts;
    pts.reserve(static_cast<size_t>(kSegs + 1) * 4u);

    auto addArc = [&](float cx, float cy, float a0, float a1) {
        for (int i = 0; i <= kSegs; ++i) {
            float t = static_cast<float>(i) / static_cast<float>(kSegs);
            float a = a0 + (a1 - a0) * t;
            pts.push_back({cx + r * std::cos(a), cy + r * std::sin(a)});
        }
    };

    constexpr float kHalfPi = 1.57079632679f;
    constexpr float kPi     = 3.14159265359f;
    addArc(size.width - r, size.height - r, 0.0f, kHalfPi);
    addArc(r,              size.height - r, kHalfPi, kPi);
    addArc(r,              r,               kPi, kPi + kHalfPi);
    addArc(size.width - r, r,               kPi + kHalfPi, 2.0f * kPi);

    node->drawPolygon(pts.data(), static_cast<unsigned int>(pts.size()), fill, borderWidth, border);
    return node;
}

geode::Label* makeGlassLabel(const std::string& text, float scale, ccColor3B color) {
    auto* lbl = geode::Label::create(text, "chatFont.fnt");
    if (!lbl) return nullptr;
    lbl->setScale(scale);
    lbl->setColor(color);
    return lbl;
}

CCMenuItemSpriteExtra* makeGlassButton(
    const std::string& title,
    CCSize size,
    PillTone tone,
    std::function<void()> onTap,
    float fontScale
) {
    ccColor4F fill = palette::kBtnFill;
    ccColor4F border = palette::kGlassBorder;
    ccColor3B textCol = palette::kTextPrimary;

    switch (tone) {
        case PillTone::Accent:
            fill = palette::kCyanFill;
            border = palette::kCyanBorder;
            textCol = palette::kTextCyan;
            break;
        case PillTone::Warn:
            fill = palette::kWarnFill;
            border = palette::kWarnBorder;
            textCol = palette::kTextWarn;
            break;
        case PillTone::Danger:
            fill = palette::kDangerFill;
            border = palette::kDangerBorder;
            textCol = palette::kTextRose;
            break;
        case PillTone::Default:
            break;
    }

    auto* container = CCNode::create();
    container->setContentSize(size);
    auto* bg = makeRoundedPanel(size, 8.0f, fill, border, 1.0f);
    container->addChild(bg, 0);

    if (auto* lbl = makeGlassLabel(title, fontScale, textCol)) {
        lbl->setPosition(size * 0.5f);
        container->addChild(lbl, 1);
    }

    auto* proxy = CallbackProxy::create(std::move(onTap));
    auto* item = CCMenuItemSpriteExtra::create(container, proxy, menu_selector(CallbackProxy::invoke));
    item->setUserObject("aetherbot-cb"_spr, proxy);
    item->m_scaleMultiplier = 1.04f;
    return item;
}

} // namespace aether::ui
