#pragma once

#include "veldroid/core/validation.hpp"

#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace veldroid::gaming {

enum class ControlType {
    Tap,
    Dpad,
    Joystick,
    Swipe,
    RepeatedTap,
    Aim,
    Fire,
    Zoom,
    Tilt,
    Combo,
    Macro,
    Custom,
};

[[nodiscard]] std::string to_string(ControlType type);
[[nodiscard]] std::optional<ControlType> control_type_from_string(std::string_view value);

/// Coordinates are normalized to the guest screen: (0,0) is top-left, (1,1) is
/// bottom-right, independent of resolution so profiles survive display changes.
struct NormalizedPoint {
    double x = 0.0;
    double y = 0.0;
};

struct PixelPoint {
    double x = 0.0;
    double y = 0.0;
};

struct Control {
    std::string id;
    ControlType type = ControlType::Tap;
    NormalizedPoint position{0.5, 0.5};
    /// Width/height as a fraction of the screen, used for the overlay and
    /// joystick hit area.
    NormalizedPoint size{0.08, 0.08};
    /// Role -> key name. Tap/Fire/Aim use "primary". A D-pad uses
    /// up/down/left/right. Joysticks use "primary" for the activation key.
    std::map<std::string, std::string> bindings;
    double repeat_interval_ms = 100.0;
    double sensitivity = 1.0;
    double dead_zone = 0.1;
};

struct ShootingMode {
    bool enabled = false;
    std::string activation_key = "F1";
    std::string release_key = "ESC";
    double sensitivity = 0.65;
    bool invert_y = false;
};

struct KeymapProfile {
    static constexpr int kSchemaVersion = 1;

    int schema_version = kSchemaVersion;
    std::string game_id;
    std::string profile_name = "default";
    ShootingMode shooting_mode;
    std::vector<Control> controls;
};

[[nodiscard]] std::string to_json_string(const KeymapProfile& profile, bool pretty = true);

/// Accepts schema-1 documents, including the compact `"key": "SPACE"` form used
/// in the PRD. Unknown control types and malformed documents are rejected with
/// an explanation instead of being silently dropped.
[[nodiscard]] std::optional<KeymapProfile> parse_keymap(std::string_view text, std::string* error);

[[nodiscard]] core::ValidationReport validate(const KeymapProfile& profile);

/// Maps a normalized control position to guest pixels for a given resolution.
[[nodiscard]] PixelPoint to_pixels(const Control& control, int width, int height);

/// Duplicate-key findings as human-readable sentences. Empty when clean.
[[nodiscard]] std::vector<std::string> find_key_conflicts(const KeymapProfile& profile);

/// Suggested starting layout for a first-person shooter. Every binding remains
/// user editable.
[[nodiscard]] KeymapProfile default_fps_layout(std::string game_id = {});

} // namespace veldroid::gaming
