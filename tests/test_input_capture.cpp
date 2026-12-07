#include "veldroid/gaming/input_capture.hpp"

#include <gtest/gtest.h>

#include <cstdint>
#include <string>
#include <string_view>

namespace gaming = veldroid::gaming;

namespace {

using gaming::CaptureReleaseReason;
using gaming::CaptureShortcut;
using gaming::InputActionType;
using gaming::InputCaptureManager;
using gaming::Modifiers;
using gaming::MouseButton;

Modifiers ctrl_alt() {
    return Modifiers{false, true, true, false};
}

Modifiers none() {
    return Modifiers{};
}

} // namespace

TEST(LogicalKeyNames, MapsLettersDigitsAndFunctionKeys) {
    EXPECT_EQ(gaming::logical_key_name(0x41U), "A");
    EXPECT_EQ(gaming::logical_key_name(0x5AU), "Z");
    EXPECT_EQ(gaming::logical_key_name(0x30U), "0");
    EXPECT_EQ(gaming::logical_key_name(0x39U), "9");
    EXPECT_EQ(gaming::logical_key_name(0x70U), "F1");
    EXPECT_EQ(gaming::logical_key_name(0x7BU), "F12");
}

TEST(LogicalKeyNames, MapsNamedKeys) {
    EXPECT_EQ(gaming::logical_key_name(0x08U), "BACKSPACE");
    EXPECT_EQ(gaming::logical_key_name(0x09U), "TAB");
    EXPECT_EQ(gaming::logical_key_name(0x0DU), "ENTER");
    EXPECT_EQ(gaming::logical_key_name(0x10U), "SHIFT");
    EXPECT_EQ(gaming::logical_key_name(0xA1U), "SHIFT");
    EXPECT_EQ(gaming::logical_key_name(0x11U), "CTRL");
    EXPECT_EQ(gaming::logical_key_name(0xA3U), "CTRL");
    EXPECT_EQ(gaming::logical_key_name(0x12U), "ALT");
    EXPECT_EQ(gaming::logical_key_name(0xA5U), "ALT");
    EXPECT_EQ(gaming::logical_key_name(0x1BU), "ESC");
    EXPECT_EQ(gaming::logical_key_name(0x20U), "SPACE");
    EXPECT_EQ(gaming::logical_key_name(0x25U), "LEFT");
    EXPECT_EQ(gaming::logical_key_name(0x26U), "UP");
    EXPECT_EQ(gaming::logical_key_name(0x27U), "RIGHT");
    EXPECT_EQ(gaming::logical_key_name(0x28U), "DOWN");
    EXPECT_EQ(gaming::logical_key_name(0x5BU), "WIN");
    EXPECT_EQ(gaming::logical_key_name(0x5CU), "WIN");
}

TEST(LogicalKeyNames, MapsNumpadAndPunctuation) {
    EXPECT_EQ(gaming::logical_key_name(0x60U), "NUMPAD0");
    EXPECT_EQ(gaming::logical_key_name(0x69U), "NUMPAD9");
    EXPECT_EQ(gaming::logical_key_name(0x6BU), "NUMPAD_ADD");
    EXPECT_EQ(gaming::logical_key_name(0xBAU), ";");
    EXPECT_EQ(gaming::logical_key_name(0xBDU), "-");
    EXPECT_EQ(gaming::logical_key_name(0xDCU), "\\");
}

TEST(LogicalKeyNames, UnknownKeysHaveNoInventedName) {
    EXPECT_TRUE(gaming::logical_key_name(0x00U).empty());
    EXPECT_TRUE(gaming::logical_key_name(0x07U).empty());
    EXPECT_TRUE(gaming::logical_key_name(0xFFU).empty());
}

TEST(LogicalKeyNames, MouseButtonsAreCanonical) {
    EXPECT_EQ(gaming::mouse_button_name(MouseButton::Left), "MOUSE_LEFT");
    EXPECT_EQ(gaming::mouse_button_name(MouseButton::Right), "MOUSE_RIGHT");
    EXPECT_EQ(gaming::mouse_button_name(MouseButton::Middle), "MOUSE_MIDDLE");
    EXPECT_EQ(gaming::mouse_button_name(MouseButton::X1), "MOUSE_X1");
    EXPECT_EQ(gaming::mouse_button_name(MouseButton::X2), "MOUSE_X2");
}

