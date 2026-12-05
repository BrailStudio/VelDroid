#pragma once

#if defined(_WIN32)

#include "veldroid/gaming/input_capture.hpp"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <cstdint>

namespace veldroid::gaming {

/// Translates Windows Raw Input messages into `InputCaptureManager` calls.
///
/// The adapter deliberately registers without `RIDEV_INPUTSINK`,
/// `RIDEV_NOLEGACY`, `RIDEV_CAPTUREMOUSE` or `RIDEV_REMOVE` while attached:
/// VelDroid must never receive or swallow input while another application is in
/// the foreground. Alt+Tab and the Windows key therefore keep their normal
/// operating-system behaviour, and a focus change drives `focus_lost()`.
///
/// The type is a thin shell: all testable policy lives in
/// `InputCaptureManager`. It owns no window and must be constructed on the
/// window's thread, because `WM_INPUT` is delivered there.
class Win32RawInput {
public:
    explicit Win32RawInput(InputCaptureManager& manager);
    ~Win32RawInput();

    Win32RawInput(const Win32RawInput&) = delete;
    Win32RawInput& operator=(const Win32RawInput&) = delete;

    /// Registers keyboard and mouse raw input for `window`. Returns false and
    /// leaves the adapter detached when registration fails. Attaching again
    /// unregisters the previous window first.
    [[nodiscard]] bool attach(HWND window);

    /// Unregisters raw input, releases capture and restores the cursor. Safe to
    /// call repeatedly.
    void detach();

    [[nodiscard]] bool attached() const;

    /// Call from `WM_ACTIVATE`, `WM_SETFOCUS` and `WM_KILLFOCUS`. Losing focus
    /// always releases capture and every held key.
    void set_focused(bool focused);

    /// Clips and hides the cursor. Fails when the surface is not focused.
    [[nodiscard]] bool request_mouse_capture();

    /// Releases capture and restores the cursor.
    void release_mouse_capture(CaptureReleaseReason reason);

    /// Call from `WM_INPUT`. Returns true when the event was handled by the
    /// capture layer. The window procedure must still pass `WM_INPUT` to
    /// `DefWindowProc`; raw input is never swallowed from the system.
    [[nodiscard]] bool on_raw_input(HRAWINPUT input);

    [[nodiscard]] HWND window() const;

private:
    void apply_cursor_capture(bool capture);
    [[nodiscard]] bool handle_keyboard(const RAWKEYBOARD& keyboard);
    [[nodiscard]] bool handle_mouse(const RAWMOUSE& mouse);
    [[nodiscard]] Modifiers current_modifiers() const;

    InputCaptureManager& manager_;
    HWND window_ = nullptr;
    bool attached_ = false;
    bool cursor_captured_ = false;
    bool cursor_hidden_ = false;
    bool has_absolute_ = false;
    std::int32_t absolute_x_ = 0;
    std::int32_t absolute_y_ = 0;
    int wheel_remainder_ = 0;
};

} // namespace veldroid::gaming

#endif // defined(_WIN32)
