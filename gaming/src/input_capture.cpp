#include "veldroid/gaming/input_capture.hpp"

#include <utility>

namespace veldroid::gaming {
namespace {

std::string uppercase_ascii(std::string text) {
    for (char& ch : text) {
        if (ch >= 'a' && ch <= 'z') {
            ch = static_cast<char>(ch - 'a' + 'A');
        }
    }
    return text;
}

} // namespace

std::string logical_key_name(std::uint32_t virtual_key) {
    if (virtual_key >= 0x41U && virtual_key <= 0x5AU) {
        return std::string(1, static_cast<char>(virtual_key));
    }
    if (virtual_key >= 0x30U && virtual_key <= 0x39U) {
        return std::string(1, static_cast<char>(virtual_key));
    }
    if (virtual_key >= 0x60U && virtual_key <= 0x69U) {
        return "NUMPAD" + std::to_string(virtual_key - 0x60U);
    }
    if (virtual_key >= 0x70U && virtual_key <= 0x87U) {
        return "F" + std::to_string(virtual_key - 0x70U + 1U);
    }

    switch (virtual_key) {
    case 0x08U:
        return "BACKSPACE";
    case 0x09U:
        return "TAB";
    case 0x0DU:
        return "ENTER";
    case 0x10U:
    case 0xA0U:
    case 0xA1U:
        return "SHIFT";
    case 0x11U:
    case 0xA2U:
    case 0xA3U:
        return "CTRL";
    case 0x12U:
    case 0xA4U:
    case 0xA5U:
        return "ALT";
    case 0x13U:
        return "PAUSE";
    case 0x14U:
        return "CAPSLOCK";
    case 0x1BU:
        return "ESC";
    case 0x20U:
        return "SPACE";
    case 0x21U:
        return "PAGEUP";
    case 0x22U:
        return "PAGEDOWN";
    case 0x23U:
        return "END";
    case 0x24U:
        return "HOME";
    case 0x25U:
        return "LEFT";
    case 0x26U:
        return "UP";
    case 0x27U:
        return "RIGHT";
    case 0x28U:
        return "DOWN";
    case 0x2CU:
        return "PRINTSCREEN";
    case 0x2DU:
        return "INSERT";
    case 0x2EU:
        return "DELETE";
    case 0x5BU:
    case 0x5CU:
        return "WIN";
    case 0x5DU:
        return "CONTEXT_MENU";
    case 0x6AU:
        return "NUMPAD_MULTIPLY";
    case 0x6BU:
        return "NUMPAD_ADD";
    case 0x6CU:
        return "NUMPAD_SEPARATOR";
    case 0x6DU:
        return "NUMPAD_SUBTRACT";
    case 0x6EU:
        return "NUMPAD_DECIMAL";
    case 0x6FU:
        return "NUMPAD_DIVIDE";
    case 0x90U:
        return "NUMLOCK";
    case 0x91U:
        return "SCROLLLOCK";
    // Punctuation keys use the character they produce on a US layout. The name
    // is still a single canonical character, matching the keymap rules.
    case 0xBAU:
        return ";";
    case 0xBBU:
        return "=";
    case 0xBCU:
        return ",";
    case 0xBDU:
        return "-";
    case 0xBEU:
        return ".";
    case 0xBFU:
        return "/";
    case 0xC0U:
        return "`";
    case 0xDBU:
        return "[";
    case 0xDCU:
        return "\\";
    case 0xDDU:
        return "]";
    case 0xDEU:
        return "'";
    case 0xE2U:
        return "\\";
    default:
        return {};
    }
}

std::string_view mouse_button_name(MouseButton button) {
    switch (button) {
    case MouseButton::Left:
        return "MOUSE_LEFT";
    case MouseButton::Right:
        return "MOUSE_RIGHT";
    case MouseButton::Middle:
        return "MOUSE_MIDDLE";
    case MouseButton::X1:
        return "MOUSE_X1";
    case MouseButton::X2:
        return "MOUSE_X2";
    }
    return {};
}

bool CaptureShortcut::matches(std::string_view logical_key,
                              const Modifiers& held) const {
    return !key.empty() && logical_key == key && held == modifiers;
}

std::string_view to_string(CaptureReleaseReason reason) {
    switch (reason) {
    case CaptureReleaseReason::FocusLost:
        return "focus_lost";
    case CaptureReleaseReason::Shortcut:
        return "shortcut";
    case CaptureReleaseReason::HostRequest:
        return "host_request";
    }
    return "unknown";
}

InputCaptureManager::InputCaptureManager(CaptureShortcut shortcut) {
    set_shortcut(std::move(shortcut));
}

void InputCaptureManager::set_shortcut(CaptureShortcut shortcut) {
    shortcut.key = uppercase_ascii(std::move(shortcut.key));
    shortcut_ = std::move(shortcut);
}

const CaptureShortcut& InputCaptureManager::shortcut() const {
    return shortcut_;
}

void InputCaptureManager::focus_gained() {
    focused_ = true;
}

void InputCaptureManager::focus_lost() {
    const bool was_focused = focused_;
    focused_ = false;
    shortcut_held_ = false;
    if (was_focused) {
        last_release_reason_ = CaptureReleaseReason::FocusLost;
    }
    mouse_captured_ = false;
    release_held_keys();
}

bool InputCaptureManager::focused() const {
    return focused_;
}

bool InputCaptureManager::request_mouse_capture() {
    if (!focused_) {
        return false;
    }
    mouse_captured_ = true;
    last_release_reason_.reset();
    return true;
}

void InputCaptureManager::release_mouse_capture(CaptureReleaseReason reason) {
    const bool had_state = mouse_captured_ || tracker_.held_count() > 0;
    mouse_captured_ = false;
    if (had_state) {
        last_release_reason_ = reason;
    }
    release_held_keys();
}

bool InputCaptureManager::mouse_captured() const {
    return mouse_captured_;
}

const std::optional<CaptureReleaseReason>&
InputCaptureManager::last_release_reason() const {
    return last_release_reason_;
}

const InputStateTracker& InputCaptureManager::tracker() const {
    return tracker_;
}

std::size_t InputCaptureManager::held_key_count() const {
    return tracker_.held_count();
}

std::vector<InputAction> InputCaptureManager::drain_actions() {
    return tracker_.drain_actions();
}

InputDecision InputCaptureManager::key(std::string logical_key, bool down,
                                       const Modifiers& held) {
    if (!focused_ || logical_key.empty()) {
        return {};
    }

    if (!down) {
        if (shortcut_.key == logical_key) {
            shortcut_held_ = false;
        }
        const bool was_held = tracker_.is_down(logical_key);
        tracker_.key_up(logical_key);
        return InputDecision{was_held, false};
    }

    if (shortcut_.matches(logical_key, held)) {
        if (shortcut_held_) {
            // Auto-repeat while the shortcut is held must not fire again.
            return {};
        }
        shortcut_held_ = true;
        release_mouse_capture(CaptureReleaseReason::Shortcut);
        return InputDecision{false, true};
    }

    if (tracker_.is_down(logical_key)) {
        return {};
    }
    tracker_.key_down(std::move(logical_key));
    return InputDecision{true, false};
}

InputDecision InputCaptureManager::mouse_button(MouseButton button, bool down) {
    if (!focused_) {
        return {};
    }

    const std::string name(mouse_button_name(button));
    if (name.empty()) {
        return {};
    }

    if (down) {
        if (tracker_.is_down(name)) {
            return {};
        }
        tracker_.key_down(name);
        return InputDecision{true, false};
    }

    const bool was_held = tracker_.is_down(name);
    tracker_.key_up(name);
    return InputDecision{was_held, false};
}

InputDecision InputCaptureManager::mouse_move(std::int32_t delta_x,
                                              std::int32_t delta_y) {
    if (!focused_ || !mouse_captured_ || (delta_x == 0 && delta_y == 0)) {
        return {};
    }
    return InputDecision{true, false};
}

InputDecision InputCaptureManager::wheel(int notches) {
    if (!focused_ || notches == 0) {
        return {};
    }
    return InputDecision{true, false};
}

void InputCaptureManager::release_held_keys() {
    tracker_.focus_lost();
}

} // namespace veldroid::gaming
