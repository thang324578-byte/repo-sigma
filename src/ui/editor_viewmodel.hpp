// src/ui/editor_viewmodel.hpp
// C++23 / portable core / Virtualized Mobile Macro Editor ViewModel / AetherBot

#pragma once

#include "macro/macro_types.hpp"

#include <cstddef>
#include <cstdint>
#include <deque>
#include <optional>
#include <string>
#include <vector>

namespace aether::ui {

enum class EditorFilter : uint8_t {
    All = 0,
    P1Only = 1,
    P2Only = 2,
    Bookmarks = 3,
};

struct VisibleRow {
    size_t       sourceIndex = 0;
    uint64_t     tick = 0;
    double       timeSec = 0.0;
    uint8_t      player = 0;
    PlayerButton button = PlayerButton::Jump;
    bool         down = false;
    bool         isBookmark = false;
    bool         selected = false;
    std::string  label;
};

class EditorViewModel {
public:
    static constexpr size_t kMaxUndoDepth = 64u;

    void         bind(aether::MacroData* macro);
    void         invalidate() noexcept { m_dirty = true; }
    void         setFilter(EditorFilter filter);
    EditorFilter filter() const noexcept { return m_filter; }

    size_t                  totalFilteredRows() const;
    std::vector<VisibleRow> sliceVisibleRows(size_t firstRow, size_t maxRows) const;

    void                  selectRow(size_t filteredRow);
    void                  clearSelection() noexcept { m_selectedFilteredRow.reset(); }
    std::optional<size_t> selectedFilteredRow() const noexcept { return m_selectedFilteredRow; }
    std::optional<uint64_t> selectedTick() const;

    bool   nudgeSelected(int64_t deltaTicks);
    bool   flipSelectedDown();
    void   insertAction(uint64_t tick, uint8_t player, PlayerButton button, bool down);
    bool   deleteSelected();
    size_t shiftTailFromTick(uint64_t fromTick, int64_t deltaTicks);

    bool canUndo() const noexcept { return !m_undoStack.empty(); }
    bool canRedo() const noexcept { return !m_redoStack.empty(); }
    bool undo();
    bool redo();

private:
    void rebuildIndexIfNeeded() const;
    void pushUndoSnapshot();
    void sortActionsStably();
    static uint64_t saturatingAddTick(uint64_t tick, int64_t delta) noexcept;

    aether::MacroData*           m_macro = nullptr;
    EditorFilter                 m_filter = EditorFilter::All;
    mutable bool                 m_dirty = true;
    mutable std::vector<size_t>  m_filteredIndices;
    std::optional<size_t>        m_selectedFilteredRow;

    std::deque<std::vector<aether::InputAction>> m_undoStack;
    std::deque<std::vector<aether::InputAction>> m_redoStack;
};

} // namespace aether::ui
