#include "veldroid/gaming/keymap_editor.hpp"

#include <gtest/gtest.h>

#include <cmath>
#include <cstddef>
#include <limits>
#include <string>
#include <string_view>
#include <vector>

namespace gaming = veldroid::gaming;

namespace {

using gaming::Control;
using gaming::ControlType;
using gaming::EditorChange;
using gaming::KeymapEditor;
using gaming::KeymapProfile;
using gaming::NormalizedPoint;
using gaming::ShootingMode;

bool has_code(const veldroid::core::ValidationReport& report, std::string_view code) {
    for (const auto& issue : report.issues()) {
        if (issue.code == std::string(code)) {
            return true;
        }
    }
    return false;
}

const Control* find_control(const KeymapProfile& profile, std::string_view id) {
    for (const auto& control : profile.controls) {
        if (control.id == id) {
            return &control;
        }
    }
    return nullptr;
}

Control tap_control(std::string id = "tap") {
    Control control;
    control.id = std::move(id);
    control.type = ControlType::Tap;
    control.position = NormalizedPoint{0.5, 0.5};
    control.size = NormalizedPoint{0.08, 0.08};
    control.bindings = {{"primary", "SPACE"}};
    return control;
}

KeymapProfile single_control_profile() {
    KeymapProfile profile;
    profile.profile_name = "default";
    profile.controls.push_back(tap_control());
    return profile;
}

} // namespace

TEST(KeymapEditor, DefaultDraftIsCleanAndEmpty) {
    KeymapEditor editor;

    EXPECT_TRUE(editor.profile().controls.empty());
    EXPECT_FALSE(editor.selected_id().has_value());
    EXPECT_FALSE(editor.can_undo());
    EXPECT_FALSE(editor.can_redo());
    EXPECT_FALSE(editor.dirty());
    EXPECT_TRUE(editor.validation().ok());
}

TEST(KeymapEditor, DefaultLayoutStartsCleanAndUsable) {
    KeymapEditor editor = KeymapEditor::with_default_layout("com.example.game");

    EXPECT_EQ(editor.profile().game_id, "com.example.game");
    ASSERT_EQ(editor.profile().controls.size(), 7U);
    EXPECT_FALSE(editor.dirty());
    EXPECT_TRUE(editor.validation().ok());
    EXPECT_TRUE(editor.key_conflicts().empty());
}

TEST(KeymapEditor, AddControlGeneratesUniqueIdsAndSelectsTheNewControl) {
    KeymapEditor editor;

    const auto first = editor.add_control(ControlType::Tap);
    EXPECT_TRUE(first.applied);
    EXPECT_EQ(editor.profile().controls.size(), 1U);
    EXPECT_EQ(editor.profile().controls[0].id, "tap");
    EXPECT_EQ(editor.selected_id(), "tap");
    EXPECT_TRUE(has_code(first.report, "keymap.control.no_binding"));

    const auto second = editor.add_control(ControlType::Tap, NormalizedPoint{2.0, -1.0});
    EXPECT_TRUE(second.applied);
    ASSERT_EQ(editor.profile().controls.size(), 2U);
    EXPECT_EQ(editor.profile().controls[1].id, "tap-2");
    EXPECT_DOUBLE_EQ(editor.profile().controls[1].position.x, 1.0);
    EXPECT_DOUBLE_EQ(editor.profile().controls[1].position.y, 0.0);
    EXPECT_EQ(editor.selected_id(), "tap-2");
}

TEST(KeymapEditor, AddControlUsesTypeSpecificSizes) {
    KeymapEditor editor;

    ASSERT_TRUE(editor.add_control(ControlType::Dpad).applied);
    ASSERT_TRUE(editor.add_control(ControlType::Joystick).applied);
    ASSERT_TRUE(editor.add_control(ControlType::Swipe).applied);

    const auto* dpad = find_control(editor.profile(), "dpad");
    const auto* joystick = find_control(editor.profile(), "joystick");
    const auto* swipe = find_control(editor.profile(), "swipe");
    ASSERT_NE(dpad, nullptr);
    ASSERT_NE(joystick, nullptr);
    ASSERT_NE(swipe, nullptr);

    EXPECT_DOUBLE_EQ(dpad->size.x, 0.22);
    EXPECT_DOUBLE_EQ(joystick->size.x, 0.18);
    EXPECT_DOUBLE_EQ(swipe->size.x, 0.20);
    EXPECT_DOUBLE_EQ(swipe->size.y, 0.12);
}

