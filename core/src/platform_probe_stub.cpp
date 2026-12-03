#include "veldroid/core/hardware_probe.hpp"

namespace veldroid::core {

namespace {

class StubHardwareProbe final : public IHardwareProbe {
public:
    HardwareInfo probe() const override {
        HardwareInfo info;
        info.virtualization.detail =
            "Hardware probing is currently implemented for Windows hosts only.";
        return info;
    }

    std::string backend_name() const override {
        return "stub";
    }
};

} // namespace

std::unique_ptr<IHardwareProbe> make_platform_hardware_probe() {
    return std::make_unique<StubHardwareProbe>();
}

} // namespace veldroid::core
