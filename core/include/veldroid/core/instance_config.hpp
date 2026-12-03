#pragma once

#include "veldroid/core/performance_preset.hpp"
#include "veldroid/core/validation.hpp"

#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace veldroid::core {

/// Persisted per-instance configuration. Every field has a safe default so an
/// older or partially written file still opens; unknown keys are ignored.
struct InstanceConfig {
    static constexpr int kSchemaVersion = 1;

    int schema_version = kSchemaVersion;
    std::string id;
    std::string display_name;

    std::string android_image_version = "aosp-x86_64-unknown";

    PerformancePreset preset = PerformancePreset::Medium;
    int cpu_cores = 2;
    int ram_mb = 2048;

    int width = 1280;
    int height = 720;
    int dpi = 240;
    int fps_target = 60;

    /// "auto", "whpx" or "tcg".
    std::string accelerator = "auto";
    /// "auto", "virtio_gpu", "gfxstream", "virgl", "angle" or "software".
    std::string renderer = "auto";

    std::string disk_image_path;
    int disk_size_gb = 8;

    bool audio_enabled = true;
    std::string audio_backend = "auto";

    /// Only "user" is supported and validated today.
    std::string network_mode = "user";
    std::vector<std::string> shared_folders;

    std::string keymap_profile = "default";
    std::string snapshot_name;
};

[[nodiscard]] std::string to_json_string(const InstanceConfig& config, bool pretty = true);

/// Parses and migrates a configuration document. Returns std::nullopt and fills
/// `error` when the document is not a supported instance configuration.
[[nodiscard]] std::optional<InstanceConfig> parse_instance_config(std::string_view text,
                                                                 std::string* error);

/// Reads only `schema_version` from a document. Lets a caller distinguish a
/// document written by a newer build from corrupt JSON before a full parse.
[[nodiscard]] std::optional<int> instance_config_schema_version(std::string_view text,
                                                               std::string* error);

[[nodiscard]] ValidationReport validate(const InstanceConfig& config);

/// Normalized, filesystem-safe instance id derived from a display name.
[[nodiscard]] std::string make_instance_id(std::string_view display_name);

/// True when `id` can be used as a single file-name component: 1-48 characters
/// of `[a-z0-9-]`, not starting with a dash. The store refuses anything else,
/// so a crafted id can never escape its configuration directory.
[[nodiscard]] bool is_safe_instance_id(std::string_view id);

} // namespace veldroid::core