TEST(KeymapEditor, AddControlRejectsDuplicateAndInvalidIds) {
    KeymapEditor editor;
    ASSERT_TRUE(editor.add_control(ControlType::Tap, NormalizedPoint{0.5, 0.5}, "jump").applied);

    const auto duplicate = editor.add_control(ControlType::Tap, NormalizedPoint{0.5, 0.5}, "jump");
    EXPECT_FALSE(duplicate.applied);
    EXPECT_TRUE(has_code(duplicate.report, "keymap.editor.control.id_duplicate"));
    EXPECT_EQ(editor.profile().controls.size(), 1U);

    const auto invalid = editor.add_control(ControlType::Tap, NormalizedPoint{0.5, 0.5}, "has space");
    EXPECT_FALSE(invalid.applied);
    EXPECT_TRUE(has_code(invalid.report, "keymap.editor.control.id"));
    EXPECT_EQ(editor.profile().controls.size(), 1U);
}

TEST(KeymapEditor, AddControlRejectsNonFiniteGeometry) {
    KeymapEditor editor;
    const auto change = editor.add_control(
        ControlType::Tap, NormalizedPoint{std::numeric_limits<double>::quiet_NaN(), 0.5});

    EXPECT_FALSE(change.applied);
    EXPECT_TRUE(has_code(change.report, "keymap.editor.geometry"));
    EXPECT_TRUE(editor.profile().controls.empty());
    EXPECT_FALSE(editor.can_undo());
}

TEST(KeymapEditor, MoveClampsAndCollapsesConsecutiveMovesIntoOneUndoStep) {
    KeymapEditor editor(single_control_profile());

    ASSERT_TRUE(editor.move_control("tap", NormalizedPoint{0.2, 0.3}).applied);
    ASSERT_TRUE(editor.move_control("tap", NormalizedPoint{0.4, 0.5}).applied);
    const auto last = editor.move_control("tap", NormalizedPoint{-2.0, 2.0});
    ASSERT_TRUE(last.applied);

    const auto* control = find_control(editor.profile(), "tap");
    ASSERT_NE(control, nullptr);
    EXPECT_DOUBLE_EQ(control->position.x, 0.0);
    EXPECT_DOUBLE_EQ(control->position.y, 1.0);

    ASSERT_TRUE(editor.can_undo());
    ASSERT_TRUE(editor.undo().applied);
    control = find_control(editor.profile(), "tap");
    ASSERT_NE(control, nullptr);
    EXPECT_DOUBLE_EQ(control->position.x, 0.5);
    EXPECT_DOUBLE_EQ(control->position.y, 0.5);
    EXPECT_FALSE(editor.can_undo());
}

TEST(KeymapEditor, ResizeClampsToTheMinimumAndOne) {
    KeymapEditor editor(single_control_profile());

    ASSERT_TRUE(editor.resize_control("tap", NormalizedPoint{0.3, 0.8}).applied);
    ASSERT_TRUE(editor.resize_control("tap", NormalizedPoint{0.001, 2.0}).applied);

    const auto* control = find_control(editor.profile(), "tap");
    ASSERT_NE(control, nullptr);
    EXPECT_DOUBLE_EQ(control->size.x, 0.01);
    EXPECT_DOUBLE_EQ(control->size.y, 1.0);

    ASSERT_TRUE(editor.undo().applied);
    control = find_control(editor.profile(), "tap");
    ASSERT_NE(control, nullptr);
    EXPECT_DOUBLE_EQ(control->size.x, 0.08);
    EXPECT_DOUBLE_EQ(control->size.y, 0.08);
}

TEST(KeymapEditor, DeleteClearsSelectionAndIsUndoable) {
    KeymapEditor editor;
    ASSERT_TRUE(editor.add_control(ControlType::Tap).applied);
    ASSERT_EQ(editor.selected_id(), "tap");

    const auto change = editor.delete_selected();
    EXPECT_TRUE(change.applied);
    EXPECT_TRUE(editor.profile().controls.empty());
    EXPECT_FALSE(editor.selected_id().has_value());

    ASSERT_TRUE(editor.undo().applied);
    ASSERT_EQ(editor.profile().controls.size(), 1U);
    EXPECT_EQ(editor.selected_id(), "tap");
}

