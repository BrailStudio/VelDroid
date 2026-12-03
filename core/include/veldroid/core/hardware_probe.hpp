#pragma once

#include "veldroid/core/hardware_info.hpp"

#include <memory>
#include <string>

namespace veldroid::core {

/// Abstraction over the host so that recommendation logic is unit testable on
/// machines without a hypervisor, and so the platform probe can be swapped
/// without touching the performance engine.
class IHardwareProbe {
public:
    virtual ~IHardwareProbe() = default;

    [[nodiscard]] virtual HardwareInfo probe() const = 0;
    [[nodiscard]] virtual std::string backend_name() const = 0;
};

/// Returns the Windows implementation on Windows and a stub that reports
/// "unknown" everywhere on other platforms.
[[nodiscard]] std::unique_ptr<IHardwareProbe> make_platform_hardware_probe();

/// Deterministic probe used by tests and by UI previews.
class StaticHardwareProbe final : public IHardwareProbe {
public:
    explicit StaticHardwareProbe(HardwareInfo info);

    [[nodiscard]] HardwareInfo probe() const override;
    [[nodiscard]] std::string backend_name() const override;

private:
    HardwareInfo info_;
};

} // namespace veldroid::core
