#pragma once

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

namespace veldroid::gaming {

enum class InputActionType {
    KeyDown,
    KeyUp,
};

struct InputAction {
    InputActionType type = InputActionType::KeyDown;
    std::string key;
};

/// Tracks pressed logical keys so that focus loss can never leave a key stuck
/// in the Android guest. Deliberately platform independent: the Windows raw
/// input layer feeds it, and a transport layer drains the resulting actions.
class InputStateTracker {
public:
    /// Presses a key. Repeated down events (auto-repeat) are ignored so the
    /// guest does not receive duplicate presses.
    void key_down(std::string key);

    /// Releases a key. Ignored when the key is not currently held.
    void key_up(std::string_view key);

    /// Emits a KeyUp for every held key and clears the state. Must be called on
    /// focus loss, session end and capture release.
    void focus_lost();

    [[nodiscard]] bool is_down(std::string_view key) const;
    [[nodiscard]] std::size_t held_count() const;

    /// Returns and clears the queued actions in emission order.
    [[nodiscard]] std::vector<InputAction> drain_actions();

    [[nodiscard]] const std::vector<InputAction>& pending_actions() const;

private:
    std::vector<std::string> held_;
    std::vector<InputAction> pending_;
};

} // namespace veldroid::gaming
