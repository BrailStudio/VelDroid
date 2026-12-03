#include "veldroid/core/hardware_info.hpp"

#include <cstdio>
#include <sstream>

namespace veldroid::core {

std::string to_string(GpuVendor vendor) {
    switch (vendor) {
    case GpuVendor::Intel:
        return "intel";
    case GpuVendor::Amd:
        return "amd";
    case GpuVendor::Nvidia:
        return "nvidia";
    case GpuVendor::Microsoft:
        return "microsoft";
    case GpuVendor::Qualcomm:
        return "qualcomm";
    case GpuVendor::Other:
        return "other";
    case GpuVendor::Unknown:
        break;
    }
    return "unknown";
}

namespace {

std::string gibibytes(std::uint64_t bytes) {
    if (bytes == 0) {
        return "unknown";
    }
    const double gib = static_cast<double>(bytes) / (1024.0 * 1024.0 * 1024.0);
    char buffer[32];
    std::snprintf(buffer, sizeof(buffer), "%.1f GB", gib);
    return buffer;
}

} // namespace

std::string summary(const HardwareInfo& info) {
    std::ostringstream out;
    out << (info.cpu.model.empty() ? "Unknown CPU" : info.cpu.model) << " (" << info.cpu.physical_cores
        << "C/" << info.cpu.logical_cores << "T), " << gibibytes(info.memory.total_bytes)
        << " RAM, " << (info.gpu.name.empty() ? "unknown GPU" : info.gpu.name) << ", "
        << (info.os.name.empty() ? "unknown Windows version" : info.os.name);
    if (info.os.build_number != 0) {
        out << " build " << info.os.build_number;
    }
    out << ", WHPX " << (info.virtualization.whpx_available ? "available" : "unavailable");
    return out.str();
}

} // namespace veldroid::core