TEST(CaptureShortcut, RequiresAnExactModifierMatch) {
    CaptureShortcut shortcut;
    EXPECT_TRUE(shortcut.matches("ESC", ctrl_alt()));
    EXPECT_FALSE(shortcut.matches("ESC", Modifiers{false, true, false, false}));
    EXPECT_FALSE(shortcut.matches("ESC", Modifiers{false, true, true, true}));
    EXPECT_FALSE(shortcut.matches("ENTER", ctrl_alt()));
    EXPECT_FALSE((CaptureShortcut{"", ctrl_alt()}.matches("", ctrl_alt())));
}

TEST(InputCapture, CaptureIsNeverGrantedWhileUnfocused) {
    InputCaptureManager manager;

    EXPECT_FALSE(manager.focused());
    EXPECT_FALSE(manager.request_mouse_capture());
    EXPECT_FALSE(manager.mouse_captured());

    manager.focus_gained();
    EXPECT_TRUE(manager.request_mouse_capture());
    EXPECT_TRUE(manager.mouse_captured());
}

TEST(InputCapture, RegainingFocusDoesNotRestoreCapture) {
    InputCaptureManager manager;
    manager.focus_gained();
    ASSERT_TRUE(manager.request_mouse_capture());

    manager.focus_lost();
    manager.focus_gained();

    EXPECT_TRUE(manager.focused());
    EXPECT_FALSE(manager.mouse_captured());
    EXPECT_TRUE(manager.request_mouse_capture());
}

TEST(InputCapture, KeyboardIsForwardedWhileFocusedWithoutMouseCapture) {
    InputCaptureManager manager;
    manager.focus_gained();

    const auto down = manager.key("W", true, none());
    EXPECT_TRUE(down.forwarded);
    EXPECT_FALSE(down.release_shortcut);
    EXPECT_TRUE(manager.tracker().is_down("W"));

    const auto up = manager.key("W", false, none());
    EXPECT_TRUE(up.forwarded);

    manager.focus_lost();
    manager.focus_gained();
    const auto after = manager.key("W", true, none());
    EXPECT_TRUE(after.forwarded);
    EXPECT_TRUE(manager.tracker().is_down("W"));
}

TEST(InputCapture, KeyboardIsIgnoredWhileUnfocused) {
    InputCaptureManager manager;

    const auto decision = manager.key("W", true, none());
    EXPECT_FALSE(decision.forwarded);
    EXPECT_FALSE(decision.release_shortcut);
    EXPECT_EQ(manager.held_key_count(), 0U);
    EXPECT_TRUE(manager.drain_actions().empty());
}

TEST(InputCapture, EmptyKeyNamesAreIgnored) {
    InputCaptureManager manager;
    manager.focus_gained();

    const auto decision = manager.key("", true, none());
    EXPECT_FALSE(decision.forwarded);
    EXPECT_EQ(manager.held_key_count(), 0U);
}

TEST(InputCapture, AutoRepeatDoesNotEmitDuplicatePresses) {
    InputCaptureManager manager;
    manager.focus_gained();

    EXPECT_TRUE(manager.key("W", true, none()).forwarded);
    EXPECT_FALSE(manager.key("W", true, none()).forwarded);
    EXPECT_FALSE(manager.key("W", true, none()).forwarded);

    const auto actions = manager.drain_actions();
    ASSERT_EQ(actions.size(), 1U);
    EXPECT_EQ(actions[0].type, InputActionType::KeyDown);
}

TEST(InputCapture, ReleaseOfAnUnheldKeyIsNotForwarded) {
    InputCaptureManager manager;
    manager.focus_gained();

    const auto decision = manager.key("W", false, none());
    EXPECT_FALSE(decision.forwarded);
    EXPECT_TRUE(manager.drain_actions().empty());
}

