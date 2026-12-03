#pragma once

#include "veldroid/core/hardware_info.hpp"
#include "veldroid/core/performance_preset.hpp"
#include "veldroid/core/validation.hpp"

#include <string>
#include <vector>

namespace veldroid::core {

/// Concrete resources requested from the hypervisor by one instance.
struct ResourceAllocation {
    int vcpus = 2;
    int ram_mb = 2048;
    int width = 1280;
    int height = 720;
    int dpi = 240;
    int fps_target = 60;
};

struct Recommendation {
    PerformancePreset preset = PerformancePreset::Low;
    ResourceAllocation allocation;
    /// Plain-language justification shown in the first-run wizard.
    std::vector<std::string> rationale;
};

/// Picks the safest preset that still makes sense for the detected host.
/// Never recommends an allocation that starves Windows.
[[nodiscard]] Recommendation recommend(const HardwareInfo& info);

/// Checks a user-edited allocation against safe host limits. Errors block
/// launch; warnings are shown but do not block.
[[nodiscard]] ValidationReport validate_allocation(const HardwareInfo& info,
                                                   const ResourceAllocation& allocation);

/// True when a warning-level finding exists (e.g. allocation is legal but tight).
[[nodiscard]] bool leaks_host_headroom(const HardwareInfo& info,
                                       const ResourceAllocation& allocation);

} // namespace veldroid::core
