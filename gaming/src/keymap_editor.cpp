#include "veldroid/gaming/keymap_editor.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <utility>

namespace veldroid::gaming {
namespace {

constexpr std::size_t kMaxHistory = 100;
constexpr std::size_t kMaxKeyLength = 32;
constexpr std::size_t kMaxIdLength = 64;
constexpr double kMinControlSize = 0.01;
constexpr double kMinRepeatIntervalMs = 16.0;
constexpr double kMaxDeadZone = 0.9;

std::size_t first_error_index(const core::ValidationReport& report) {
    const auto& issues = report.issues();
    for (std::size_t index = 0; index < issues.size(); ++index) {
        if (issues[index].severity == core::Severity::Error) {
            return index;
        }
    }
    return issues.size();
}

std::string first_error(const core::ValidationReport& report) {
    const auto index = first_error_index(report);
    if (index >= report.issues().size()) {
        return {};
    }
    return report.issues()[index].message;
}

EditorChange make_change(bool applied, const KeymapProfile& profile) {
    EditorChange change;
    change.applied = applied;
    change.report = validate(profile);
    change.conflicts = find_key_conflicts(profile);
    return change;
}

std::optional<std::size_t> control_index(const KeymapProfile& profile,
                                         std::string_view id) {
    for (std::size_t index = 0; index < profile.controls.size(); ++index) {
        if (profile.controls[index].id == id) {
            return index;
        }
    }
    return std::nullopt;
}

bool is_valid_control_id(std::string_view id) {
    if (id.empty() || id.size() > kMaxIdLength) {
        return false;
    }
    for (const char ch : id) {
        const auto byte = static_cast<unsigned char>(ch);
        if (byte <= 0x20U || byte >= 0x7FU) {
            return false;
        }
    }
    return true;
}

bool is_known_role(std::string_view role) {
    constexpr std::string_view kRoles[] = {"primary", "secondary", "tertiary",
                                           "up",    "down",      "left",
                                           "right"};
    for (const auto candidate : kRoles) {
        if (role == candidate) {
            return true;
        }
    }
    return false;
}

std::string normalize_key(std::string text) {
    const auto is_space = [](char ch) {
        return ch == ' ' || ch == '\t' || ch == '\r' || ch == '\n';
    };

    std::size_t begin = 0;
    while (begin < text.size() && is_space(text[begin])) {
        ++begin;
    }
    std::size_t end = text.size();
    while (end > begin && is_space(text[end - 1])) {
        --end;
    }
    text = text.substr(begin, end - begin);

    for (char& ch : text) {
        if (ch >= 'a' && ch <= 'z') {
            ch = static_cast<char>(ch - 'a' + 'A');
        }
    }
    return text;
}

bool is_canonical_key(std::string_view key) {
    if (key.empty() || key.size() > kMaxKeyLength) {
        return false;
    }
    if (key.size() == 1) {
        const auto byte = static_cast<unsigned char>(key[0]);
        return byte > 0x20U && byte < 0x7FU;
    }
    for (const char ch : key) {
        if (!((ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9') || ch == '_')) {
            return false;
        }
    }
    return true;
}

bool is_finite(NormalizedPoint point) {
    return std::isfinite(point.x) && std::isfinite(point.y);
}

NormalizedPoint clamp_position(NormalizedPoint point) {
    return NormalizedPoint{std::clamp(point.x, 0.0, 1.0),
                           std::clamp(point.y, 0.0, 1.0)};
}

NormalizedPoint clamp_size(NormalizedPoint point) {
    return NormalizedPoint{std::clamp(point.x, kMinControlSize, 1.0),
                           std::clamp(point.y, kMinControlSize, 1.0)};
}

NormalizedPoint default_size(ControlType type) {
    switch (type) {
    case ControlType::Dpad:
        return NormalizedPoint{0.22, 0.22};
    case ControlType::Joystick:
        return NormalizedPoint{0.18, 0.18};
    case ControlType::Swipe:
        return NormalizedPoint{0.20, 0.12};
    default:
        return NormalizedPoint{0.08, 0.08};
    }
}

} // namespace

KeymapEditor::KeymapEditor(KeymapProfile profile)
    : profile_(std::move(profile)), saved_(profile_) {}

KeymapEditor KeymapEditor::with_default_layout(std::string game_id) {
    return KeymapEditor(default_fps_layout(std::move(game_id)));
}

const KeymapProfile& KeymapEditor::profile() const {
    return profile_;
}

const std::optional<std::string>& KeymapEditor::selected_id() const {
    return selected_id_;
}

std::optional<Control> KeymapEditor::selected_control() const {
    if (!selected_id_.has_value()) {
        return std::nullopt;
    }
    const auto index = control_index(profile_, *selected_id_);
    if (!index.has_value()) {
        return std::nullopt;
    }
    return profile_.controls[*index];
}

bool KeymapEditor::select(std::string_view id) {
    if (!control_index(profile_, id).has_value()) {
        return false;
    }
    selected_id_ = std::string(id);
    return true;
}

void KeymapEditor::clear_selection() {
    selected_id_.reset();
}

std::string KeymapEditor::unique_id(ControlType type) const {
    const std::string base = to_string(type);
    if (!control_index(profile_, base).has_value()) {
        return base;
    }
    for (std::size_t suffix = 2;; ++suffix) {
        const std::string candidate = base + "-" + std::to_string(suffix);
        if (!control_index(profile_, candidate).has_value()) {
            return candidate;
        }
    }
}

EditorChange KeymapEditor::add_control(ControlType type, NormalizedPoint position,
                                       std::string id) {
    Control control;
    control.type = type;
    control.id = id.empty() ? unique_id(type) : std::move(id);

    if (!is_valid_control_id(control.id)) {
        return reject("keymap.editor.control.id",
                      "Control ids must be 1-64 printable characters without whitespace.");
    }
    if (control_index(profile_, control.id).has_value()) {
        return reject("keymap.editor.control.id_duplicate",
                      "Control id '" + control.id + "' is already in use.");
    }
    if (!is_finite(position)) {
        return reject("keymap.editor.geometry",
                      "Control position must be a finite normalized coordinate.");
    }

    control.position = clamp_position(position);
    control.size = default_size(type);

    KeymapProfile next = profile_;
    const std::string new_id = control.id;
    next.controls.push_back(std::move(control));
    return commit(std::move(next), new_id);
}

EditorChange KeymapEditor::delete_control(std::string_view id) {
    const auto index = control_index(profile_, id);
    if (!index.has_value()) {
        return reject("keymap.editor.control.unknown",
                      "Control '" + std::string(id) + "' does not exist.");
    }

    KeymapProfile next = profile_;
    next.controls.erase(next.controls.begin() + static_cast<std::ptrdiff_t>(*index));

    std::optional<std::string> selection = selected_id_;
    if (selection.has_value() && *selection == id) {
        selection.reset();
    }
    return commit(std::move(next), std::move(selection));
}

EditorChange KeymapEditor::delete_selected() {
    if (!selected_id_.has_value()) {
        return reject("keymap.editor.selection.empty",
                      "Select a control before deleting it.");
    }
    const std::string id = *selected_id_;
    return delete_control(id);
}

EditorChange KeymapEditor::move_control(std::string_view id, NormalizedPoint position) {
    const auto index = control_index(profile_, id);
    if (!index.has_value()) {
        return reject("keymap.editor.control.unknown",
                      "Control '" + std::string(id) + "' does not exist.");
    }
    if (!is_finite(position)) {
        return reject("keymap.editor.geometry",
                      "Control position must be a finite normalized coordinate.");
    }

    KeymapProfile next = profile_;
    next.controls[*index].position = clamp_position(position);
    return commit(std::move(next), std::string(id), "move:" + std::string(id));
}

EditorChange KeymapEditor::resize_control(std::string_view id, NormalizedPoint size) {
    const auto index = control_index(profile_, id);
    if (!index.has_value()) {
        return reject("keymap.editor.control.unknown",
                      "Control '" + std::string(id) + "' does not exist.");
    }
    if (!is_finite(size)) {
        return reject("keymap.editor.geometry",
                      "Control size must be a finite normalized coordinate.");
    }

    KeymapProfile next = profile_;
    next.controls[*index].size = clamp_size(size);
    return commit(std::move(next), std::string(id), "resize:" + std::string(id));
}

EditorChange KeymapEditor::set_control_type(std::string_view id, ControlType type) {
    const auto index = control_index(profile_, id);
    if (!index.has_value()) {
        return reject("keymap.editor.control.unknown",
                      "Control '" + std::string(id) + "' does not exist.");
    }

    KeymapProfile next = profile_;
    next.controls[*index].type = type;
    return commit(std::move(next), std::string(id));
}

EditorChange KeymapEditor::assign_key(std::string_view id, std::string role,
                                      std::string key) {
    const auto index = control_index(profile_, id);
    if (!index.has_value()) {
        return reject("keymap.editor.control.unknown",
                      "Control '" + std::string(id) + "' does not exist.");
    }
    if (!is_known_role(role)) {
        return reject("keymap.editor.role",
                      "Unknown key role '" + role + "'.");
    }

    const std::string normalized = normalize_key(std::move(key));
    if (!normalized.empty() && !is_canonical_key(normalized)) {
        return reject("keymap.editor.key",
                      "Key names must be canonical (for example W, SPACE or MOUSE_LEFT).");
    }

    KeymapProfile next = profile_;
    Control& control = next.controls[*index];
    if (normalized.empty()) {
        control.bindings.erase(role);
    } else {
        control.bindings[role] = normalized;
    }
    return commit(std::move(next), std::string(id));
}

EditorChange KeymapEditor::clear_key(std::string_view id, std::string_view role) {
    return assign_key(id, std::string(role), {});
}

EditorChange KeymapEditor::set_control_options(std::string_view id,
                                               double repeat_interval_ms,
                                               double sensitivity, double dead_zone) {
    const auto index = control_index(profile_, id);
    if (!index.has_value()) {
        return reject("keymap.editor.control.unknown",
                      "Control '" + std::string(id) + "' does not exist.");
    }
    if (!std::isfinite(repeat_interval_ms) || !std::isfinite(sensitivity) ||
        !std::isfinite(dead_zone)) {
        return reject("keymap.editor.options",
                      "Control options must be finite numbers.");
    }
    if (repeat_interval_ms < kMinRepeatIntervalMs) {
        return reject("keymap.editor.repeat",
                      "Repeat interval must be at least 16 ms.");
    }
    if (sensitivity <= 0.0) {
        return reject("keymap.editor.sensitivity",
                      "Sensitivity must be greater than zero.");
    }
    if (dead_zone < 0.0 || dead_zone > kMaxDeadZone) {
        return reject("keymap.editor.dead_zone",
                      "Dead zone must be between 0 and 0.9.");
    }

    KeymapProfile next = profile_;
    Control& control = next.controls[*index];
    control.repeat_interval_ms = repeat_interval_ms;
    control.sensitivity = sensitivity;
    control.dead_zone = dead_zone;
    return commit(std::move(next), std::string(id));
}

EditorChange KeymapEditor::set_shooting_mode(ShootingMode mode) {
    mode.activation_key = normalize_key(std::move(mode.activation_key));
    mode.release_key = normalize_key(std::move(mode.release_key));

    if (!mode.activation_key.empty() && !is_canonical_key(mode.activation_key)) {
        return reject("keymap.editor.key",
                      "Shooting activation key must be canonical.");
    }
    if (!mode.release_key.empty() && !is_canonical_key(mode.release_key)) {
        return reject("keymap.editor.key",
                      "Shooting release key must be canonical.");
    }
    if (!std::isfinite(mode.sensitivity) || mode.sensitivity <= 0.0) {
        return reject("keymap.editor.sensitivity",
                      "Shooting sensitivity must be greater than zero.");
    }
    if (mode.enabled && mode.activation_key.empty()) {
        return reject("keymap.editor.shooting.activation",
                      "Shooting mode needs an activation key.");
    }

    KeymapProfile next = profile_;
    next.shooting_mode = std::move(mode);
    return commit(std::move(next), selected_id_);
}

EditorChange KeymapEditor::reset_to_defaults(std::string game_id) {
    return commit(default_fps_layout(std::move(game_id)), std::string("movement"));
}

EditorChange KeymapEditor::replace_profile(KeymapProfile profile) {
    return commit(std::move(profile), std::nullopt);
}

EditorChange KeymapEditor::import_json(std::string_view text, std::string* error) {
    std::string parse_error;
    auto parsed = parse_keymap(text, &parse_error);
    if (!parsed.has_value()) {
        if (error != nullptr) {
            *error = parse_error;
        }
        return reject("keymap.editor.import", parse_error);
    }

    EditorChange change = commit(std::move(*parsed), std::nullopt);
    if (error != nullptr) {
        if (change.applied) {
            error->clear();
        } else {
            *error = first_error(change.report);
        }
    }
    return change;
}

std::string KeymapEditor::export_json(bool pretty) const {
    return to_json_string(profile_, pretty);
}

bool KeymapEditor::can_undo() const {
    return !undo_.empty();
}

bool KeymapEditor::can_redo() const {
    return !redo_.empty();
}

EditorChange KeymapEditor::undo() {
    if (undo_.empty()) {
        return reject("keymap.editor.undo.empty", "There is nothing to undo.");
    }

    redo_.push_back(HistoryEntry{profile_, selected_id_});
    HistoryEntry entry = std::move(undo_.back());
    undo_.pop_back();

    profile_ = std::move(entry.profile);
    selected_id_ = std::move(entry.selected);
    last_merge_key_.clear();
    return make_change(true, profile_);
}

EditorChange KeymapEditor::redo() {
    if (redo_.empty()) {
        return reject("keymap.editor.redo.empty", "There is nothing to redo.");
    }

    undo_.push_back(HistoryEntry{profile_, selected_id_});
    HistoryEntry entry = std::move(redo_.back());
    redo_.pop_back();

    profile_ = std::move(entry.profile);
    selected_id_ = std::move(entry.selected);
    last_merge_key_.clear();
    return make_change(true, profile_);
}

void KeymapEditor::mark_saved() {
    saved_ = profile_;
}

bool KeymapEditor::dirty() const {
    return to_json_string(profile_, false) != to_json_string(saved_, false);
}

EditorChange KeymapEditor::revert_to_saved() {
    if (!dirty()) {
        return make_change(true, profile_);
    }

    std::optional<std::string> selection = selected_id_;
    if (selection.has_value() && !control_index(saved_, *selection).has_value()) {
        selection.reset();
    }
    return commit(saved_, std::move(selection));
}

core::ValidationReport KeymapEditor::validation() const {
    return validate(profile_);
}

std::vector<std::string> KeymapEditor::key_conflicts() const {
    return find_key_conflicts(profile_);
}

EditorChange KeymapEditor::commit(KeymapProfile next,
                                  std::optional<std::string> selection,
                                  std::string merge_key) {
    if (!validate(next).ok()) {
        return make_change(false, next);
    }

    if (to_json_string(profile_, false) == to_json_string(next, false)) {
        selected_id_ = std::move(selection);
        return make_change(true, profile_);
    }

    const bool merge =
        !merge_key.empty() && merge_key == last_merge_key_ && !undo_.empty();
    if (!merge) {
        undo_.push_back(HistoryEntry{profile_, selected_id_});
        if (undo_.size() > kMaxHistory) {
            undo_.erase(undo_.begin());
        }
    }

    redo_.clear();
    profile_ = std::move(next);
    selected_id_ = std::move(selection);
    last_merge_key_ = std::move(merge_key);
    return make_change(true, profile_);
}

EditorChange KeymapEditor::reject(std::string code, std::string message) const {
    EditorChange change = make_change(false, profile_);
    change.report.error(std::move(code), std::move(message));
    return change;
}

} // namespace veldroid::gaming