TEST(InputCapture, FocusLossReleasesEveryHeldKey) {
    InputCaptureManager manager;
    manager.focus_gained();
    manager.key("W", true, none());
    manager.key("A", true, none());
    manager.key("SHIFT", true, none());
    (void)manager.drain_actions();

    manager.focus_lost();

    const auto actions = manager.drain_actions();
    ASSERT_EQ(actions.size(), 3U);
    for (const auto& action : actions) {
        EXPECT_EQ(action.type, InputActionType::KeyUp);
    }
    EXPECT_EQ(manager.held_key_count(), 0U);
    EXPECT_EQ(manager.last_release_reason(), CaptureReleaseReason::FocusLost);
}

TEST(InputCapture, RepeatedFocusLossDoesNotDuplicateReleases) {
    InputCaptureManager manager;
    manager.focus_gained();
    manager.key("W", true, none());
    (void)manager.drain_actions();

    manager.focus_lost();
    manager.focus_lost();
    manager.focus_lost();

    EXPECT_EQ(manager.drain_actions().size(), 1U);
}

TEST(InputCapture, ShortcutFreesTheCursorAndReleasesHeldKeys) {
    InputCaptureManager manager;
    manager.focus_gained();
    ASSERT_TRUE(manager.request_mouse_capture());
    manager.key("W", true, none());
    (void)manager.drain_actions();

    const auto decision = manager.key("ESC", true, ctrl_alt());

    EXPECT_TRUE(decision.release_shortcut);
    EXPECT_FALSE(decision.forwarded);
    EXPECT_FALSE(manager.mouse_captured());
    EXPECT_TRUE(manager.focused());
    EXPECT_EQ(manager.held_key_count(), 0U);
    EXPECT_EQ(manager.last_release_reason(), CaptureReleaseReason::Shortcut);

    const auto actions = manager.drain_actions();
    ASSERT_EQ(actions.size(), 1U);
    EXPECT_EQ(actions[0].type, InputActionType::KeyUp);
    EXPECT_EQ(actions[0].key, "W");
}

TEST(InputCapture, ShortcutAutoRepeatFiresOnlyOnce) {
    InputCaptureManager manager;
    manager.focus_gained();
    ASSERT_TRUE(manager.request_mouse_capture());

    EXPECT_TRUE(manager.key("ESC", true, ctrl_alt()).release_shortcut);
    const auto repeat = manager.key("ESC", true, ctrl_alt());
    EXPECT_FALSE(repeat.release_shortcut);
    EXPECT_FALSE(repeat.forwarded);

    const auto up = manager.key("ESC", false, ctrl_alt());
    EXPECT_FALSE(up.forwarded);
    EXPECT_TRUE(manager.key("ESC", true, ctrl_alt()).release_shortcut);
}

TEST(InputCapture, ShortcutNeedsTheExactModifiers) {
    InputCaptureManager manager;
    manager.focus_gained();
    ASSERT_TRUE(manager.request_mouse_capture());

    const auto plain_escape = manager.key("ESC", true, none());
    EXPECT_FALSE(plain_escape.release_shortcut);
    EXPECT_TRUE(plain_escape.forwarded);
    EXPECT_TRUE(manager.mouse_captured());

    manager.key("ESC", false, none());
    const auto wrong = manager.key("ESC", true, Modifiers{false, true, false, false});
    EXPECT_FALSE(wrong.release_shortcut);
    EXPECT_TRUE(wrong.forwarded);
    EXPECT_TRUE(manager.mouse_captured());
}

TEST(InputCapture, ShortcutIsIgnoredWhileUnfocused) {
    InputCaptureManager manager;

    const auto decision = manager.key("ESC", true, ctrl_alt());
    EXPECT_FALSE(decision.release_shortcut);
    EXPECT_FALSE(decision.forwarded);
    EXPECT_FALSE(manager.last_release_reason().has_value());
}

