#include "veldroid/gaming/keymap_profile.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>
#include <iterator>
#include <map>
#include <set>
#include <stdexcept>

namespace veldroid::gaming {

namespace {

using nlohmann::json;

constexpr double kMinCoordinate = 0.0;
constexpr double kMaxCoordinate = 1.0;

std::string unknown_type_message(std::string_view value) {
    return "Unsupported control type '" + std::string(value) + "'.";
}

nlohmann::json bindings_to_json(const std::map<std::string, std::string>& bindings) {
    nlohmann::json object = nlohmann::json::object();
    for (const auto& [role, key] : bindings) {
        object[role] = key;
    }
    return object;
}

std::map<std::string, std::string> parse_bindings(const nlohmann::json& node) {
    std::map<std::string, std::string> bindings;

    const auto keys = node.find("keys");
    if (keys != node.end()) {
        if (keys->is_object()) {
            for (auto it = keys->begin(); it != keys->end(); ++it) {
                if (it.value().is_string()) {
                    bindings[it.key()] = it.value().get<std::string>();
                }
            }
        } else if (keys->is_array()) {
            static const char* kRoles[] = {"primary", "secondary", "tertiary"};
            std::size_t index = 0;
            for (const auto& value : *keys) {
                if (index < std::size(kRoles) && value.is_string()) {
                    bindings[kRoles[index]] = value.get<std::string>();
                }
                ++index;
            }
        }
    }

    // Compact PRD form: "key": "SPACE".
    const auto key = node.find("key");
    if (key != node.end() && key->is_string()) {
        bindings.emplace("primary", key->get<std::string>());
    }

    return bindings;
}

double number_or(const nlohmann::json& node, const char* name, double fallback) {
    const auto it = node.find(name);
    if (it == node.end() || !it->is_number()) {
        return fallback;
    }
    return it->get<double>();
}

bool in_unit_range(double value) {
    return value >= kMinCoordinate - 1e-9 && value <= kMaxCoordinate + 1e-9;
}

} // namespace

std::string to_string(ControlType type) {
    switch (type) {
    case ControlType::Tap:
        return "tap";
    case ControlType::Dpad:
        return "dpad";
    case ControlType::Joystick:
        return "joystick";
    case ControlType::Swipe:
        return "swipe";
    case ControlType::RepeatedTap:
        return "repeated_tap";
    case ControlType::Aim:
        return "aim";
    case ControlType::Fire:
        return "fire";
    case ControlType::Zoom:
        return "zoom";
    case ControlType::Tilt:
        return "tilt";
    case ControlType::Combo:
        return "combo";
    case ControlType::Macro:
        return "macro";
    case ControlType::Custom:
        return "custom";
    }
    return "unknown";
}

std::optional<ControlType> control_type_from_string(std::string_view value) {
    if (value == "tap") {
        return ControlType::Tap;
    }
    if (value == "dpad") {
        return ControlType::Dpad;
    }
    if (value == "joystick") {
        return ControlType::Joystick;
    }
    if (value == "swipe") {
        return ControlType::Swipe;
    }
    if (value == "repeated_tap") {
        return ControlType::RepeatedTap;
    }
    if (value == "aim") {
        return ControlType::Aim;
    }
    if (value == "fire") {
        return ControlType::Fire;
    }
    if (value == "zoom") {
        return ControlType::Zoom;
    }
    if (value == "tilt") {
        return ControlType::Tilt;
    }
    if (value == "combo") {
        return ControlType::Combo;
    }
    if (value == "macro") {
        return ControlType::Macro;
    }
    if (value == "custom") {
        return ControlType::Custom;
    }
    return std::nullopt;
}

std::string to_json_string(const KeymapProfile& profile, bool pretty) {
    json document;
    document["schema_version"] = KeymapProfile::kSchemaVersion;
    document["game_id"] = profile.game_id;
    document["profile_name"] = profile.profile_name;
    document["shooting_mode"] = {
        {"enabled", profile.shooting_mode.enabled},
        {"activation_key", profile.shooting_mode.activation_key},
        {"release_key", profile.shooting_mode.release_key},
        {"sensitivity", profile.shooting_mode.sensitivity},
        {"invert_y", profile.shooting_mode.invert_y},
    };

    json controls = json::array();
    for (const auto& control : profile.controls) {
        controls.push_back({
            {"id", control.id},
            {"type", to_string(control.type)},
            {"x", control.position.x},
            {"y", control.position.y},
            {"size", {{"w", control.size.x}, {"h", control.size.y}}},
            {"keys", bindings_to_json(control.bindings)},
            {"repeat_interval_ms", control.repeat_interval_ms},
            {"sensitivity", control.sensitivity},
            {"dead_zone", control.dead_zone},
        });
    }
    document["controls"] = std::move(controls);

    return pretty ? document.dump(2) : document.dump();
}

std::optional<KeymapProfile> parse_keymap(std::string_view text, std::string* error) {
    auto fail = [error](std::string message) -> std::optional<KeymapProfile> {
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
        return fail("keymap profile must be a JSON object");
    }

    const int schema = document.value("schema_version", 0);
    if (schema <= 0) {
        return fail("missing or invalid schema_version");
    }
    if (schema > KeymapProfile::kSchemaVersion) {
        return fail("keymap was written by a newer VelDroid version (schema " +
                    std::to_string(schema) + ")");
    }

    KeymapProfile profile;
    profile.schema_version = KeymapProfile::kSchemaVersion;
    profile.game_id = document.value("game_id", std::string{});
    profile.profile_name = document.value("profile_name", std::string("default"));

    if (const auto mode = document.find("shooting_mode"); mode != document.end() && mode->is_object()) {
        profile.shooting_mode.enabled = mode->value("enabled", profile.shooting_mode.enabled);
        profile.shooting_mode.activation_key =
            mode->value("activation_key", profile.shooting_mode.activation_key);
        profile.shooting_mode.release_key =
            mode->value("release_key", profile.shooting_mode.release_key);
        profile.shooting_mode.sensitivity =
            mode->value("sensitivity", profile.shooting_mode.sensitivity);
        profile.shooting_mode.invert_y = mode->value("invert_y", profile.shooting_mode.invert_y);
    }

    const auto controls = document.find("controls");
    if (controls != document.end()) {
        if (!controls->is_array()) {
            return fail("'controls' must be an array");
        }
        for (const auto& node : *controls) {
            if (!node.is_object()) {
                return fail("each control must be an object");
            }

            Control control;
            const auto id = node.find("id");
            if (id == node.end() || !id->is_string() || id->get<std::string>().empty()) {
                return fail("each control requires a non-empty string 'id'");
            }
            control.id = id->get<std::string>();

            const std::string type_text = node.value("type", std::string{});
            const auto type = control_type_from_string(type_text);
            if (!type.has_value()) {
                if (type_text.empty()) {
                    return fail("control '" + control.id + "' is missing 'type'");
                }
                return fail("control '" + control.id + "': " + unknown_type_message(type_text));
            }
            control.type = *type;

            control.position.x = number_or(node, "x", 0.5);
            control.position.y = number_or(node, "y", 0.5);

            if (const auto size = node.find("size"); size != node.end() && size->is_object()) {
                control.size.x = size->value("w", control.size.x);
                control.size.y = size->value("h", control.size.y);
            }

            control.bindings = parse_bindings(node);
            control.repeat_interval_ms = number_or(node, "repeat_interval_ms", control.repeat_interval_ms);
            control.sensitivity = number_or(node, "sensitivity", control.sensitivity);
            control.dead_zone = number_or(node, "dead_zone", control.dead_zone);

            profile.controls.push_back(std::move(control));
        }
    }

    return profile;
}

core::ValidationReport validate(const KeymapProfile& profile) {
    core::ValidationReport report;

    if (profile.schema_version > KeymapProfile::kSchemaVersion) {
        report.error("keymap.schema.newer", "Keymap schema is newer than this build supports.");
    }

    if (profile.game_id.empty()) {
        report.warning("keymap.game_id.empty",
                       "The keymap has no game identifier; it cannot be matched to an installed app.");
    }

    if (profile.profile_name.empty()) {
        report.error("keymap.profile_name.empty", "Keymap profile name is required.");
    }

    std::set<std::string> seen_ids;
    for (const auto& control : profile.controls) {
        if (!seen_ids.insert(control.id).second) {
            report.error("keymap.control.duplicate_id",
                         "Control id '" + control.id + "' is used more than once.");
        }

        if (!in_unit_range(control.position.x) || !in_unit_range(control.position.y)) {
            report.error("keymap.control.position",
                         "Control '" + control.id +
                             "' has coordinates outside the 0..1 screen range.");
        }

        if (control.size.x <= 0.0 || control.size.y <= 0.0 || control.size.x > 1.0 ||
            control.size.y > 1.0) {
            report.error("keymap.control.size",
                         "Control '" + control.id + "' must have a size between 0 and 1.");
        }

        if (control.bindings.empty()) {
            report.warning("keymap.control.no_binding",
                           "Control '" + control.id + "' has no key assigned and cannot be used.");
        }

        if (control.type == ControlType::Dpad) {
            for (const char* role : {"up", "down", "left", "right"}) {
                if (control.bindings.find(role) == control.bindings.end()) {
                    report.warning("keymap.control.dpad_incomplete",
                                   "D-pad '" + control.id + "' is missing the '" + role + "' key.");
                }
            }
        }

        if (control.type == ControlType::Joystick && (control.dead_zone < 0.0 || control.dead_zone > 0.9)) {
            report.warning("keymap.control.dead_zone",
                           "Joystick '" + control.id + "' has an unusual dead zone.");
        }

        if (control.repeat_interval_ms < 16.0) {
            report.warning("keymap.control.repeat_interval",
                           "Control '" + control.id +
                               "' repeats faster than one frame at 60 FPS, which is invalid.");
        }
    }

    if (profile.shooting_mode.enabled) {
        if (profile.shooting_mode.activation_key.empty()) {
            report.warning("keymap.shooting.activation_empty",
                           "Shooting mode is enabled without an activation key.");
        }
        if (profile.shooting_mode.activation_key == profile.shooting_mode.release_key) {
            report.error("keymap.shooting.keys_equal",
                         "Shooting mode activation and release keys must differ.");
        }
        if (profile.shooting_mode.sensitivity <= 0.0) {
            report.error("keymap.shooting.sensitivity",
                         "Sensitivity must be greater than zero.");
        }
        if (!in_unit_range(profile.shooting_mode.sensitivity)) {
            report.warning("keymap.shooting.sensitivity_high",
                           "Sensitivity above 1.0 can make aiming unusable.");
        }
    }

    for (const auto& conflict : find_key_conflicts(profile)) {
        report.warning("keymap.conflict", conflict);
    }

    return report;
}

PixelPoint to_pixels(const Control& control, int width, int height) {
    return PixelPoint{control.position.x * static_cast<double>(width),
                      control.position.y * static_cast<double>(height)};
}

std::vector<std::string> find_key_conflicts(const KeymapProfile& profile) {
    std::map<std::string, std::set<std::string>> owners;

    for (const auto& control : profile.controls) {
        for (const auto& [role, key] : control.bindings) {
            if (key.empty()) {
                continue;
            }
            owners[key].insert(control.id + " (" + role + ")");
        }
    }

    if (profile.shooting_mode.enabled) {
        if (!profile.shooting_mode.activation_key.empty()) {
            owners[profile.shooting_mode.activation_key].insert("shooting mode (activation)");
        }
        if (!profile.shooting_mode.release_key.empty()) {
            owners[profile.shooting_mode.release_key].insert("shooting mode (release)");
        }
    }

    std::vector<std::string> conflicts;
    for (const auto& [key, assignees] : owners) {
        if (assignees.size() < 2) {
            continue;
        }
        std::string message = "Key '" + key + "' is assigned to ";
        bool first = true;
        for (const auto& assignee : assignees) {
            if (!first) {
                message += " and ";
            }
            message += assignee;
            first = false;
        }
        message += ".";
        conflicts.push_back(std::move(message));
    }
    return conflicts;
}

KeymapProfile default_fps_layout(std::string game_id) {
    KeymapProfile profile;
    profile.game_id = std::move(game_id);
    profile.profile_name = "default";
    profile.shooting_mode.enabled = true;
    profile.shooting_mode.activation_key = "F1";
    profile.shooting_mode.release_key = "ESC";
    profile.shooting_mode.sensitivity = 0.65;

    profile.controls.push_back(Control{
        "movement", ControlType::Dpad, NormalizedPoint{0.15, 0.78}, NormalizedPoint{0.22, 0.22},
        {{"up", "W"}, {"down", "S"}, {"left", "A"}, {"right", "D"}}, 100.0, 1.0, 0.1});

    profile.controls.push_back(Control{
        "jump", ControlType::Tap, NormalizedPoint{0.82, 0.84}, NormalizedPoint{0.09, 0.09},
        {{"primary", "SPACE"}}, 100.0, 1.0, 0.1});

    profile.controls.push_back(Control{
        "fire", ControlType::Fire, NormalizedPoint{0.90, 0.60}, NormalizedPoint{0.08, 0.08},
        {{"primary", "MOUSE_LEFT"}}, 100.0, 1.0, 0.1});

    profile.controls.push_back(Control{
        "aim", ControlType::Aim, NormalizedPoint{0.78, 0.35}, NormalizedPoint{0.08, 0.08},
        {{"primary", "MOUSE_RIGHT"}}, 100.0, 1.0, 0.1});

    profile.controls.push_back(Control{
        "crouch", ControlType::Tap, NormalizedPoint{0.88, 0.74}, NormalizedPoint{0.08, 0.08},
        {{"primary", "CTRL"}}, 100.0, 1.0, 0.1});

    profile.controls.push_back(Control{
        "sprint", ControlType::Tap, NormalizedPoint{0.70, 0.72}, NormalizedPoint{0.08, 0.08},
        {{"primary", "SHIFT"}}, 100.0, 1.0, 0.1});

    profile.controls.push_back(Control{
        "reload", ControlType::Tap, NormalizedPoint{0.70, 0.60}, NormalizedPoint{0.08, 0.08},
        {{"primary", "R"}}, 100.0, 1.0, 0.1});

    return profile;
}

} // namespace veldroid::gaming
