#pragma once

#include <cstdint>
#include <string>

namespace veldroid::core {

/// Everything the product is allowed to know about the host before it makes a
/// recommendation. Fields that could not be measured stay at their defaults
/// instead of being guessed; the UI must label unknown data as unknown.
struct CpuInfo {
    std::string vendor;
    std::string model;
    std::uint32_t physical_cores = 0;
    std::uint32_t logical_cores = 0;
    bool virtualization_firmware_enabled = false;
    bool nested_paging_supported = false;
};

struct MemoryInfo {
    std::uint64_t total_bytes = 0;
    std::uint64_t available_bytes = 0;
};

enum class GpuVendor {
    Unknown,
    Intel,
    Amd,
    Nvidia,
    Microsoft,
    Qualcomm,
    Other,
};

std::string to_string(GpuVendor vendor);

struct GpuInfo {
    GpuVendor vendor = GpuVendor::Unknown;
    std::string name;
    std::string driver_version;
    /// True only when a probe actually confirmed the capability.
    bool d3d11_supported = false;
    /// True only when a probe actually confirmed the capability.
    bool vulkan_supported = false;
};

struct OsInfo {
    std::string name;
    std::uint32_t major_version = 0;
    std::uint32_t build_number = 0;
    bool is_64_bit = true;
};

struct StorageInfo {
    std::uint64_t free_bytes = 0;
    bool solid_state_known = false;
    bool solid_state = false;
};

struct VirtualizationInfo {
    /// CPU exposes hardware virtualization to the OS.
    bool cpu_supported = false;
    /// Windows Hypervisor Platform is present and usable by QEMU.
    bool whpx_available = false;
    /// A hypervisor is already running (Hyper-V, VBS, another emulator, ...).
    bool hypervisor_present = false;
    std::string detail;
};

struct HardwareInfo {
    CpuInfo cpu;
    MemoryInfo memory;
    GpuInfo gpu;
    OsInfo os;
    StorageInfo storage;
    VirtualizationInfo virtualization;
};

/// Human-readable one-line summary used by logs and diagnostics bundles.
std::string summary(const HardwareInfo& info);

} // namespace veldroid::core
