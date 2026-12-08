#pragma once

#include "veldroid/core/performance_preset.hpp"
#include "veldroid/core/validation.hpp"

#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace veldroid::gaming {

enum class CompatibilityStatus {
    Unverified,
    Tested,
    PartiallyTested,
    Incompatible,
};

[[nodiscard]] std::string to_string(CompatibilityStatus status);
[[nodiscard]] std::optional<CompatibilityStatus> compatibility_status_from_string(std::string_view value);

/// Product-level record for a game, separate from the per-instance keymap.
/// Compatibility must be earned by testing; the default is Unverified.
struct GameProfile {
    static constexpr int kSchemaVersion = 1;

    int schema_version = kSchemaVersion;
    std::string package_id;
    std::string display_name;
    core::PerformancePreset preset = core::PerformancePreset::Medium;
    int width = 1280;
    int height = 720;
    int fps_target = 60;
    std::string keymap_profile = "default";
    std::string renderer_preference = "auto";
    std::vector<std::string> known_issues;
    std::string last_tested_version;
    CompatibilityStatus compatibility = CompatibilityStatus::Unverified;
};

[[nodiscard]] std::string to_json_string(const GameProfile& profile, bool pretty = true);
[[nodiscard]] std::optional<GameProfile> parse_game_profile(std::string_view text, std::string* error);
[[nodiscard]] core::ValidationReport validate(const GameProfile& profile);

/// True when `value` looks like an Android package id: at least two non-empty
/// dot-separated segments of letters, digits and '_'. Package ids are also used
/// as file names by the game library, so path separators never pass.
[[nodiscard]] bool is_package_id(std::string_view value);

} // namespace veldroid::gaming
