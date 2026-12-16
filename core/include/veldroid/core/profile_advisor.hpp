#pragma once

#include "veldroid/core/hardware_info.hpp"
#include "veldroid/core/performance_preset.hpp"
#include "veldroid/core/validation.hpp"

#include <optional>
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

/// The starting allocation for one fixed preset on this host, clamped to what
/// the host can spare. `Custom` has no fixed allocation and returns
/// `std::nullopt`. `recommend()` uses this, so a preset applied by hand and the
/// same preset recommended automatically cannot drift apart.
[[nodiscard]] std::optional<ResourceAllocation> allocation_for_preset(
    PerformancePreset preset, const HardwareInfo& info);

/// Checks a user-edited allocation against safe host limits. Errors block
/// launch; warnings are shown but do not block.
[[nodiscard]] ValidationReport validate_allocation(const HardwareInfo& info,
                                                   const ResourceAllocation& allocation);

/// Largest guest RAM allocation that still leaves Windows headroom, in MB.
/// The Settings page uses this as the slider ceiling, so the UI cannot offer a
/// value `validate_allocation` would reject. Unknown memory yields the
/// conservative 2 GB reserve.
[[nodiscard]] int safe_ram_limit_mb(const HardwareInfo& info);

/// Largest virtual CPU count that leaves at least one logical processor for
/// Windows. Unknown CPU information yields 1.
[[nodiscard]] int safe_vcpu_limit(const HardwareInfo& info);

/// True when a warning-level finding exists (e.g. allocation is legal but tight).
[[nodiscard]] bool leaks_host_headroom(const HardwareInfo& info,
                                       const ResourceAllocation& allocation);

} // namespace veldroid::core
