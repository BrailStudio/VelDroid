#pragma once

#include "veldroid/gaming/keymap_profile.hpp"

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace veldroid::gaming {

/// Result of one editor operation.
///
/// `applied` is false when the edit was rejected. A rejected edit never changes
/// the profile or the history. `report` carries validation findings for the
/// resulting (or attempted) profile; `conflicts` is the exact output of
/// `find_key_conflicts` so the UI never needs to re-implement conflict text.
struct EditorChange {
    bool applied = false;
    core::ValidationReport report;
    std::vector<std::string> conflicts;
};

/// Editable draft of a `KeymapProfile`.
///
/// The editor is deliberately platform independent and owns no file or Qt
/// object. The shell keeps one draft per game, renders the normalized controls,
/// calls these methods from gestures and forms, and persists the result only
/// after `validation().ok()` and `dirty()` are considered.
///
/// Geometry is clamped to the normalized screen instead of being rejected, so a
/// drag at the edge cannot corrupt a profile. Invalid keys, unknown roles,
/// unknown ids, impossible option values and profiles with validation errors are
/// rejected without changing state. Duplicate key assignments are allowed but
/// surfaced as warnings and conflicts, matching `docs/keymapping-format.md`:
/// intentional layering is a user choice, not a parse error.
class KeymapEditor {
public:
    KeymapEditor() = default;
    explicit KeymapEditor(KeymapProfile profile);

    [[nodiscard]] static KeymapEditor with_default_layout(std::string game_id = {});

    [[nodiscard]] const KeymapProfile& profile() const;
    [[nodiscard]] const std::optional<std::string>& selected_id() const;
    [[nodiscard]] std::optional<Control> selected_control() const;

    /// Selects an existing control. Returns false and keeps the old selection
    /// when the id is unknown.
    bool select(std::string_view id);
    void clear_selection();

    /// Adds a control with an empty binding map. An empty id is generated from
    /// the type (`tap`, `tap-2`, ...). The new control is selected.
    EditorChange add_control(ControlType type,
                             NormalizedPoint position = NormalizedPoint{0.5, 0.5},
                             std::string id = {});

    EditorChange delete_control(std::string_view id);
    EditorChange delete_selected();

    /// Moves the control centre. Values outside 0..1 are clamped. Consecutive
    /// moves of one control collapse into a single undo step.
    EditorChange move_control(std::string_view id, NormalizedPoint position);

    /// Sets the normalized width/height. Values are clamped to 0.01..1.
    /// Consecutive resizes of one control collapse into a single undo step.
    /// For a swipe this is also the travel distance.
    EditorChange resize_control(std::string_view id, NormalizedPoint size);

    EditorChange set_control_type(std::string_view id, ControlType type);

    /// Assigns a canonical key name to a role (`primary`, `secondary`,
    /// `tertiary`, `up`, `down`, `left`, `right`). The name is trimmed and
    /// uppercased. An empty name clears the role.
    EditorChange assign_key(std::string_view id, std::string role, std::string key);
    EditorChange clear_key(std::string_view id, std::string_view role);

    /// Sets repeat interval, sensitivity and dead zone together. Values outside
    /// the documented ranges are rejected rather than stored.
    EditorChange set_control_options(std::string_view id, double repeat_interval_ms,
                                     double sensitivity, double dead_zone);

    EditorChange set_shooting_mode(ShootingMode mode);

    /// Replaces the draft with `default_fps_layout()`, the same layout the core
    /// ships. Undoable.
    EditorChange reset_to_defaults(std::string game_id = {});

    /// Replaces the draft after validation. Used by load, reset and the shell.
    EditorChange replace_profile(KeymapProfile profile);

    /// Parses a schema-1 document and replaces the draft only when parsing and
    /// validation both succeed. `error` receives a message on failure.
    EditorChange import_json(std::string_view text, std::string* error);
    [[nodiscard]] std::string export_json(bool pretty = true) const;

    [[nodiscard]] bool can_undo() const;
    [[nodiscard]] bool can_redo() const;
    EditorChange undo();
    EditorChange redo();

    /// Marks the current draft as the last saved state.
    void mark_saved();
    [[nodiscard]] bool dirty() const;

    /// Discards unsaved changes. The revert itself is undoable.
    EditorChange revert_to_saved();

    [[nodiscard]] core::ValidationReport validation() const;
    [[nodiscard]] std::vector<std::string> key_conflicts() const;

private:
    struct HistoryEntry {
        KeymapProfile profile;
        std::optional<std::string> selected;
    };

    EditorChange commit(KeymapProfile next, std::optional<std::string> selection,
                        std::string merge_key = {});
    [[nodiscard]] EditorChange reject(std::string code, std::string message) const;
    [[nodiscard]] std::string unique_id(ControlType type) const;

    KeymapProfile profile_;
    KeymapProfile saved_;
    std::optional<std::string> selected_id_;
    std::vector<HistoryEntry> undo_;
    std::vector<HistoryEntry> redo_;
    std::string last_merge_key_;
};

} // namespace veldroid::gaming
