// src/macro/macro_engine.cpp
// C++23 / portable core / Deterministic MacroEngine & Practice Fix state / AetherBot

#include "macro/macro_engine.hpp"

#include <algorithm>

namespace aether::macro {

void MacroEngine::loadMacro(MacroData data) {
    m_macro = std::move(data);
    m_actionCursor = 0;
    m_fixCursor = 0;
    m_tpsCursor = 0;
}

void MacroEngine::clearMacro() {
    m_macro = MacroData{};
    m_actionCursor = 0;
    m_fixCursor = 0;
    m_tpsCursor = 0;
}

void MacroEngine::onLevelReset() noexcept {
    m_actionCursor = 0;
    m_fixCursor = 0;
    m_tpsCursor = 0;
    m_checkpoints.clear();
    if (m_mode == BotMode::Recording) {
        m_macro.actions.clear();
        m_macro.fixes.clear();
        m_macro.tpsChanges.clear();
        m_macro.metadata.totalTicks = 0;
    }
}

void MacroEngine::seekCursorsToTick(uint64_t tick) noexcept {
    auto actIt = std::lower_bound(m_macro.actions.begin(), m_macro.actions.end(), tick,
                                  [](const InputAction& a, uint64_t t) { return a.tick < t; });
    m_actionCursor = static_cast<size_t>(actIt - m_macro.actions.begin());

    auto fixIt = std::lower_bound(m_macro.fixes.begin(), m_macro.fixes.end(), tick,
                                  [](const PhysicsFix& f, uint64_t t) { return f.tick < t; });
    m_fixCursor = static_cast<size_t>(fixIt - m_macro.fixes.begin());

    auto tpsIt = std::lower_bound(m_macro.tpsChanges.begin(), m_macro.tpsChanges.end(), tick,
                                  [](const TPSChangeEvent& e, uint64_t t) { return e.tick < t; });
    m_tpsCursor = static_cast<size_t>(tpsIt - m_macro.tpsChanges.begin());
}

void MacroEngine::truncateAfterTick(uint64_t tick) {
    auto cutActions = std::upper_bound(m_macro.actions.begin(), m_macro.actions.end(), tick,
                                       [](uint64_t t, const InputAction& a) { return t < a.tick; });
    m_macro.actions.erase(cutActions, m_macro.actions.end());

    auto cutFixes = std::upper_bound(m_macro.fixes.begin(), m_macro.fixes.end(), tick,
                                     [](uint64_t t, const PhysicsFix& f) { return t < f.tick; });
    m_macro.fixes.erase(cutFixes, m_macro.fixes.end());

    auto cutTps = std::upper_bound(m_macro.tpsChanges.begin(), m_macro.tpsChanges.end(), tick,
                                   [](uint64_t t, const TPSChangeEvent& e) { return t < e.tick; });
    m_macro.tpsChanges.erase(cutTps, m_macro.tpsChanges.end());

    m_macro.metadata.totalTicks = tick;
    seekCursorsToTick(tick);
}

void MacroEngine::recordInput(uint64_t tick, uint32_t subOffset, uint8_t player, PlayerButton button, bool down) {
    if (m_mode != BotMode::Recording) return;
    InputAction act{tick, subOffset, static_cast<uint8_t>(player & 1u), button, down};
    if (m_macro.actions.empty() || m_macro.actions.back().tick <= tick) {
        m_macro.actions.push_back(act);
    } else {
        auto it = std::upper_bound(m_macro.actions.begin(), m_macro.actions.end(), tick,
                                   [](uint64_t t, const InputAction& a) { return t < a.tick; });
        m_macro.actions.insert(it, act);
    }
    if (tick > m_macro.metadata.totalTicks) m_macro.metadata.totalTicks = tick;
}

void MacroEngine::recordPhysicsFix(const PhysicsFix& fix) {
    if (m_mode != BotMode::Recording) return;
    if (!m_macro.fixes.empty() && m_macro.fixes.back().tick == fix.tick) {
        m_macro.fixes.back() = fix;
        return;
    }
    if (m_macro.fixes.empty() || m_macro.fixes.back().tick < fix.tick) {
        m_macro.fixes.push_back(fix);
    } else {
        auto it = std::upper_bound(m_macro.fixes.begin(), m_macro.fixes.end(), fix.tick,
                                   [](uint64_t t, const PhysicsFix& f) { return t < f.tick; });
        m_macro.fixes.insert(it, fix);
    }
}

void MacroEngine::recordTPSChange(const TPSChangeEvent& ev) {
    if (m_mode != BotMode::Recording) return;
    if (!m_macro.tpsChanges.empty() && m_macro.tpsChanges.back().tick == ev.tick) {
        m_macro.tpsChanges.back() = ev;
        return;
    }
    if (m_macro.tpsChanges.empty() || m_macro.tpsChanges.back().tick < ev.tick) {
        m_macro.tpsChanges.push_back(ev);
    } else {
        auto it = std::upper_bound(m_macro.tpsChanges.begin(), m_macro.tpsChanges.end(), ev.tick,
                                   [](uint64_t t, const TPSChangeEvent& e) { return t < e.tick; });
        m_macro.tpsChanges.insert(it, ev);
    }
}

void MacroEngine::addBookmark(uint64_t tick, std::string label) {
    m_macro.bookmarks.push_back(Bookmark{tick, std::move(label)});
}

std::vector<InputAction> MacroEngine::collectPlaybackActionsForTick(uint64_t tick) {
    std::vector<InputAction> out;
    if (m_mode != BotMode::Playing) return out;
    while (m_actionCursor < m_macro.actions.size() && m_macro.actions[m_actionCursor].tick < tick) {
        ++m_actionCursor;
    }
    while (m_actionCursor < m_macro.actions.size() && m_macro.actions[m_actionCursor].tick == tick) {
        out.push_back(m_macro.actions[m_actionCursor]);
        ++m_actionCursor;
    }
    return out;
}

std::optional<PhysicsFix> MacroEngine::findPhysicsFixForTick(uint64_t tick, FrameFixMode mode, bool tickHadInput) {
    if (m_mode != BotMode::Playing || mode == FrameFixMode::Off) return std::nullopt;
    while (m_fixCursor < m_macro.fixes.size() && m_macro.fixes[m_fixCursor].tick < tick) {
        ++m_fixCursor;
    }
    if (m_fixCursor < m_macro.fixes.size() && m_macro.fixes[m_fixCursor].tick == tick) {
        const auto& fx = m_macro.fixes[m_fixCursor];
        ++m_fixCursor;
        if (mode == FrameFixMode::EveryFix || (mode == FrameFixMode::OnInput && tickHadInput)) {
            return fx;
        }
    }
    return std::nullopt;
}

std::optional<TPSChangeEvent> MacroEngine::findTPSChangeForTick(uint64_t tick) {
    if (m_mode != BotMode::Playing) return std::nullopt;
    while (m_tpsCursor < m_macro.tpsChanges.size() && m_macro.tpsChanges[m_tpsCursor].tick < tick) {
        ++m_tpsCursor;
    }
    if (m_tpsCursor < m_macro.tpsChanges.size() && m_macro.tpsChanges[m_tpsCursor].tick == tick) {
        const auto& ev = m_macro.tpsChanges[m_tpsCursor];
        ++m_tpsCursor;
        return ev;
    }
    return std::nullopt;
}

void MacroEngine::onCheckpointCreated(uintptr_t cpKey, const ExtendedCheckpointState& state) {
    m_checkpoints[cpKey] = state;
}

void MacroEngine::onCheckpointRemoved(uintptr_t cpKey) {
    m_checkpoints.erase(cpKey);
}

void MacroEngine::clearCheckpoints() noexcept {
    m_checkpoints.clear();
}

CheckpointRestoreResult MacroEngine::onCheckpointLoaded(uintptr_t cpKey, uint8_t currentPhysicalHeldMask) {
    CheckpointRestoreResult res{};
    auto it = m_checkpoints.find(cpKey);
    if (it == m_checkpoints.end()) {
        return res;
    }
    res.found = true;
    res.state = it->second;

    if (m_mode == BotMode::Recording) {
        truncateAfterTick(res.state.tick);

        // Reconcile mismatch between saved held state at checkpoint and current physical finger state
        constexpr PlayerButton kButtons[3] = {PlayerButton::Jump, PlayerButton::Left, PlayerButton::Right};
        for (uint8_t player = 0; player < 2; ++player) {
            for (PlayerButton btn : kButtons) {
                uint8_t bit = held_mask::bitFor(player, btn);
                bool wasHeldAtCp = (res.state.heldMask & bit) != 0u;
                bool nowHeld = (currentPhysicalHeldMask & bit) != 0u;
                if (wasHeldAtCp != nowHeld) {
                    InputAction edge{res.state.tick, 0u, player, btn, nowHeld};
                    res.reconcileActions.push_back(edge);
                    recordInput(edge.tick, edge.subOffset, edge.player, edge.button, edge.down);
                }
            }
        }
    } else if (m_mode == BotMode::Playing) {
        seekCursorsToTick(res.state.tick);
    }

    return res;
}

std::vector<std::pair<uintptr_t, uint64_t>> MacroEngine::listCheckpoints() const {
    std::vector<std::pair<uintptr_t, uint64_t>> out;
    out.reserve(m_checkpoints.size());
    for (const auto& [k, v] : m_checkpoints) {
        out.emplace_back(k, v.tick);
    }
    std::sort(out.begin(), out.end(), [](const auto& a, const auto& b) { return a.second < b.second; });
    return out;
}

std::optional<ExtendedCheckpointState> MacroEngine::getCheckpointState(uintptr_t cpKey) const {
    auto it = m_checkpoints.find(cpKey);
    if (it == m_checkpoints.end()) return std::nullopt;
    return it->second;
}

} // namespace aether::macro
