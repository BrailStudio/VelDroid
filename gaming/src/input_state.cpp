#include "veldroid/gaming/input_state.hpp"

#include <algorithm>

namespace veldroid::gaming {

void InputStateTracker::key_down(std::string key) {
    if (key.empty() || is_down(key)) {
        return;
    }
    held_.push_back(key);
    pending_.push_back(InputAction{InputActionType::KeyDown, std::move(key)});
}

void InputStateTracker::key_up(std::string_view key) {
    const auto it = std::find(held_.begin(), held_.end(), key);
    if (it == held_.end()) {
        return;
    }
    pending_.push_back(InputAction{InputActionType::KeyUp, *it});
    held_.erase(it);
}

void InputStateTracker::focus_lost() {
    for (const auto& key : held_) {
        pending_.push_back(InputAction{InputActionType::KeyUp, key});
    }
    held_.clear();
}

bool InputStateTracker::is_down(std::string_view key) const {
    return std::find(held_.begin(), held_.end(), key) != held_.end();
}

std::size_t InputStateTracker::held_count() const {
    return held_.size();
}

std::vector<InputAction> InputStateTracker::drain_actions() {
    std::vector<InputAction> actions;
    actions.swap(pending_);
    return actions;
}

const std::vector<InputAction>& InputStateTracker::pending_actions() const {
    return pending_;
}

} // namespace veldroid::gaming
