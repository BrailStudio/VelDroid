#pragma once

#include <optional>
#include <string>
#include <string_view>

namespace veldroid::core {

/// User-facing performance profiles. Presets are starting points, not hard
/// restrictions; `Custom` means the user edited the derived allocation.
enum class PerformancePreset {
    Low,
    Medium,
    High,
    Custom,
};

inline std::string_view to_string(PerformancePreset preset) {
    switch (preset) {
    case PerformancePreset::Low:
        return "low";
    case PerformancePreset::Medium:
        return "medium";
    case PerformancePreset::High:
        return "high";
    case PerformancePreset::Custom:
        return "custom";
    }
    return "unknown";
}

inline std::optional<PerformancePreset> performance_preset_from_string(std::string_view value) {
    if (value == "low") {
        return PerformancePreset::Low;
    }
    if (value == "medium") {
        return PerformancePreset::Medium;
    }
    if (value == "high") {
        return PerformancePreset::High;
    }
    if (value == "custom") {
        return PerformancePreset::Custom;
    }
    return std::nullopt;
}

} // namespace veldroid::core
