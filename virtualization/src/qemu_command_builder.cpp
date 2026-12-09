#include "veldroid/virtualization/qemu_command_builder.hpp"

#include <algorithm>
#include <array>

namespace veldroid::virtualization {

namespace {

std::string megabytes(int value) {
    return std::to_string(value) + "M";
}

/// QEMU -drive separates options with commas. A comma inside a filename is
/// escaped by doubling it, so the path never splits the option list.
std::string escape_drive_value(std::string value) {
    std::string escaped;
    escaped.reserve(value.size());
    for (const char ch : value) {
        if (ch == ',') {
            escaped += ',';
        }
        escaped += ch;
    }
    return escaped;
}

bool needs_quotes(const std::string& argument) {
    return argument.find_first_of(" \t\"") != std::string::npos;
}

/// `-name` treats commas as suboption separators and has no escape syntax. A
/// user-visible instance name must never split the option or smuggle control
/// characters into a log, so those characters become spaces.
std::string sanitize_name(std::string value) {
    for (char& ch : value) {
        if (ch == ',' || ch == '"' || static_cast<unsigned char>(ch) < 0x20U) {
            ch = ' ';
        }
    }
    if (value.find_first_not_of(' ') == std::string::npos) {
        return "VelDroid";
    }
    return value;
}

} // namespace

std::string command_line_for_display(const std::vector<std::string>& argv) {
    std::string line;
    for (const auto& argument : argv) {
        if (!line.empty()) {
            line += ' ';
        }
        if (needs_quotes(argument)) {
            line += '"';
            line += argument;
            line += '"';
        } else {
            line += argument;
        }
    }
    return line;
}

QemuLaunchPlan plan_launch(const core::InstanceConfig& config,
                           const core::VirtualizationInfo& virtualization,
                           const QemuLaunchOptions& options) {
    QemuLaunchPlan plan;

    std::string accelerator = options.forced_accelerator;
    if (accelerator.empty()) {
        accelerator = config.accelerator;
    }
    if (accelerator.empty() || accelerator == "auto") {
        accelerator = virtualization.whpx_available ? "whpx" : "tcg";
    }
    if (accelerator == "whpx" && !virtualization.whpx_available) {
        plan.warnings.push_back("WHPX was requested but is not available. Falling back to TCG "
                                "software emulation; expect very low performance. VelDroid will "
                                "not change Windows security settings for you.");
        accelerator = "tcg";
    }
    if (accelerator == "tcg") {
        plan.warnings.push_back("Running without hardware CPU acceleration (TCG). This is a "
                                "compatibility fallback, not a supported gaming configuration.");
    }

    plan.accelerator = accelerator;
    plan.hardware_accelerated = accelerator == "whpx";

    std::string disk_path = config.disk_image_path;
    if (disk_path.empty()) {
        disk_path = "instances/" + (config.id.empty() ? std::string("default") : config.id) +
                    "/system.qcow2";
        plan.warnings.push_back("No disk image path was configured; using the default instance "
                                "location '" +
                                disk_path + "'.");
    }

    const std::string display_name = config.display_name.empty() ? config.id : config.display_name;

    auto& argv = plan.argv;
    argv.push_back(options.qemu_path);

    argv.push_back("-name");
    argv.push_back(sanitize_name(display_name));

    argv.push_back("-machine");
    argv.push_back(options.machine_type);

    argv.push_back("-accel");
    argv.push_back(accelerator);

    if (plan.hardware_accelerated) {
        argv.push_back("-cpu");
        argv.push_back("host");
    }

    argv.push_back("-m");
    argv.push_back(megabytes(config.ram_mb));

    argv.push_back("-smp");
    argv.push_back("sockets=1,cores=" + std::to_string(config.cpu_cores) + ",threads=1");

    argv.push_back("-drive");
    std::string disk_format = options.disk_format;
    if (disk_format != "qcow2" && disk_format != "raw") {
        plan.warnings.push_back("Unsupported disk format '" + disk_format +
                                "'; falling back to qcow2. No image was converted.");
        disk_format = "qcow2";
    }
    argv.push_back("file=" + escape_drive_value(disk_path) + ",if=virtio,format=" + disk_format +
                   ",discard=unmap");

    // Graphics: the bridge is not implemented yet. virtio-gpu-pci is the only
    // device this build can claim to configure, and it is 2D without virgl.
    argv.push_back("-device");
    argv.push_back("virtio-gpu-pci");
    argv.push_back("-vga");
    argv.push_back("none");

    argv.push_back("-display");
    const std::string display_option = options.headless ? "none" : "sdl";
    if (options.request_gl) {
        plan.warnings.push_back(
            "OpenGL was requested, but no graphics bridge is implemented in this build. "
            "The display stays on plain SDL and virtio-gpu-pci 2D; no GPU acceleration is "
            "claimed.");
    }
    argv.push_back(display_option);

    // Absolute pointer and keyboard make touch mapping and key injection
    // deterministic instead of depending on PS/2 relative movement.
    argv.push_back("-device");
    argv.push_back("virtio-tablet-pci");
    argv.push_back("-device");
    argv.push_back("virtio-keyboard-pci");

    argv.push_back("-netdev");
    argv.push_back("user,id=net0");
    argv.push_back("-device");
    argv.push_back("virtio-net-pci,netdev=net0");

    if (config.audio_enabled) {
        argv.push_back("-audiodev");
        argv.push_back("dsound,id=audio0");
        argv.push_back("-device");
        argv.push_back("intel-hda");
        argv.push_back("-device");
        argv.push_back("hda-duplex,audiodev=audio0");
    }

    argv.push_back("-rtc");
    argv.push_back("base=utc");

    if (config.renderer != "auto") {
        plan.warnings.push_back("Renderer preference '" + config.renderer +
                                "' is recorded, but no graphics bridge is implemented in this "
                                "build. virtio-gpu-pci (2D, no GPU acceleration) will be used.");
    }

    return plan;
}

} // namespace veldroid::virtualization
