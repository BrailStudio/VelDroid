#include "veldroid/gaming/game_profile.hpp"

#include <nlohmann/json.hpp>

#include <cctype>
#include <stdexcept>

namespace veldroid::gaming {

using nlohmann::json;

bool is_package_id(std::string_view value) {
    if (value.size() < 3 || value.find('.') == std::string_view::npos || value.front() == '.' ||
        value.back() == '.') {
        return false;
    }
    bool previous_dot = false;
    for (const char raw : value) {
        if (raw == '.') {
            if (previous_dot) {
                return false;
            }
            previous_dot = true;
            continue;
        }
        previous_dot = false;
        const auto byte = static_cast<unsigned char>(raw);
        if (!(std::isalnum(byte) != 0 || byte == '_')) {
            return false;
        }
    }
    return true;
}

std::string to_string(CompatibilityStatus status) {
    switch (status) {
    case CompatibilityStatus::Tested:
        return "tested";
    case CompatibilityStatus::PartiallyTested:
        return "partially_tested";
    case CompatibilityStatus::Incompatible:
        return "incompatible";
    case CompatibilityStatus::Unverified:
        break;
    }
    return "unverified";
}

std::optional<CompatibilityStatus> compatibility_status_from_string(std::string_view value) {
    if (value == "tested") {
        return CompatibilityStatus::Tested;
    }
    if (value == "partially_tested") {
        return CompatibilityStatus::PartiallyTested;
    }
    if (value == "incompatible") {
        return CompatibilityStatus::Incompatible;
    }
    if (value == "unverified") {
        return CompatibilityStatus::Unverified;
    }
    return std::nullopt;
}

std::string to_json_string(const GameProfile& profile, bool pretty) {
    json document;
    document["schema_version"] = GameProfile::kSchemaVersion;
    document["package_id"] = profile.package_id;
    document["display_name"] = profile.display_name;
    document["performance"] = {
        {"preset", std::string(core::to_string(profile.preset))},
        {"width", profile.width},
        {"height", profile.height},
        {"fps_target", profile.fps_target},
    };
    document["keymap_profile"] = profile.keymap_profile;
    document["renderer_preference"] = profile.renderer_preference;
    document["known_issues"] = profile.known_issues;
    document["last_tested_version"] = profile.last_tested_version;
    document["compatibility"] = to_string(profile.compatibility);

    return pretty ? document.dump(2) : document.dump();
}

std::optional<GameProfile> parse_game_profile(std::string_view text, std::string* error) {
    auto fail = [error](std::string message) -> std::optional<GameProfile> {
        if (error != nullptr) {
            *error = std::move(message);
        }
        return std::nullopt;
    };

    json document;
    try {
        document = json::parse(text.begin(), text.end());
    } catch (const json::parse_error& e) {
        return fail(std::string("invalid JSON: ") + e.what());
    }

    if (!document.is_object()) {
        return fail("game profile must be a JSON object");
    }

    const int schema = document.value("schema_version", 0);
    if (schema <= 0) {
        return fail("missing or invalid schema_version");
    }
    if (schema > GameProfile::kSchemaVersion) {
        return fail("game profile was written by a newer VelDroid version (schema " +
                    std::to_string(schema) + ")");
    }

    GameProfile profile;
    profile.schema_version = GameProfile::kSchemaVersion;
    profile.package_id = document.value("package_id", std::string{});
    profile.display_name = document.value("display_name", std::string{});

    if (const auto performance = document.find("performance");
        performance != document.end() && performance->is_object()) {
        const auto preset =
            core::performance_preset_from_string(performance->value("preset", std::string("medium")));
        if (preset.has_value()) {
            profile.preset = *preset;
        }
        profile.width = performance->value("width", profile.width);
        profile.height = performance->value("height", profile.height);
        profile.fps_target = performance->value("fps_target", profile.fps_target);
    }

    profile.keymap_profile = document.value("keymap_profile", profile.keymap_profile);
    profile.renderer_preference =
        document.value("renderer_preference", profile.renderer_preference);
    profile.last_tested_version =
        document.value("last_tested_version", profile.last_tested_version);

    if (const auto issues = document.find("known_issues");
        issues != document.end() && issues->is_array()) {
        profile.known_issues.clear();
        for (const auto& issue : *issues) {
            if (issue.is_string()) {
                profile.known_issues.push_back(issue.get<std::string>());
            }
        }
    }

    const auto compatibility = compatibility_status_from_string(
        document.value("compatibility", std::string("unverified")));
    if (!compatibility.has_value()) {
        return fail("unknown compatibility status");
    }
    profile.compatibility = *compatibility;

    return profile;
}

core::ValidationReport validate(const GameProfile& profile) {
    core::ValidationReport report;

    if (!is_package_id(profile.package_id)) {
        report.error("game.package_id.invalid",
                     "Package id must look like 'com.example.game' (letters, digits, '_' and dots).");
    }
    if (profile.display_name.empty()) {
        report.error("game.display_name.empty", "Game display name is required.");
    }
    if (profile.width < 320 || profile.width > 3840 || profile.height < 320 ||
        profile.height > 3840) {
        report.error("game.display.range", "Resolution must be between 320 and 3840 pixels per axis.");
    }
    if (profile.compatibility == CompatibilityStatus::Tested &&
        profile.last_tested_version.empty()) {
        report.warning("game.tested.version_missing",
                       "A game marked as Tested must record the VelDroid version it was tested on.");
    }
    if (profile.compatibility == CompatibilityStatus::Incompatible && profile.known_issues.empty()) {
        report.warning("game.incompatible.no_reason",
                       "A game marked as Incompatible should explain the known issue.");
    }

    return report;
}

} // namespace veldroid::gaming
