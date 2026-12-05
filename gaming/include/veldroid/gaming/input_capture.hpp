#pragma once

#include "veldroid/gaming/input_state.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace veldroid::gaming {

/// Maps a Windows virtual-key code to the canonical key name used by keymap
/// profiles (see `docs/keymapping-format.md`). The numeric codes are declared in
/// the documentation of this function instead of being taken from `<windows.h>`
/// so the naming layer is unit tested on every platform.
///
/// Returns an empty string for keys the schema has no name for. Callers must
/// drop those events rather than invent a name, because a guessed binding would
/// silently change a user's profile.
[[nodiscard]] std::string logical_key_name(std::uint32_t virtual_key);

enum class MouseButton {
    Left,
    Right,
    Middle,
    X1,
    X2,
};

/// Canonical keymap name for a mouse button: `MOUSE_LEFT`, `MOUSE_RIGHT`,
/// `MOUSE_MIDDLE`, `MOUSE_X1` or `MOUSE_X2`.
[[nodiscard]] std::string_view mouse_button_name(MouseButton button);

struct Modifiers {
    bool shift = false;
    bool control = false;
    bool alt = false;
    bool win = false;

    [[nodiscard]] bool operator==(const Modifiers&) const = default;
};

/// The shortcut that frees the cursor and releases every mapped key.
///
/// Matching is exact: an extra modifier means the shortcut does not fire. That
/// keeps an accidental in-game chord from unlocking the cursor. The default is
/// `Ctrl+Alt+Esc`; it is chosen to be hard to press by accident and is stored
/// in configuration, not hard-coded in the transport layer.
struct CaptureShortcut {
    std::string key = "ESC";
    Modifiers modifiers = Modifiers{false, true, true, false};

    [[nodiscard]] bool matches(std::string_view logical_key,
                               const Modifiers& held) const;
};

enum class CaptureReleaseReason {
    /// The window lost focus, or the session ended.
    FocusLost,
    /// The configured release shortcut fired.
    Shortcut,
    /// The host application asked to release the cursor.
    HostRequest,
};

[[nodiscard]] std::string_view to_string(CaptureReleaseReason reason);

/// What the capture layer decided for one input event.
struct InputDecision {
    /// True when the event should continue to the mapping/guest layer.
    bool forwarded = false;
    /// True when this event was the release shortcut. The caller should update
    /// its cursor/unlock UI, but must not forward the event as game input.
    bool release_shortcut = false;
};

/// Platform-independent capture state machine.
///
/// Responsibilities:
/// - accept input only while the emulator surface is focused;
/// - require an explicit request before mouse movement is translated;
/// - release every held key on focus loss, shortcut release or host release;
/// - never restore capture automatically after focus returns.
///
/// It does not talk to Windows, confine the cursor or read raw input. The Win32
/// adapter in `win32_raw_input.hpp` translates OS messages into these calls.
class InputCaptureManager {
public:
    InputCaptureManager() = default;
    explicit InputCaptureManager(CaptureShortcut shortcut);

    void set_shortcut(CaptureShortcut shortcut);
    [[nodiscard]] const CaptureShortcut& shortcut() const;

    /// Called by the window layer when the surface gains focus. Capture is not
    /// restored; the user must request it again.
    void focus_gained();

    /// Called on focus loss. Releases every held key and the mouse capture.
    /// Safe to call repeatedly.
    void focus_lost();

    [[nodiscard]] bool focused() const;

    /// Requests mouse capture. Returns false when the surface is not focused.
    /// Capture is never granted in the background.
    [[nodiscard]] bool request_mouse_capture();

    /// Releases capture and every held key. Idempotent.
    void release_mouse_capture(CaptureReleaseReason reason);

    [[nodiscard]] bool mouse_captured() const;

    /// Why capture was last released. Empty until a release happened.
    [[nodiscard]] const std::optional<CaptureReleaseReason>& last_release_reason() const;

    [[nodiscard]] const InputStateTracker& tracker() const;
    [[nodiscard]] std::size_t held_key_count() const;

    /// Returns and clears the queued key actions. The caller sends these to the
    /// guest transport.
    [[nodiscard]] std::vector<InputAction> drain_actions();

    /// A keyboard event named by `logical_key_name`. Ignored while unfocused.
    InputDecision key(std::string logical_key, bool down, const Modifiers& held);

    /// A mouse button event. Buttons are forwarded while focused even when the
    /// cursor is free, because games may bind them without mouse look.
    InputDecision mouse_button(MouseButton button, bool down);

    /// Relative mouse movement. Forwarded only while focused and captured.
    /// A zero delta is not forwarded.
    InputDecision mouse_move(std::int32_t delta_x, std::int32_t delta_y);

    /// Wheel notches, positive meaning away from the user. Forwarded while
    /// focused; zero is not forwarded.
    InputDecision wheel(int notches);

private:
    void release_held_keys();

    CaptureShortcut shortcut_;
    InputStateTracker tracker_;
    bool focused_ = false;
    bool mouse_captured_ = false;
    bool shortcut_held_ = false;
    std::optional<CaptureReleaseReason> last_release_reason_;
};

} // namespace veldroid::gaming