TEST(KeymapEditor, DeleteUnknownControlIsRejected) {
    KeymapEditor editor(single_control_profile());
    const auto change = editor.delete_control("missing");

    EXPECT_FALSE(change.applied);
    EXPECT_TRUE(has_code(change.report, "keymap.editor.control.unknown"));
    EXPECT_EQ(editor.profile().controls.size(), 1U);
    EXPECT_FALSE(editor.can_undo());
}

TEST(KeymapEditor, AssignKeyNormalizesAndClearRemovesTheRole) {
    KeymapEditor editor(single_control_profile());

    const auto assigned = editor.assign_key("tap", "primary", "  space  ");
    EXPECT_TRUE(assigned.applied);
    const auto* control = find_control(editor.profile(), "tap");
    ASSERT_NE(control, nullptr);
    ASSERT_EQ(control->bindings.count("primary"), 1U);
    EXPECT_EQ(control->bindings.at("primary"), "SPACE");

    const auto cleared = editor.clear_key("tap", "primary");
    EXPECT_TRUE(cleared.applied);
    control = find_control(editor.profile(), "tap");
    ASSERT_NE(control, nullptr);
    EXPECT_TRUE(control->bindings.empty());
    EXPECT_TRUE(has_code(cleared.report, "keymap.control.no_binding"));
}

TEST(KeymapEditor, AssignKeyRejectsUnknownRolesAndMalformedNames) {
    KeymapEditor editor(single_control_profile());

    const auto role = editor.assign_key("tap", "trigger", "W");
    EXPECT_FALSE(role.applied);
    EXPECT_TRUE(has_code(role.report, "keymap.editor.role"));

    const auto key = editor.assign_key("tap", "primary", "MOUSE LEFT");
    EXPECT_FALSE(key.applied);
    EXPECT_TRUE(has_code(key.report, "keymap.editor.key"));
    EXPECT_FALSE(editor.can_undo());
}

TEST(KeymapEditor, DuplicateAssignmentIsAllowedButConflictsAreVisible) {
    KeymapProfile profile;
    profile.profile_name = "default";
    profile.controls.push_back(tap_control("first"));
    profile.controls.push_back(tap_control("second"));
    KeymapEditor editor(profile);

    const auto change = editor.assign_key("second", "primary", "SPACE");

    EXPECT_TRUE(change.applied);
    ASSERT_EQ(change.conflicts.size(), 1U);
    EXPECT_NE(change.conflicts[0].find("SPACE"), std::string::npos);
    EXPECT_TRUE(has_code(change.report, "keymap.conflict"));
}

TEST(KeymapEditor, ControlOptionsRejectImpossibleValues) {
    KeymapEditor editor(single_control_profile());

    EXPECT_TRUE(has_code(editor.set_control_options("tap", 15.0, 1.0, 0.1).report,
                         "keymap.editor.repeat"));
    EXPECT_TRUE(has_code(editor.set_control_options("tap", 100.0, 0.0, 0.1).report,
                         "keymap.editor.sensitivity"));
    EXPECT_TRUE(has_code(editor.set_control_options("tap", 100.0, 1.0, 1.0).report,
                         "keymap.editor.dead_zone"));
    EXPECT_FALSE(editor.can_undo());

    const auto applied = editor.set_control_options("tap", 120.0, 1.3, 0.2);
    EXPECT_TRUE(applied.applied);
    const auto* control = find_control(editor.profile(), "tap");
    ASSERT_NE(control, nullptr);
    EXPECT_DOUBLE_EQ(control->repeat_interval_ms, 120.0);
    EXPECT_DOUBLE_EQ(control->sensitivity, 1.3);
    EXPECT_DOUBLE_EQ(control->dead_zone, 0.2);
}

