#include "veldroid/gaming/game_profile.hpp"

#include <gtest/gtest.h>

using veldroid::gaming::CompatibilityStatus;
using veldroid::gaming::GameProfile;
using veldroid::gaming::parse_game_profile;
using veldroid::gaming::to_json_string;
using veldroid::gaming::validate;

namespace {

GameProfile usable_profile() {
    GameProfile profile;
    profile.package_id = "com.example.shooter";
    profile.display_name = "Example Shooter";
    profile.keymap_profile = "fps-default";
    profile.last_tested_version = "0.1.0";
    profile.compatibility = CompatibilityStatus::PartiallyTested;
    profile.known_issues = {"HUD text is slightly blurry at 1280x720."};
    return profile;
}

} // namespace

TEST(GameProfile, RoundTripsThroughJson) {
    const GameProfile original = usable_profile();
    std::string error;
    const auto parsed = parse_game_profile(to_json_string(original), &error);

    ASSERT_TRUE(parsed.has_value()) << error;
    EXPECT_EQ(parsed->package_id, original.package_id);
    EXPECT_EQ(parsed->compatibility, original.compatibility);
    ASSERT_EQ(parsed->known_issues.size(), 1U);
    EXPECT_EQ(parsed->keymap_profile, "fps-default");
}

TEST(GameProfile, DefaultsToUnverifiedCompatibility) {
    const std::string document = R"({
        "schema_version": 1,
        "package_id": "com.example.app",
        "display_name": "Example"
    })";

    std::string error;
    const auto parsed = parse_game_profile(document, &error);
    ASSERT_TRUE(parsed.has_value()) << error;
    EXPECT_EQ(parsed->compatibility, CompatibilityStatus::Unverified);
}

TEST(GameProfile, RejectsInvalidPackageId) {
    GameProfile profile = usable_profile();
    profile.package_id = "not a package";

    const auto report = validate(profile);
    EXPECT_FALSE(report.ok());
}

TEST(GameProfile, WarnsWhenTestedWithoutVersion) {
    GameProfile profile = usable_profile();
    profile.compatibility = CompatibilityStatus::Tested;
    profile.last_tested_version.clear();

    const auto report = validate(profile);
    EXPECT_TRUE(report.ok());
    EXPECT_TRUE(report.has_warnings());
}

TEST(GameProfile, WarnsWhenIncompatibleWithoutReason) {
    GameProfile profile = usable_profile();
    profile.compatibility = CompatibilityStatus::Incompatible;
    profile.known_issues.clear();

    const auto report = validate(profile);
    EXPECT_TRUE(report.has_warnings());
}

TEST(GameProfile, RejectsNewerSchema) {
    std::string error;
    const auto parsed = parse_game_profile(
        R"({"schema_version": 42, "package_id": "a.b", "display_name": "X"})", &error);
    EXPECT_FALSE(parsed.has_value());
    EXPECT_NE(error.find("newer"), std::string::npos);
}

TEST(GameProfile, RejectsUnknownCompatibilityStatus) {
    std::string error;
    const auto parsed = parse_game_profile(
        R"({"schema_version": 1, "package_id": "a.b", "display_name": "X", "compatibility": "perfect"})",
        &error);
    EXPECT_FALSE(parsed.has_value());
}
