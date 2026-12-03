#include "veldroid/core/hardware_probe.hpp"

#include <utility>

namespace veldroid::core {

StaticHardwareProbe::StaticHardwareProbe(HardwareInfo info) : info_(std::move(info)) {}

HardwareInfo StaticHardwareProbe::probe() const {
    return info_;
}

std::string StaticHardwareProbe::backend_name() const {
    return "static";
}

} // namespace veldroid::core