TEST(KeymapEditor, SetControlTypeKeepsTheControlSelected) {
    KeymapEditor editor(single_control_profile());

    const auto change = editor.set_control_type("tap", ControlType::Joystick);
    EXPECT_TRUE(change.applied);
    const auto* control = find_control(editor.profile(), "tap");
    ASSERT_NE(control, nullptr);
    EXPECT_EQ(control->type, ControlType::Joystick);
    EXPECT_EQ(editor.selected_id(), "tap");
}

TEST(KeymapEditor, ShootingModeNormalizesKeysAndRejectsInvalidModes) {
    KeymapEditor editor = KeymapEditor::with_default_layout("com.example.game");

    ShootingMode mode;
    mode.enabled = true;
    mode.activation_key = " f2 ";
    mode.release_key = " esc ";
    mode.sensitivity = 0.8;
    const auto changed = editor.set_shooting_mode(mode);
    EXPECT_TRUE(changed.applied);
    EXPECT_EQ(editor.profile().shooting_mode.activation_key, "F2");
    EXPECT_EQ(editor.profile().shooting_mode.release_key, "ESC");

    mode.activation_key = "ESC";
    mode.release_key = "ESC";
    const auto equal = editor.set_shooting_mode(mode);
    EXPECT_FALSE(equal.applied);
    EXPECT_TRUE(has_code(equal.report, "keymap.shooting.keys_equal"));

    mode.activation_key = "";
    const auto empty = editor.set_shooting_mode(mode);
    EXPECT_FALSE(empty.applied);
    EXPECT_TRUE(has_code(empty.report, "keymap.editor.shooting.activation"));

    mode.activation_key = "F1";
    mode.release_key = "ESC";
    mode.sensitivity = 0.0;
    const auto sensitivity = editor.set_shooting_mode(mode);
    EXPECT_FALSE(sensitivity.applied);
    EXPECT_TRUE(has_code(sensitivity.report, "keymap.editor.sensitivity"));
}

TEST(KeymapEditor, ResetToDefaultsReplacesTheDraftAndIsUndoable) {
    KeymapEditor editor(single_control_profile());

    const auto change = editor.reset_to_defaults("com.example.game");
    EXPECT_TRUE(change.applied);
    EXPECT_EQ(editor.profile().game_id, "com.example.game");
    EXPECT_EQ(editor.profile().controls.size(), 7U);
    EXPECT_EQ(editor.selected_id(), "movement");
    EXPECT_TRUE(editor.validation().ok());

    ASSERT_TRUE(editor.undo().applied);
    ASSERT_EQ(editor.profile().controls.size(), 1U);
    EXPECT_EQ(editor.profile().controls[0].id, "tap");
}

TEST(KeymapEditor, ExportImportRoundTrips) {
    KeymapEditor original = KeymapEditor::with_default_layout("com.example.game");
    const std::string document = original.export_json(false);

    KeymapEditor imported;
    std::string error = "not cleared";
    const auto change = imported.import_json(document, &error);

    EXPECT_TRUE(change.applied);
    EXPECT_TRUE(error.empty());
    EXPECT_EQ(imported.export_json(false), document);
    EXPECT_TRUE(imported.dirty());

    imported.mark_saved();
    EXPECT_FALSE(imported.dirty());
}

TEST(KeymapEditor, ImportRejectsMalformedAndInvalidDocumentsWithoutChangingState) {
    KeymapEditor editor(single_control_profile());
    const std::string before = editor.export_json(false);

    std::string parse_error;
    const auto malformed = editor.import_json("{not json", &parse_error);
    EXPECT_FALSE(malformed.applied);
    EXPECT_FALSE(parse_error.empty());
    EXPECT_EQ(editor.export_json(false), before);

    const std::string invalid =
        R"({"schema_version":1,"profile_name":"default","shooting_mode":{"enabled":true,"activation_key":"ESC","release_key":"ESC"},"controls":[]})";
    std::string validation_error;
    const auto rejected = editor.import_json(invalid, &validation_error);
    EXPECT_FALSE(rejected.applied);
    EXPECT_FALSE(validation_error.empty());
    EXPECT_EQ(editor.export_json(false), before);
    EXPECT_FALSE(editor.can_undo());
}