TEST(InputCapture, ShortcutIsConfigurableAndCaseInsensitive) {
    InputCaptureManager manager(CaptureShortcut{"f12", Modifiers{false, true, false, false}});
    manager.focus_gained();
    ASSERT_TRUE(manager.request_mouse_capture());

    EXPECT_FALSE(manager.key("ESC", true, ctrl_alt()).release_shortcut);
    EXPECT_TRUE(manager.key("F12", true, Modifiers{false, true, false, false}).release_shortcut);
    EXPECT_FALSE(manager.mouse_captured());

    manager.set_shortcut(CaptureShortcut{"ESC", ctrl_alt()});
    EXPECT_EQ(manager.shortcut().key, "ESC");
}

TEST(InputCapture, HostReleaseRestoresAUsableState) {
    InputCaptureManager manager;
    manager.focus_gained();
    ASSERT_TRUE(manager.request_mouse_capture());
    manager.key("W", true, none());
    (void)manager.drain_actions();

    manager.release_mouse_capture(CaptureReleaseReason::HostRequest);

    EXPECT_FALSE(manager.mouse_captured());
    EXPECT_EQ(manager.held_key_count(), 0U);
    EXPECT_EQ(manager.last_release_reason(), CaptureReleaseReason::HostRequest);
    EXPECT_EQ(manager.drain_actions().size(), 1U);

    manager.release_mouse_capture(CaptureReleaseReason::HostRequest);
    EXPECT_TRUE(manager.drain_actions().empty());

    ASSERT_TRUE(manager.request_mouse_capture());
    EXPECT_FALSE(manager.last_release_reason().has_value());
}

TEST(InputCapture, MouseMovementRequiresFocusAndCapture) {
    InputCaptureManager manager;

    EXPECT_FALSE(manager.mouse_move(10, 0).forwarded);

    manager.focus_gained();
    EXPECT_FALSE(manager.mouse_move(10, 0).forwarded);
    EXPECT_FALSE(manager.mouse_move(0, 0).forwarded);

    ASSERT_TRUE(manager.request_mouse_capture());
    EXPECT_TRUE(manager.mouse_move(10, -4).forwarded);
    EXPECT_FALSE(manager.mouse_move(0, 0).forwarded);

    manager.release_mouse_capture(CaptureReleaseReason::HostRequest);
    EXPECT_FALSE(manager.mouse_move(10, 0).forwarded);
}

TEST(InputCapture, MouseButtonsWorkWhileFocusedWithoutMouseCapture) {
    InputCaptureManager manager;
    manager.focus_gained();

    const auto down = manager.mouse_button(MouseButton::Left, true);
    EXPECT_TRUE(down.forwarded);
    EXPECT_TRUE(manager.tracker().is_down("MOUSE_LEFT"));
    EXPECT_FALSE(manager.mouse_button(MouseButton::Left, true).forwarded);

    const auto actions = manager.drain_actions();
    ASSERT_EQ(actions.size(), 1U);
    EXPECT_EQ(actions[0].key, "MOUSE_LEFT");

    EXPECT_TRUE(manager.mouse_button(MouseButton::Left, false).forwarded);
    EXPECT_FALSE(manager.tracker().is_down("MOUSE_LEFT"));

    manager.focus_lost();
    EXPECT_FALSE(manager.mouse_button(MouseButton::Right, true).forwarded);
}

TEST(InputCapture, WheelRequiresFocusOnly) {
    InputCaptureManager manager;

    EXPECT_FALSE(manager.wheel(1).forwarded);
    manager.focus_gained();
    EXPECT_TRUE(manager.wheel(1).forwarded);
    EXPECT_TRUE(manager.wheel(-1).forwarded);
    EXPECT_FALSE(manager.wheel(0).forwarded);
}

TEST(InputCapture, ReleaseReasonNamesAreStable) {
    EXPECT_EQ(gaming::to_string(CaptureReleaseReason::FocusLost), "focus_lost");
    EXPECT_EQ(gaming::to_string(CaptureReleaseReason::Shortcut), "shortcut");
    EXPECT_EQ(gaming::to_string(CaptureReleaseReason::HostRequest), "host_request");
}
