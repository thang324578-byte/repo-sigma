// src/main.cpp
// C++23 / Geode v6 / AetherBot entry point & settings listener / GD 2.209 Android

#include "state/bot_runtime.hpp"

#include <Geode/Geode.hpp>

using namespace geode::prelude;

$on_mod(Loaded) {
    aether::BotRuntime::get().initialize();

    listenForSettingChanges<bool>("force-safe-mode", [](bool enabled) {
        auto& rt = aether::BotRuntime::get();
        auto cfg = rt.config();
        cfg.forceSafeMode = enabled;
        rt.applyConfig(cfg);
        rt.saveConfigToDisk();
    });

    log::info("AetherBot v1.0.0 loaded (Geode v6 / GD 2.209 Android)");
}