TEST(KeymapEditor, UndoRedoWalksTheHistoryAndANewEditClearsRedo) {
    KeymapEditor editor;

    ASSERT_TRUE(editor.add_control(ControlType::Tap).applied);
    ASSERT_TRUE(editor.move_control("tap", NormalizedPoint{0.2, 0.2}).applied);
    ASSERT_TRUE(editor.assign_key("tap", "primary", "W").applied);
    ASSERT_EQ(editor.profile().controls.size(), 1U);

    ASSERT_TRUE(editor.undo().applied);
    EXPECT_TRUE(editor.can_redo());
    const auto* after_key_undo = find_control(editor.profile(), "tap");
    ASSERT_NE(after_key_undo, nullptr);
    EXPECT_TRUE(after_key_undo->bindings.empty());
    EXPECT_DOUBLE_EQ(after_key_undo->position.x, 0.2);

    ASSERT_TRUE(editor.undo().applied);
    const auto* after_move_undo = find_control(editor.profile(), "tap");
    ASSERT_NE(after_move_undo, nullptr);
    EXPECT_DOUBLE_EQ(after_move_undo->position.x, 0.5);

    ASSERT_TRUE(editor.undo().applied);
    EXPECT_TRUE(editor.profile().controls.empty());
    EXPECT_FALSE(editor.can_undo());
    EXPECT_TRUE(editor.can_redo());

    ASSERT_TRUE(editor.redo().applied);
    ASSERT_EQ(editor.profile().controls.size(), 1U);

    const auto decision = editor.redo();
    EXPECT_TRUE(decision.applied);
    const auto* after_redo = find_control(editor.profile(), "tap");
    ASSERT_NE(after_redo, nullptr);
    EXPECT_DOUBLE_EQ(after_redo->position.x, 0.2);

    ASSERT_TRUE(editor.undo().applied);
    ASSERT_TRUE(editor.add_control(ControlType::Tap).applied);
    EXPECT_FALSE(editor.can_redo());
}

TEST(KeymapEditor, EmptyUndoAndRedoAreRejectedWithAnExplanation) {
    KeymapEditor editor;

    const auto undo = editor.undo();
    EXPECT_FALSE(undo.applied);
    EXPECT_TRUE(has_code(undo.report, "keymap.editor.undo.empty"));

    const auto redo = editor.redo();
    EXPECT_FALSE(redo.applied);
    EXPECT_TRUE(has_code(redo.report, "keymap.editor.redo.empty"));
}

TEST(KeymapEditor, MarkSavedTracksDirtyAndRevertDiscardsUnsavedChanges) {
    KeymapEditor editor(single_control_profile());
    editor.mark_saved();

    ASSERT_FALSE(editor.dirty());
    ASSERT_TRUE(editor.move_control("tap", NormalizedPoint{0.9, 0.9}).applied);
    EXPECT_TRUE(editor.dirty());

    const auto reverted = editor.revert_to_saved();
    EXPECT_TRUE(reverted.applied);
    EXPECT_FALSE(editor.dirty());
    const auto* control = find_control(editor.profile(), "tap");
    ASSERT_NE(control, nullptr);
    EXPECT_DOUBLE_EQ(control->position.x, 0.5);
    EXPECT_DOUBLE_EQ(control->position.y, 0.5);

    EXPECT_TRUE(editor.can_undo());
    ASSERT_TRUE(editor.undo().applied);
    EXPECT_TRUE(editor.dirty());
}

TEST(KeymapEditor, SelectingAnUnknownIdKeepsTheCurrentSelection) {
    KeymapEditor editor;
    ASSERT_TRUE(editor.add_control(ControlType::Tap).applied);

    EXPECT_FALSE(editor.select("missing"));
    EXPECT_EQ(editor.selected_id(), "tap");
    editor.clear_selection();
    EXPECT_FALSE(editor.selected_id().has_value());
}

TEST(KeymapEditor, HistoryIsBoundedButTheProfileKeepsEveryControl) {
    KeymapEditor editor;
    for (int index = 0; index < 120; ++index) {
        ASSERT_TRUE(editor.add_control(ControlType::Tap).applied);
    }

    std::size_t undo_count = 0;
    while (editor.can_undo()) {
        ASSERT_TRUE(editor.undo().applied);
        ++undo_count;
    }

    EXPECT_EQ(undo_count, 100U);
    EXPECT_EQ(editor.profile().controls.size(), 20U);
}
