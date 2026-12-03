#include "veldroid/gaming/keymap_profile.hpp"

#include <gtest/gtest.h>

using veldroid::gaming::Control;
using veldroid::gaming::ControlType;
using veldroid::gaming::KeymapProfile;
using veldroid::gaming::NormalizedPoint;
using veldroid::gaming::default_fps_layout;
using veldroid::gaming::find_key_conflicts;
using veldroid::gaming::parse_keymap;
using veldroid::gaming::to_json_string;
using veldroid::gaming::to_pixels;
using veldroid::gaming::validate;

namespace {

constexpr const char* kPrdExample = R"json({
  "schema_version": 1,
  "game_id": "com.example.game",
  "profile_name": "default",
  "shooting_mode": {
    "enabled": true,
    "activation_key": "F1",
    "release_key": "ESC",
    "sensitivity": 0.65
  },
  "controls": [
    {
      "id": "movement",
      "type": "dpad",
      "keys": { "up": "W", "down": "S", "left": "A", "right": "D" },
      "x": 0.15,
      "y": 0.78
    },
    {
      "id": "jump",
      "type": "tap",
      "key": "SPACE",
      "x": 0.82,
      "y": 0.84
    }
  ]
})json";

Control tap(std::string id, double x, double y, std::string key) {
    Control control;
    control.id = std::move(id);
    control.type = ControlType::Tap;
    control.position = NormalizedPoint{x, y};
    control.bindings["primary"] = std::move(key);
    return control;
}

} // namespace

TEST(KeymapProfile, ParsesPrdExample) {
    std::string error;
    const auto profile = parse_keymap(kPrdExample, &error);
    ASSERT_TRUE(profile.has_value()) << error;

    EXPECT_EQ(profile->game_id, "com.example.game");
    ASSERT_EQ(profile->controls.size(), 2U);
    EXPECT_EQ(profile->controls[0].type, ControlType::Dpad);
    EXPECT_EQ(profile->controls[0].bindings.at("up"), "W");
    EXPECT_EQ(profile->controls[0].bindings.at("right"), "D");
    EXPECT_EQ(profile->controls[1].bindings.at("primary"), "SPACE");
    EXPECT_DOUBLE_EQ(profile->controls[1].position.x, 0.82);
    EXPECT_TRUE(profile->shooting_mode.enabled);
}

TEST(KeymapProfile, PrdExampleValidatesCleanly) {
    std::string error;
    const auto profile = parse_keymap(kPrdExample, &error);
    ASSERT_TRUE(profile.has_value()) << error;

    const auto report = validate(*profile);
    for (const auto& issue : report.issues()) {
        EXPECT_NE(issue.severity, veldroid::core::Severity::Error) << issue.message;
    }
}

TEST(KeymapProfile, RoundTripsThroughJson) {
    std::string error;
    const auto original = parse_keymap(kPrdExample, &error);
    ASSERT_TRUE(original.has_value()) << error;

    const auto reparsed = parse_keymap(to_json_string(*original), &error);
    ASSERT_TRUE(reparsed.has_value()) << error;
    ASSERT_EQ(reparsed->controls.size(), original->controls.size());
    EXPECT_EQ(reparsed->controls[0].bindings, original->controls[0].bindings);
    EXPECT_DOUBLE_EQ(reparsed->controls[1].position.y, 0.84);
}

TEST(KeymapProfile, RejectsUnknownControlType) {
    std::string error;
    const std::string document = R"({
        "schema_version": 1,
        "controls": [{ "id": "a", "type": "teleport", "x": 0.5, "y": 0.5 }]
    })";

    const auto profile = parse_keymap(document, &error);
    EXPECT_FALSE(profile.has_value());
    EXPECT_NE(error.find("Unsupported"), std::string::npos);
}

TEST(KeymapProfile, RejectsNewerSchema) {
    std::string error;
    const auto profile = parse_keymap(R"({"schema_version": 7, "controls": []})", &error);
    EXPECT_FALSE(profile.has_value());
    EXPECT_NE(error.find("newer"), std::string::npos);
}

TEST(KeymapProfile, ReportsDuplicateIds) {
    KeymapProfile profile;
    profile.controls.push_back(tap("same", 0.5, 0.5, "Q"));
    profile.controls.push_back(tap("same", 0.4, 0.4, "E"));

    const auto report = validate(profile);
    EXPECT_FALSE(report.ok());
}

TEST(KeymapProfile, ReportsOutOfRangeCoordinates) {
    KeymapProfile profile;
    profile.controls.push_back(tap("outside", 1.4, -0.2, "Q"));

    const auto report = validate(profile);
    EXPECT_FALSE(report.ok());
}

TEST(KeymapProfile, DetectsConflictingBindings) {
    KeymapProfile profile;
    profile.controls.push_back(tap("one", 0.2, 0.2, "W"));
    profile.controls.push_back(tap("two", 0.6, 0.6, "W"));

    const auto conflicts = find_key_conflicts(profile);
    ASSERT_EQ(conflicts.size(), 1U);
    EXPECT_NE(conflicts.front().find("'W'"), std::string::npos);
    EXPECT_TRUE(validate(profile).has_warnings());
}

TEST(KeymapProfile, ReportsIncompleteDpad) {
    KeymapProfile profile;
    Control dpad;
    dpad.id = "move";
    dpad.type = ControlType::Dpad;
    dpad.bindings = {{"up", "W"}};
    profile.controls.push_back(dpad);

    const auto report = validate(profile);
    EXPECT_TRUE(report.has_warnings());
}

TEST(KeymapProfile, ScalesNormalizedCoordinates) {
    const Control control = tap("jump", 0.5, 0.25, "SPACE");
    const auto pixel = to_pixels(control, 1920, 1080);

    EXPECT_DOUBLE_EQ(pixel.x, 960.0);
    EXPECT_DOUBLE_EQ(pixel.y, 270.0);
}

TEST(KeymapProfile, DefaultFpsLayoutIsValidAndUsesStandardKeys) {
    const auto profile = default_fps_layout("com.example.shooter");
    const auto report = validate(profile);

    EXPECT_TRUE(report.ok());
    EXPECT_EQ(profile.controls.front().bindings.at("up"), "W");
    EXPECT_TRUE(profile.shooting_mode.enabled);
    EXPECT_EQ(profile.shooting_mode.release_key, "ESC");

    const auto conflicts = find_key_conflicts(profile);
    EXPECT_TRUE(conflicts.empty());
}
