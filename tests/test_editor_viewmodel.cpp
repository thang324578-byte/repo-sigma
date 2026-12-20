// tests/test_editor_viewmodel.cpp
// C++23 / host unit tests / Task 7 Virtualized Macro Editor ViewModel / AetherBot

#include "ui/editor_viewmodel.hpp"
#include "test_harness.hpp"

using namespace aether;
using namespace aether::ui;

AETHER_TEST(editor_virtualizes_50000_actions_and_filters) {
    MacroData m{};
    m.metadata.initialTPS = 1'000'000.0;
    m.actions.reserve(50'000);
    for (uint64_t i = 0; i < 50'000; ++i) {
        m.actions.push_back(InputAction{
            .tick = i * 10,
            .subOffset = 0,
            .player = static_cast<uint8_t>(i & 1u),
            .button = PlayerButton::Jump,
            .down = (i % 4 < 2),
        });
    }
    m.bookmarks.push_back({1000, "Drop"});
    m.bookmarks.push_back({250000, "Ship"});

    EditorViewModel vm;
    vm.bind(&m);
    AETHER_EXPECT_EQ(vm.totalFilteredRows(), 50'000u);

    vm.setFilter(EditorFilter::P1Only);
    AETHER_EXPECT_EQ(vm.totalFilteredRows(), 25'000u);

    auto slice = vm.sliceVisibleRows(12'000, 12);
    AETHER_EXPECT_EQ(slice.size(), 12u);
    // Filtered row 12000 corresponds to source index 24000 (even indices are P1) -> tick 240,000
    AETHER_EXPECT_EQ(slice[0].sourceIndex, 24'000u);
    AETHER_EXPECT_EQ(slice[0].tick, 240'000ull);
    AETHER_EXPECT_EQ(slice[0].player, 0u);

    vm.setFilter(EditorFilter::Bookmarks);
    AETHER_EXPECT_EQ(vm.totalFilteredRows(), 2u);
    auto bms = vm.sliceVisibleRows(0, 10);
    AETHER_EXPECT_EQ(bms.size(), 2u);
    AETHER_EXPECT_EQ(bms[1].tick, 250'000ull);
    AETHER_EXPECT_TRUE(bms[1].label == "Ship");
}

AETHER_TEST(editor_nudge_and_batch_shift_clamp_zero_and_undo_cleanly) {
    MacroData m{};
    m.metadata.initialTPS = 240.0;
    m.actions = {
        {3, 0, 0, PlayerButton::Jump, true},
        {10, 0, 0, PlayerButton::Jump, false},
        {25, 0, 0, PlayerButton::Jump, true},
    };

    EditorViewModel vm;
    vm.bind(&m);
    vm.selectRow(0);

    // Nudge tick 3 by -10 -> clamps to 0 (never uint64_t underflow!)
    AETHER_EXPECT_TRUE(vm.nudgeSelected(-10));
    AETHER_EXPECT_EQ(m.actions[0].tick, 0ull);
    AETHER_EXPECT_EQ(m.actions[1].tick, 10ull);
    AETHER_EXPECT_EQ(m.actions[2].tick, 25ull);

    // Batch shift tail >= 10 by -20 -> ticks [10, 25] clamp/shift to [0, 5], list remains sorted
    size_t moved = vm.shiftTailFromTick(10, -20);
    AETHER_EXPECT_EQ(moved, 2u);
    AETHER_EXPECT_EQ(m.actions[0].tick, 0ull);
    AETHER_EXPECT_EQ(m.actions[1].tick, 0ull);
    AETHER_EXPECT_EQ(m.actions[2].tick, 5ull);

    // Flip, insert, delete, then full undo/redo chain
    vm.selectRow(2);
    AETHER_EXPECT_TRUE(vm.flipSelectedDown());
    AETHER_EXPECT_TRUE(!m.actions[2].down);

    vm.insertAction(12, 1, PlayerButton::Left, true);
    AETHER_EXPECT_EQ(m.actions.size(), 4u);
    AETHER_EXPECT_EQ(m.actions[3].tick, 12ull);

    vm.selectRow(3);
    AETHER_EXPECT_TRUE(vm.deleteSelected());
    AETHER_EXPECT_EQ(m.actions.size(), 3u);

    // Undo delete, undo insert, undo flip, undo shiftTail, undo nudge
    AETHER_EXPECT_TRUE(vm.undo()); // back to 4 actions
    AETHER_EXPECT_EQ(m.actions.size(), 4u);
    AETHER_EXPECT_TRUE(vm.undo()); // back to 3 actions (flipped)
    AETHER_EXPECT_EQ(m.actions.size(), 3u);
    AETHER_EXPECT_TRUE(vm.undo()); // un-flip
    AETHER_EXPECT_TRUE(m.actions[2].down);
    AETHER_EXPECT_TRUE(vm.undo()); // undo shiftTail -> [0, 10, 25]
    AETHER_EXPECT_EQ(m.actions[0].tick, 0ull);
    AETHER_EXPECT_EQ(m.actions[1].tick, 10ull);
    AETHER_EXPECT_EQ(m.actions[2].tick, 25ull);
    AETHER_EXPECT_TRUE(vm.undo()); // undo nudge -> [3, 10, 25]
    AETHER_EXPECT_EQ(m.actions[0].tick, 3ull);
    AETHER_EXPECT_TRUE(!vm.canUndo());

    // Redo nudge -> [0, 10, 25]
    AETHER_EXPECT_TRUE(vm.redo());
    AETHER_EXPECT_EQ(m.actions[0].tick, 0ull);
}

AETHER_TEST_MAIN()
