// src/ui/editor_viewmodel.cpp
// C++23 / portable core / Virtualized Mobile Macro Editor ViewModel / AetherBot

#include "ui/editor_viewmodel.hpp"

#include <algorithm>
#include <climits>

namespace aether::ui {

void EditorViewModel::bind(aether::MacroData* macro) {
    m_macro = macro;
    m_dirty = true;
    m_selectedFilteredRow.reset();
    m_undoStack.clear();
    m_redoStack.clear();
}

void EditorViewModel::setFilter(EditorFilter filter) {
    if (m_filter != filter) {
        m_filter = filter;
        m_dirty = true;
        m_selectedFilteredRow.reset();
    }
}

void EditorViewModel::rebuildIndexIfNeeded() const {
    if (!m_dirty) return;
    m_filteredIndices.clear();
    m_dirty = false;
    if (!m_macro) return;

    if (m_filter == EditorFilter::Bookmarks) {
        m_filteredIndices.reserve(m_macro->bookmarks.size());
        for (size_t i = 0; i < m_macro->bookmarks.size(); ++i) {
            m_filteredIndices.push_back(i);
        }
        return;
    }

    m_filteredIndices.reserve(m_macro->actions.size());
    for (size_t i = 0; i < m_macro->actions.size(); ++i) {
        const auto& a = m_macro->actions[i];
        if (m_filter == EditorFilter::All ||
            (m_filter == EditorFilter::P1Only && a.player == 0) ||
            (m_filter == EditorFilter::P2Only && a.player == 1)) {
            m_filteredIndices.push_back(i);
        }
    }
}

size_t EditorViewModel::totalFilteredRows() const {
    rebuildIndexIfNeeded();
    return m_filteredIndices.size();
}

std::vector<VisibleRow> EditorViewModel::sliceVisibleRows(size_t firstRow, size_t maxRows) const {
    rebuildIndexIfNeeded();
    std::vector<VisibleRow> rows;
    if (!m_macro || firstRow >= m_filteredIndices.size() || maxRows == 0) return rows;

    size_t end = std::min(m_filteredIndices.size(), firstRow + maxRows);
    rows.reserve(end - firstRow);

    double tps = (m_macro->metadata.initialTPS >= 60.0) ? m_macro->metadata.initialTPS : 240.0;
    double baseHz = (m_macro->metadata.initialTpsMode == TPSMode::InputPrecision) ? 240.0 : tps;

    for (size_t r = firstRow; r < end; ++r) {
        size_t srcIdx = m_filteredIndices[r];
        bool isSel = m_selectedFilteredRow.has_value() && (*m_selectedFilteredRow == r);

        if (m_filter == EditorFilter::Bookmarks) {
            const auto& bm = m_macro->bookmarks[srcIdx];
            rows.push_back(VisibleRow{
                .sourceIndex = srcIdx,
                .tick = bm.tick,
                .timeSec = static_cast<double>(bm.tick) / baseHz,
                .player = 0,
                .button = PlayerButton::Jump,
                .down = false,
                .isBookmark = true,
                .selected = isSel,
                .label = bm.label,
            });
        } else {
            const auto& act = m_macro->actions[srcIdx];
            rows.push_back(VisibleRow{
                .sourceIndex = srcIdx,
                .tick = act.tick,
                .timeSec = static_cast<double>(act.tick) / baseHz,
                .player = act.player,
                .button = act.button,
                .down = act.down,
                .isBookmark = false,
                .selected = isSel,
                .label = {},
            });
        }
    }
    return rows;
}

void EditorViewModel::selectRow(size_t filteredRow) {
    rebuildIndexIfNeeded();
    if (filteredRow < m_filteredIndices.size()) {
        m_selectedFilteredRow = filteredRow;
    } else {
        m_selectedFilteredRow.reset();
    }
}

std::optional<uint64_t> EditorViewModel::selectedTick() const {
    rebuildIndexIfNeeded();
    if (!m_macro || !m_selectedFilteredRow || *m_selectedFilteredRow >= m_filteredIndices.size()) {
        return std::nullopt;
    }
    size_t srcIdx = m_filteredIndices[*m_selectedFilteredRow];
    if (m_filter == EditorFilter::Bookmarks) return m_macro->bookmarks[srcIdx].tick;
    return m_macro->actions[srcIdx].tick;
}

uint64_t EditorViewModel::saturatingAddTick(uint64_t tick, int64_t delta) noexcept {
    if (delta >= 0) {
        uint64_t d = static_cast<uint64_t>(delta);
        return (tick > UINT64_MAX - d) ? UINT64_MAX : (tick + d);
    }
    uint64_t mag = (delta == INT64_MIN)
        ? (static_cast<uint64_t>(1) << 63)
        : static_cast<uint64_t>(-delta);
    return (mag >= tick) ? 0ull : (tick - mag);
}

void EditorViewModel::pushUndoSnapshot() {
    if (!m_macro) return;
    m_undoStack.push_back(m_macro->actions);
    if (m_undoStack.size() > kMaxUndoDepth) {
        m_undoStack.pop_front();
    }
    m_redoStack.clear();
}

void EditorViewModel::sortActionsStably() {
    if (!m_macro) return;
    std::stable_sort(m_macro->actions.begin(), m_macro->actions.end(),
                     [](const InputAction& a, const InputAction& b) {
                         if (a.tick != b.tick) return a.tick < b.tick;
                         return a.subOffset < b.subOffset;
                     });
    if (!m_macro->actions.empty()) {
        m_macro->metadata.totalTicks = std::max(m_macro->metadata.totalTicks, m_macro->actions.back().tick);
    }
}

bool EditorViewModel::nudgeSelected(int64_t deltaTicks) {
    rebuildIndexIfNeeded();
    if (!m_macro || m_filter == EditorFilter::Bookmarks ||
        !m_selectedFilteredRow || *m_selectedFilteredRow >= m_filteredIndices.size()) {
        return false;
    }
    size_t srcIdx = m_filteredIndices[*m_selectedFilteredRow];
    pushUndoSnapshot();
    m_macro->actions[srcIdx].tick = saturatingAddTick(m_macro->actions[srcIdx].tick, deltaTicks);
    sortActionsStably();
    m_dirty = true;
    return true;
}

bool EditorViewModel::flipSelectedDown() {
    rebuildIndexIfNeeded();
    if (!m_macro || m_filter == EditorFilter::Bookmarks ||
        !m_selectedFilteredRow || *m_selectedFilteredRow >= m_filteredIndices.size()) {
        return false;
    }
    size_t srcIdx = m_filteredIndices[*m_selectedFilteredRow];
    pushUndoSnapshot();
    m_macro->actions[srcIdx].down = !m_macro->actions[srcIdx].down;
    m_dirty = true;
    return true;
}

void EditorViewModel::insertAction(uint64_t tick, uint8_t player, PlayerButton button, bool down) {
    if (!m_macro) return;
    pushUndoSnapshot();
    m_macro->actions.push_back(InputAction{tick, 0u, static_cast<uint8_t>(player & 1u), button, down});
    sortActionsStably();
    m_dirty = true;
}

bool EditorViewModel::deleteSelected() {
    rebuildIndexIfNeeded();
    if (!m_macro || m_filter == EditorFilter::Bookmarks ||
        !m_selectedFilteredRow || *m_selectedFilteredRow >= m_filteredIndices.size()) {
        return false;
    }
    size_t srcIdx = m_filteredIndices[*m_selectedFilteredRow];
    pushUndoSnapshot();
    m_macro->actions.erase(m_macro->actions.begin() + static_cast<std::ptrdiff_t>(srcIdx));
    m_dirty = true;
    m_selectedFilteredRow.reset();
    return true;
}

size_t EditorViewModel::shiftTailFromTick(uint64_t fromTick, int64_t deltaTicks) {
    if (!m_macro || deltaTicks == 0) return 0;
    size_t affected = 0;
    for (const auto& a : m_macro->actions) {
        if (a.tick >= fromTick) ++affected;
    }
    if (affected == 0) return 0;

    pushUndoSnapshot();
    for (auto& a : m_macro->actions) {
        if (a.tick >= fromTick) {
            a.tick = saturatingAddTick(a.tick, deltaTicks);
        }
    }
    sortActionsStably();
    m_dirty = true;
    return affected;
}

bool EditorViewModel::undo() {
    if (!m_macro || m_undoStack.empty()) return false;
    m_redoStack.push_back(std::move(m_macro->actions));
    m_macro->actions = std::move(m_undoStack.back());
    m_undoStack.pop_back();
    m_dirty = true;
    m_selectedFilteredRow.reset();
    return true;
}

bool EditorViewModel::redo() {
    if (!m_macro || m_redoStack.empty()) return false;
    m_undoStack.push_back(std::move(m_macro->actions));
    m_macro->actions = std::move(m_redoStack.back());
    m_redoStack.pop_back();
    m_dirty = true;
    m_selectedFilteredRow.reset();
    return true;
}

} // namespace aether::ui
