#include "veldroid/gaming/input_state.hpp"

#include <gtest/gtest.h>

using veldroid::gaming::InputActionType;
using veldroid::gaming::InputStateTracker;

TEST(InputStateTracker, EmitsPressAndReleaseOnce) {
    InputStateTracker tracker;

    tracker.key_down("W");
    auto actions = tracker.drain_actions();
    ASSERT_EQ(actions.size(), 1U);
    EXPECT_EQ(actions[0].type, InputActionType::KeyDown);
    EXPECT_EQ(actions[0].key, "W");

    tracker.key_up("W");
    actions = tracker.drain_actions();
    ASSERT_EQ(actions.size(), 1U);
    EXPECT_EQ(actions[0].type, InputActionType::KeyUp);
    EXPECT_EQ(actions[0].key, "W");
}

TEST(InputStateTracker, IgnoresAutoRepeatPresses) {
    InputStateTracker tracker;

    tracker.key_down("W");
    tracker.key_down("W");
    tracker.key_down("W");

    EXPECT_EQ(tracker.drain_actions().size(), 1U);
    EXPECT_EQ(tracker.held_count(), 1U);
}

TEST(InputStateTracker, IgnoresReleaseOfKeyThatIsNotHeld) {
    InputStateTracker tracker;

    tracker.key_up("W");
    EXPECT_TRUE(tracker.drain_actions().empty());
    EXPECT_EQ(tracker.held_count(), 0U);
}

TEST(InputStateTracker, FocusLossReleasesEveryHeldKey) {
    InputStateTracker tracker;

    tracker.key_down("W");
    tracker.key_down("A");
    tracker.key_down("SHIFT");
    (void)tracker.drain_actions();
    tracker.focus_lost();

    const auto actions = tracker.drain_actions();
    ASSERT_EQ(actions.size(), 3U);
    for (const auto& action : actions) {
        EXPECT_EQ(action.type, InputActionType::KeyUp);
    }
    EXPECT_EQ(tracker.held_count(), 0U);
    EXPECT_FALSE(tracker.is_down("W"));
}

TEST(InputStateTracker, FocusLossWithoutHeldKeysIsANoOp) {
    InputStateTracker tracker;
    tracker.focus_lost();

    EXPECT_TRUE(tracker.drain_actions().empty());
}

TEST(InputStateTracker, TracksMultipleKeysIndependently) {
    InputStateTracker tracker;

    tracker.key_down("W");
    tracker.key_down("SPACE");
    tracker.key_up("W");

    EXPECT_FALSE(tracker.is_down("W"));
    EXPECT_TRUE(tracker.is_down("SPACE"));
    EXPECT_EQ(tracker.held_count(), 1U);
}
