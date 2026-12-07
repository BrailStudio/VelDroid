#include "veldroid/gaming/win32_raw_input.hpp"

#if defined(_WIN32)

#include <cstddef>
#include <vector>

namespace veldroid::gaming {
namespace {

constexpr USHORT kGenericDesktopUsagePage = 0x01;
constexpr USHORT kMouseUsage = 0x02;
constexpr USHORT kKeyboardUsage = 0x06;

void fill_device(RAWINPUTDEVICE& device, USHORT usage, HWND window,
                 DWORD flags) {
    device.usUsagePage = kGenericDesktopUsagePage;
    device.usUsage = usage;
    device.dwFlags = flags;
    device.hwndTarget = window;
}

bool flag_set(USHORT value, USHORT flag) {
    return (value & flag) != 0;
}

} // namespace

Win32RawInput::Win32RawInput(InputCaptureManager& manager) : manager_(manager) {}

Win32RawInput::~Win32RawInput() {
    detach();
}

bool Win32RawInput::attach(HWND window) {
    if (window == nullptr) {
        return false;
    }

    detach();

    RAWINPUTDEVICE devices[2] = {};
    fill_device(devices[0], kKeyboardUsage, window, 0);
    fill_device(devices[1], kMouseUsage, window, 0);

    if (RegisterRawInputDevices(devices, 2U,
                                static_cast<UINT>(sizeof(RAWINPUTDEVICE))) ==
        FALSE) {
        return false;
    }

    window_ = window;
    attached_ = true;
    return true;
}

void Win32RawInput::detach() {
    if (attached_) {
        RAWINPUTDEVICE devices[2] = {};
        fill_device(devices[0], kKeyboardUsage, nullptr, RIDEV_REMOVE);
        fill_device(devices[1], kMouseUsage, nullptr, RIDEV_REMOVE);
        (void)RegisterRawInputDevices(
            devices, 2U, static_cast<UINT>(sizeof(RAWINPUTDEVICE)));

        attached_ = false;
    }

    apply_cursor_capture(false);
    window_ = nullptr;
    has_absolute_ = false;
    wheel_remainder_ = 0;
}

bool Win32RawInput::attached() const {
    return attached_;
}

void Win32RawInput::set_focused(bool focused) {
    if (focused) {
        manager_.focus_gained();
        return;
    }

    manager_.focus_lost();
    apply_cursor_capture(false);
    has_absolute_ = false;
    wheel_remainder_ = 0;
}

bool Win32RawInput::request_mouse_capture() {
    if (!manager_.request_mouse_capture()) {
        return false;
    }
    apply_cursor_capture(true);
    return true;
}

void Win32RawInput::release_mouse_capture(CaptureReleaseReason reason) {
    manager_.release_mouse_capture(reason);
    apply_cursor_capture(false);
}

bool Win32RawInput::on_raw_input(HRAWINPUT input) {
    if (!attached_ || input == nullptr) {
        return false;
    }

    UINT size = 0;
    const UINT header_size = static_cast<UINT>(sizeof(RAWINPUTHEADER));
    if (GetRawInputData(input, RID_INPUT, nullptr, &size, header_size) != 0 ||
        size == 0) {
        return false;
    }

    std::vector<unsigned char> buffer(size);
    UINT written = size;
    if (GetRawInputData(input, RID_INPUT, buffer.data(), &written, header_size) !=
        size) {
        return false;
    }

    const auto* raw = reinterpret_cast<const RAWINPUT*>(buffer.data());
    switch (raw->header.dwType) {
    case RIM_TYPEKEYBOARD:
        return handle_keyboard(raw->data.keyboard);
    case RIM_TYPEMOUSE:
        return handle_mouse(raw->data.mouse);
    default:
        return false;
    }
}

HWND Win32RawInput::window() const {
    return window_;
}

void Win32RawInput::apply_cursor_capture(bool capture) {
    if (capture) {
        if (cursor_captured_ || window_ == nullptr) {
            return;
        }

        RECT client = {};
        if (GetClientRect(window_, &client) == FALSE) {
            return;
        }

        POINT top_left{client.left, client.top};
        POINT bottom_right{client.right, client.bottom};
        if (ClientToScreen(window_, &top_left) == FALSE ||
            ClientToScreen(window_, &bottom_right) == FALSE) {
            return;
        }

        RECT screen_area{top_left.x, top_left.y, bottom_right.x,
                         bottom_right.y};
        if (ClipCursor(&screen_area) == FALSE) {
            return;
        }

        // ShowCursor uses a per-thread display counter. The adapter makes one
        // hide call and exactly one restore call so it does not drift.
        (void)ShowCursor(FALSE);
        cursor_hidden_ = true;
        cursor_captured_ = true;
        return;
    }

    if (cursor_captured_) {
        (void)ClipCursor(nullptr);
        cursor_captured_ = false;
    }
    if (cursor_hidden_) {
        (void)ShowCursor(TRUE);
        cursor_hidden_ = false;
    }
}

bool Win32RawInput::handle_keyboard(const RAWKEYBOARD& keyboard) {
    // 0xFF is the documented "fake key" value used to wake the window.
    if (keyboard.VKey == 0xFFU) {
        return false;
    }

    const std::string name = logical_key_name(keyboard.VKey);
    if (name.empty()) {
        return false;
    }

    const bool down = !flag_set(keyboard.Flags, RI_KEY_BREAK);
    const auto decision = manager_.key(name, down, current_modifiers());

    if (decision.release_shortcut) {
        apply_cursor_capture(false);
    }
    return decision.forwarded || decision.release_shortcut;
}

bool Win32RawInput::handle_mouse(const RAWMOUSE& mouse) {
    bool handled = false;

    if (flag_set(mouse.usFlags, MOUSE_MOVE_ABSOLUTE)) {
        // Absolute devices (tablets, some remote sessions) report positions,
        // not deltas. The first sample only establishes the origin.
        const auto x = static_cast<std::int32_t>(mouse.lLastX);
        const auto y = static_cast<std::int32_t>(mouse.lLastY);
        if (has_absolute_) {
            if (manager_.mouse_move(x - absolute_x_, y - absolute_y_).forwarded) {
                handled = true;
            }
        }
        absolute_x_ = x;
        absolute_y_ = y;
        has_absolute_ = true;
    } else if (mouse.lLastX != 0 || mouse.lLastY != 0) {
        if (manager_
                .mouse_move(static_cast<std::int32_t>(mouse.lLastX),
                            static_cast<std::int32_t>(mouse.lLastY))
                .forwarded) {
            handled = true;
        }
    }

    const USHORT buttons = mouse.usButtonFlags;
    if (flag_set(buttons, RI_MOUSE_LEFT_BUTTON_DOWN) &&
        manager_.mouse_button(MouseButton::Left, true).forwarded) {
        handled = true;
    }
    if (flag_set(buttons, RI_MOUSE_LEFT_BUTTON_UP) &&
        manager_.mouse_button(MouseButton::Left, false).forwarded) {
        handled = true;
    }
    if (flag_set(buttons, RI_MOUSE_RIGHT_BUTTON_DOWN) &&
        manager_.mouse_button(MouseButton::Right, true).forwarded) {
        handled = true;
    }
    if (flag_set(buttons, RI_MOUSE_RIGHT_BUTTON_UP) &&
        manager_.mouse_button(MouseButton::Right, false).forwarded) {
        handled = true;
    }
    if (flag_set(buttons, RI_MOUSE_MIDDLE_BUTTON_DOWN) &&
        manager_.mouse_button(MouseButton::Middle, true).forwarded) {
        handled = true;
    }
    if (flag_set(buttons, RI_MOUSE_MIDDLE_BUTTON_UP) &&
        manager_.mouse_button(MouseButton::Middle, false).forwarded) {
        handled = true;
    }
    if (flag_set(buttons, RI_MOUSE_BUTTON_4_DOWN) &&
        manager_.mouse_button(MouseButton::X1, true).forwarded) {
        handled = true;
    }
    if (flag_set(buttons, RI_MOUSE_BUTTON_4_UP) &&
        manager_.mouse_button(MouseButton::X1, false).forwarded) {
        handled = true;
    }
    if (flag_set(buttons, RI_MOUSE_BUTTON_5_DOWN) &&
        manager_.mouse_button(MouseButton::X2, true).forwarded) {
        handled = true;
    }
    if (flag_set(buttons, RI_MOUSE_BUTTON_5_UP) &&
        manager_.mouse_button(MouseButton::X2, false).forwarded) {
        handled = true;
    }

    if (flag_set(buttons, RI_MOUSE_WHEEL)) {
        wheel_remainder_ += static_cast<int>(static_cast<SHORT>(mouse.usButtonData));
        while (wheel_remainder_ >= WHEEL_DELTA) {
            wheel_remainder_ -= WHEEL_DELTA;
            if (manager_.wheel(1).forwarded) {
                handled = true;
            }
        }
        while (wheel_remainder_ <= -WHEEL_DELTA) {
            wheel_remainder_ += WHEEL_DELTA;
            if (manager_.wheel(-1).forwarded) {
                handled = true;
            }
        }
    }

    return handled;
}

Modifiers Win32RawInput::current_modifiers() const {
    const auto down = [](int virtual_key) {
        return (GetKeyState(virtual_key) & 0x8000) != 0;
    };

    Modifiers modifiers;
    modifiers.shift = down(VK_SHIFT);
    modifiers.control = down(VK_CONTROL);
    modifiers.alt = down(VK_MENU);
    modifiers.win = down(VK_LWIN) || down(VK_RWIN);
    return modifiers;
}

} // namespace veldroid::gaming

#endif // defined(_WIN32)
