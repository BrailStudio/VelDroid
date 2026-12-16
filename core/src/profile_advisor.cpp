#include "veldroid/core/profile_advisor.hpp"

#include <algorithm>
#include <cstdint>
#include <string>

namespace veldroid::core {

namespace {

constexpr std::uint64_t kBytesPerMb = 1024ULL * 1024ULL;
constexpr std::uint64_t kHostReserveMb = 2048;
constexpr std::uint64_t kMaxGuestRamMb = 8192;

int clamp_int(int value, int low, int high) {
    return std::max(low, std::min(value, high));
}

std::uint64_t total_host_mb(const MemoryInfo& memory) {
    return memory.total_bytes / kBytesPerMb;
}

/// Largest guest RAM that still leaves Windows breathing room. Deliberately
/// conservative: half of installed RAM, and at least 2 GB left for the host.
std::uint64_t host_safe_ram_mb(const MemoryInfo& memory) {
    const std::uint64_t total_mb = total_host_mb(memory);
    if (total_mb == 0) {
        return kHostReserveMb;
    }
    const std::uint64_t half = total_mb / 2;
    const std::uint64_t after_reserve = total_mb > kHostReserveMb ? total_mb - kHostReserveMb : total_mb / 4;
    return std::min({half, after_reserve, kMaxGuestRamMb});
}

bool plausible_gpu(const GpuInfo& gpu) {
    return gpu.vendor != GpuVendor::Unknown && gpu.vendor != GpuVendor::Microsoft;
}

std::string ram_note(const MemoryInfo& memory) {
    const std::uint64_t total_mb = total_host_mb(memory);
    if (total_mb == 0) {
        return "Installed RAM could not be detected; conservative defaults were selected.";
    }
    return "Detected " + std::to_string(total_mb / 1024) + " GB of host RAM; the allocation leaves " +
           std::to_string(kHostReserveMb / 1024) + " GB or more for Windows.";
}

} // namespace

std::optional<ResourceAllocation> allocation_for_preset(PerformancePreset preset,
                                                        const HardwareInfo& info) {
    std::uint32_t logical = info.cpu.logical_cores;
    if (logical == 0) {
        logical = 2;
    }
    const int usable_cores = std::max(1, static_cast<int>(logical) - 1);
    const int safe_ram = static_cast<int>(host_safe_ram_mb(info.memory));

    switch (preset) {
    case PerformancePreset::High:
        return ResourceAllocation{clamp_int(8, 1, usable_cores), clamp_int(safe_ram, 1024, 8192),
                                  1920, 1080, 420, 120};
    case PerformancePreset::Medium:
        return ResourceAllocation{clamp_int(4, 1, usable_cores), clamp_int(safe_ram, 1024, 4096),
                                  1920, 1080, 320, 60};
    case PerformancePreset::Low:
        return ResourceAllocation{clamp_int(2, 1, usable_cores), clamp_int(safe_ram, 512, 2048),
                                  1280, 720, 240, 30};
    case PerformancePreset::Custom:
        return std::nullopt;
    }
    return std::nullopt;
}

Recommendation recommend(const HardwareInfo& info) {
    Recommendation result;
    const std::uint64_t total_mb = total_host_mb(info.memory);
    const bool memory_known = total_mb != 0;

    std::uint32_t logical = info.cpu.logical_cores;
    const bool cores_known = logical != 0;
    if (!cores_known) {
        logical = 2;
    }
    const bool high_capable = memory_known && total_mb >= 16 * 1024 && logical >= 8 && plausible_gpu(info.gpu);
    const bool medium_capable = memory_known && total_mb >= 8 * 1024 && logical >= 4;

    if (!cores_known || !memory_known) {
        result.preset = PerformancePreset::Low;
        result.rationale.push_back("The host could not be fully inspected, so VelDroid selected the "
                                   "most conservative profile. You can raise it in Settings.");
    } else if (high_capable) {
        result.preset = PerformancePreset::High;
        result.rationale.push_back("16 GB or more RAM, 8 or more logical processors and a recognised "
                                   "GPU were detected.");
    } else if (medium_capable) {
        result.preset = PerformancePreset::Medium;
        result.rationale.push_back("At least 8 GB RAM and 4 logical processors were detected.");
    } else {
        result.preset = PerformancePreset::Low;
        result.rationale.push_back("Limited RAM or CPU headroom was detected; Low mode prioritises "
                                   "stability over image quality.");
    }

    if (const auto allocation = allocation_for_preset(result.preset, info)) {
        result.allocation = *allocation;
    }

    result.rationale.push_back(ram_note(info.memory));

    if (!info.virtualization.whpx_available) {
        result.rationale.push_back("Windows Hypervisor Platform is not available. VelDroid will run "
                                   "in software emulation mode, which is significantly slower.");
    }
    if (info.storage.free_bytes != 0) {
        const std::uint64_t free_gb = info.storage.free_bytes / (1024ULL * 1024ULL * 1024ULL);
        if (free_gb < 20) {
            result.rationale.push_back("Only " + std::to_string(free_gb) +
                                       " GB of free disk space is available; 20 GB or more is "
                                       "recommended for an instance and its data.");
        }
    }

    return result;
}

ValidationReport validate_allocation(const HardwareInfo& info, const ResourceAllocation& allocation) {
    ValidationReport report;

    if (allocation.vcpus < 1 || allocation.vcpus > 64) {
        report.error("allocation.vcpus.range", "Virtual CPU count must be between 1 and 64.");
    }
    if (allocation.ram_mb < 512 || allocation.ram_mb > 65536) {
        report.error("allocation.ram.range", "Guest RAM must be between 512 MB and 64 GB.");
    }
    if (allocation.width < 320 || allocation.width > 3840 || allocation.height < 320 ||
        allocation.height > 3840) {
        report.error("allocation.display.range", "Resolution must be between 320 and 3840 pixels per axis.");
    }
    if (allocation.dpi < 120 || allocation.dpi > 640) {
        report.error("allocation.dpi.range", "DPI must be between 120 and 640.");
    }
    if (allocation.fps_target != 30 && allocation.fps_target != 60 && allocation.fps_target != 90 &&
        allocation.fps_target != 120 && allocation.fps_target != 144) {
        report.warning("allocation.fps.unvalidated",
                       "Only 30, 60, 90, 120 and 144 are validated FPS targets.");
    }

    const std::uint64_t total_mb = total_host_mb(info.memory);
    if (total_mb != 0) {
        const std::uint64_t safe_mb = host_safe_ram_mb(info.memory);
        if (static_cast<std::uint64_t>(allocation.ram_mb) > safe_mb) {
            report.error("allocation.ram.unsafe",
                         "This RAM allocation leaves less than 2 GB for Windows or exceeds half of "
                         "installed memory. Lower it to " + std::to_string(safe_mb) + " MB or less.");
        } else if (static_cast<std::uint64_t>(allocation.ram_mb) * 10 > total_mb * 6) {
            report.warning("allocation.ram.tight",
                           "The allocation uses most of the safe memory budget; Windows may slow down "
                           "while the instance is running.");
        }
    } else {
        report.warning("allocation.ram.unknown",
                       "Installed RAM could not be detected; the allocation cannot be checked against "
                       "host limits.");
    }

    if (info.cpu.logical_cores != 0) {
        const int logical = static_cast<int>(info.cpu.logical_cores);
        if (allocation.vcpus >= logical && logical > 1) {
            report.error("allocation.vcpus.unsafe",
                         "Allocating all logical processors starves Windows. Use at most " +
                             std::to_string(std::max(1, logical - 1)) + ".");
        } else if (allocation.vcpus == logical - 1 && logical > 2) {
            report.warning("allocation.vcpus.tight",
                           "Leaving only one logical processor for Windows can cause stutter.");
        }
    }

    if (allocation.fps_target > 60) {
        report.warning("allocation.fps.high",
                       "Frame rates above 60 FPS depend on the renderer, guest image and application; "
                       "they are not guaranteed.");
    }

    return report;
}

int safe_ram_limit_mb(const HardwareInfo& info) {
    return static_cast<int>(host_safe_ram_mb(info.memory));
}

int safe_vcpu_limit(const HardwareInfo& info) {
    if (info.cpu.logical_cores == 0) {
        return 1;
    }
    const int logical = static_cast<int>(info.cpu.logical_cores);
    return std::max(1, std::min(logical - 1, 64));
}

bool leaks_host_headroom(const HardwareInfo& info, const ResourceAllocation& allocation) {
    const std::uint64_t total_mb = total_host_mb(info.memory);
    if (total_mb == 0) {
        return false;
    }
    const std::uint64_t reserved = total_mb > static_cast<std::uint64_t>(allocation.ram_mb)
                                       ? total_mb - static_cast<std::uint64_t>(allocation.ram_mb)
                                       : 0;
    return reserved < kHostReserveMb;
}

} // namespace veldroid::core
