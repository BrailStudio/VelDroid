#include "veldroid/core/instance_config.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <limits>
#include <stdexcept>

namespace veldroid::core {

namespace {

using nlohmann::json;

constexpr int kMinVcpus = 1;
constexpr int kMaxVcpus = 64;
constexpr int kMinRamMb = 512;
constexpr int kMaxRamMb = 65536;
constexpr int kMinDimension = 320;
constexpr int kMaxDimension = 3840;
constexpr int kMinDpi = 120;
constexpr int kMaxDpi = 640;
constexpr int kMinDiskGb = 4;
constexpr int kMaxDiskGb = 512;

bool is_supported_fps(int fps) {
    return fps == 30 || fps == 60 || fps == 90 || fps == 120 || fps == 144;
}

bool has_control_characters(const std::string& value) {
    return std::any_of(value.begin(), value.end(),
                       [](unsigned char c) { return c < 0x20 && c != '\t'; });
}

} // namespace

std::string to_json_string(const InstanceConfig& config, bool pretty) {
    json document;
    document["schema_version"] = InstanceConfig::kSchemaVersion;
    document["id"] = config.id;
    document["display_name"] = config.display_name;
    document["android_image_version"] = config.android_image_version;

    document["performance"] = {
        {"preset", std::string(to_string(config.preset))},
        {"cpu_cores", config.cpu_cores},
        {"ram_mb", config.ram_mb},
        {"fps_target", config.fps_target},
    };

    document["display"] = {
        {"width", config.width},
        {"height", config.height},
        {"dpi", config.dpi},
    };

    document["graphics"] = {
        {"accelerator", config.accelerator},
        {"renderer", config.renderer},
    };

    document["storage"] = {
        {"disk_image_path", config.disk_image_path},
        {"disk_size_gb", config.disk_size_gb},
    };

    document["audio"] = {
        {"enabled", config.audio_enabled},
        {"backend", config.audio_backend},
    };

    document["network"] = {
        {"mode", config.network_mode},
    };

    document["integration"] = {
        {"shared_folders", config.shared_folders},
    };

    document["input"] = {
        {"keymap_profile", config.keymap_profile},
    };

    document["snapshot_name"] = config.snapshot_name;

    return pretty ? document.dump(2) : document.dump();
}

std::optional<InstanceConfig> parse_instance_config(std::string_view text, std::string* error) {
    auto fail = [error](std::string message) -> std::optional<InstanceConfig> {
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
        return fail("instance configuration must be a JSON object");
    }

    const auto schema_value = document.find("schema_version");
    if (schema_value == document.end() || !schema_value->is_number_integer()) {
        return fail("missing or invalid schema_version");
    }
    int schema = 0;
    try {
        const auto raw = schema_value->get<std::int64_t>();
        if (raw <= 0 || raw > std::numeric_limits<int>::max()) {
            return fail("missing or invalid schema_version");
        }
        schema = static_cast<int>(raw);
    } catch (const json::exception&) {
        return fail("missing or invalid schema_version");
    }
    if (schema <= 0) {
        return fail("missing or invalid schema_version");
    }
    if (schema > InstanceConfig::kSchemaVersion) {
        return fail("configuration was written by a newer VelDroid version (schema " +
                    std::to_string(schema) + ")");
    }

    InstanceConfig config;
    config.schema_version = InstanceConfig::kSchemaVersion;

    // Field types are not trusted: a hand-edited file must not throw out of
    // this function. Any type error becomes a normal parse failure.
    try {
        config.id = document.value("id", std::string{});
        config.display_name = document.value("display_name", std::string{});
        config.android_image_version =
            document.value("android_image_version", std::string("aosp-x86_64-unknown"));

        if (const auto perf = document.find("performance");
            perf != document.end() && perf->is_object()) {
            const auto preset =
                performance_preset_from_string(perf->value("preset", std::string("medium")));
            if (preset.has_value()) {
                config.preset = *preset;
            }
            config.cpu_cores = perf->value("cpu_cores", config.cpu_cores);
            config.ram_mb = perf->value("ram_mb", config.ram_mb);
            config.fps_target = perf->value("fps_target", config.fps_target);
        }

        if (const auto display = document.find("display");
            display != document.end() && display->is_object()) {
            config.width = display->value("width", config.width);
            config.height = display->value("height", config.height);
            config.dpi = display->value("dpi", config.dpi);
        }

        if (const auto graphics = document.find("graphics");
            graphics != document.end() && graphics->is_object()) {
            config.accelerator = graphics->value("accelerator", config.accelerator);
            config.renderer = graphics->value("renderer", config.renderer);
        }

        if (const auto storage = document.find("storage");
            storage != document.end() && storage->is_object()) {
            config.disk_image_path = storage->value("disk_image_path", config.disk_image_path);
            config.disk_size_gb = storage->value("disk_size_gb", config.disk_size_gb);
        }

        if (const auto audio = document.find("audio");
            audio != document.end() && audio->is_object()) {
            config.audio_enabled = audio->value("enabled", config.audio_enabled);
            config.audio_backend = audio->value("backend", config.audio_backend);
        }

        if (const auto network = document.find("network");
            network != document.end() && network->is_object()) {
            config.network_mode = network->value("mode", config.network_mode);
        }

        if (const auto integration = document.find("integration");
            integration != document.end() && integration->is_object()) {
            if (const auto folders = integration->find("shared_folders");
                folders != integration->end() && folders->is_array()) {
                config.shared_folders.clear();
                for (const auto& folder : *folders) {
                    if (folder.is_string()) {
                        config.shared_folders.push_back(folder.get<std::string>());
                    }
                }
            }
        }

        if (const auto input = document.find("input");
            input != document.end() && input->is_object()) {
            config.keymap_profile = input->value("keymap_profile", config.keymap_profile);
        }

        config.snapshot_name = document.value("snapshot_name", config.snapshot_name);
    } catch (const json::exception& e) {
        return fail(std::string("invalid configuration field: ") + e.what());
    }

    return config;
}

std::optional<int> instance_config_schema_version(std::string_view text, std::string* error) {
    auto fail = [error](std::string message) -> std::optional<int> {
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
        return fail("instance configuration must be a JSON object");
    }

    const auto it = document.find("schema_version");
    if (it == document.end()) {
        return fail("missing schema_version");
    }
    if (!it->is_number_integer()) {
        return fail("schema_version must be an integer");
    }

    std::int64_t version = 0;
    try {
        version = it->get<std::int64_t>();
    } catch (const json::exception&) {
        return fail("schema_version is out of range");
    }
    if (version <= 0 || version > std::numeric_limits<int>::max()) {
        return fail("invalid schema_version");
    }

    if (error != nullptr) {
        error->clear();
    }
    return static_cast<int>(version);
}

ValidationReport validate(const InstanceConfig& config) {
    ValidationReport report;

    if (config.id.empty()) {
        report.error("config.id.empty", "Instance id is required.");
    } else if (has_control_characters(config.id)) {
        report.error("config.id.invalid", "Instance id contains control characters.");
    } else if (!is_safe_instance_id(config.id)) {
        report.error("config.id.unsafe",
                     "Instance id may only contain lower-case letters, digits and dashes "
                     "(at most 48 characters, not starting with a dash).");
    }

    if (config.display_name.empty()) {
        report.error("config.name.empty", "Instance display name is required.");
    } else if (config.display_name.size() > 64) {
        report.warning("config.name.long", "Display name is longer than 64 characters.");
    }

    if (config.cpu_cores < kMinVcpus || config.cpu_cores > kMaxVcpus) {
        report.error("config.cpu.range", "Virtual CPU count must be between " +
                                             std::to_string(kMinVcpus) + " and " +
                                             std::to_string(kMaxVcpus) + ".");
    }

    if (config.ram_mb < kMinRamMb || config.ram_mb > kMaxRamMb) {
        report.error("config.ram.range", "RAM allocation must be between 512 MB and 64 GB.");
    }

    if (config.width < kMinDimension || config.width > kMaxDimension || config.height < kMinDimension ||
        config.height > kMaxDimension) {
        report.error("config.display.range", "Resolution must be between 320 and 3840 pixels per axis.");
    }

    if (config.dpi < kMinDpi || config.dpi > kMaxDpi) {
        report.error("config.dpi.range", "DPI must be between 120 and 640.");
    }

    if (!is_supported_fps(config.fps_target)) {
        report.warning("config.fps.unsupported",
                       "FPS target " + std::to_string(config.fps_target) +
                           " is not a validated value (30, 60, 90, 120, 144).");
    }

    if (config.disk_size_gb < kMinDiskGb || config.disk_size_gb > kMaxDiskGb) {
        report.error("config.disk.range", "Virtual disk size must be between 4 GB and 512 GB.");
    }

    if (config.accelerator != "auto" && config.accelerator != "whpx" &&
        config.accelerator != "tcg") {
        report.error("config.accelerator.invalid",
                     "Accelerator must be 'auto', 'whpx' or 'tcg'.");
    }

    if (config.network_mode != "user") {
        report.warning("config.network.unsupported",
                       "Only user-mode networking is validated in this build.");
    }

    if (config.audio_backend != "auto" && config.audio_backend != "default") {
        report.warning("config.audio.unknown_backend",
                       "Unknown audio backend; the system default will be used.");
    }

    if (config.ram_mb > 0 && config.ram_mb < 2048) {
        report.info("config.ram.small",
                    "Less than 2 GB of guest RAM may not boot modern Android images.");
    }

    return report;
}

std::string make_instance_id(std::string_view display_name) {
    std::string id;
    id.reserve(display_name.size());
    bool previous_dash = false;

    for (const unsigned char raw : display_name) {
        const int ch = std::tolower(raw);
        if ((ch >= 'a' && ch <= 'z') || (ch >= '0' && ch <= '9')) {
            id.push_back(static_cast<char>(ch));
            previous_dash = false;
        } else if (!id.empty() && !previous_dash) {
            id.push_back('-');
            previous_dash = true;
        }
    }

    while (!id.empty() && id.back() == '-') {
        id.pop_back();
    }

    if (id.empty()) {
        id = "instance";
    }
    if (id.size() > 48) {
        id.resize(48);
        while (!id.empty() && id.back() == '-') {
            id.pop_back();
        }
    }
    return id;
}

bool is_safe_instance_id(std::string_view id) {
    if (id.empty() || id.size() > 48 || id.front() == '-') {
        return false;
    }
    return std::all_of(id.begin(), id.end(), [](char c) {
        const auto value = static_cast<unsigned char>(c);
        return (value >= 'a' && value <= 'z') || (value >= '0' && value <= '9') ||
               value == '-';
    });
}

} // namespace veldroid::core
