#pragma once

#include "veldroid/core/hardware_info.hpp"
#include "veldroid/core/instance_config.hpp"

#include <string>
#include <vector>

namespace veldroid::virtualization {

struct QemuLaunchOptions {
    /// Full path to qemu-system-x86_64.exe, or just the executable name when it
    /// is on PATH.
    std::string qemu_path = "qemu-system-x86_64.exe";
    bool headless = false;
    /// Requests an OpenGL-capable display. Recorded only: no graphics bridge is
    /// validated in this build, so the plan refuses it with a warning instead of
    /// emitting a `gl=on` option QEMU would reject.
    bool request_gl = false;
    /// Overrides configuration/auto detection. Empty means "use configuration".
    std::string forced_accelerator;
    std::string machine_type = "q35";
    /// Format QEMU assumes for `InstanceConfig::disk_image_path`. Instances use a
    /// qcow2 overlay; a raw guest image must be requested explicitly instead of
    /// being probed, so a wrong format fails loudly.
    std::string disk_format = "qcow2";
};

/// Everything needed to start QEMU, kept as an argv vector so that paths with
/// spaces or metacharacters never pass through a shell.
struct QemuLaunchPlan {
    std::vector<std::string> argv;
    /// "whpx" or "tcg".
    std::string accelerator;
    bool hardware_accelerated = false;
    std::vector<std::string> warnings;
};

/// Builds the PoC launch arguments for one instance. Never silently claims
/// hardware acceleration: if WHPX is unavailable the plan falls back to TCG and
/// records a warning.
[[nodiscard]] QemuLaunchPlan plan_launch(const core::InstanceConfig& config,
                                         const core::VirtualizationInfo& virtualization,
                                         const QemuLaunchOptions& options = {});

/// Quotes arguments for human-readable logs only. The result must never be
/// executed through a shell.
[[nodiscard]] std::string command_line_for_display(const std::vector<std::string>& argv);

} // namespace veldroid::virtualization
