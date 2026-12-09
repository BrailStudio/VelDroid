#include "veldroid/virtualization/qemu_command_builder.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <string>
#include <vector>

using veldroid::core::InstanceConfig;
using veldroid::core::VirtualizationInfo;
using veldroid::virtualization::QemuLaunchOptions;
using veldroid::virtualization::command_line_for_display;
using veldroid::virtualization::plan_launch;

namespace {

InstanceConfig base_config() {
    InstanceConfig config;
    config.id = "gaming";
    config.display_name = "My Gaming Instance";
    config.cpu_cores = 4;
    config.ram_mb = 4096;
    config.disk_image_path = "C:\\VMs\\VelDroid\\gaming\\system.qcow2";
    config.audio_enabled = true;
    return config;
}

bool has_pair(const std::vector<std::string>& argv, const std::string& first,
              const std::string& second) {
    for (std::size_t i = 0; i + 1 < argv.size(); ++i) {
        if (argv[i] == first && argv[i + 1] == second) {
            return true;
        }
    }
    return false;
}

bool has_argument(const std::vector<std::string>& argv, const std::string& value) {
    return std::find(argv.begin(), argv.end(), value) != argv.end();
}

const std::string* find_prefixed(const std::vector<std::string>& argv, const std::string& prefix) {
    for (const auto& argument : argv) {
        if (argument.rfind(prefix, 0) == 0) {
            return &argument;
        }
    }
    return nullptr;
}

VirtualizationInfo available_whpx() {
    VirtualizationInfo info;
    info.cpu_supported = true;
    info.whpx_available = true;
    return info;
}

} // namespace

TEST(QemuCommandBuilder, UsesWhpxAndHostCpuWhenAvailable) {
    const auto plan = plan_launch(base_config(), available_whpx());

    EXPECT_EQ(plan.accelerator, "whpx");
    EXPECT_TRUE(plan.hardware_accelerated);
    EXPECT_TRUE(plan.warnings.empty());
    EXPECT_TRUE(has_pair(plan.argv, "-accel", "whpx"));
    EXPECT_TRUE(has_pair(plan.argv, "-cpu", "host"));
    EXPECT_TRUE(has_pair(plan.argv, "-m", "4096M"));
    EXPECT_TRUE(has_pair(plan.argv, "-smp", "sockets=1,cores=4,threads=1"));
}

TEST(QemuCommandBuilder, FallsBackToTcgWithWarningWhenWhpxUnavailable) {
    const VirtualizationInfo no_whpx;
    const auto plan = plan_launch(base_config(), no_whpx);

    EXPECT_EQ(plan.accelerator, "tcg");
    EXPECT_FALSE(plan.hardware_accelerated);
    EXPECT_FALSE(plan.warnings.empty());
    EXPECT_FALSE(has_argument(plan.argv, "host"));
}

TEST(QemuCommandBuilder, HonoursExplicitTcgRequestWithoutClaimingAcceleration) {
    InstanceConfig config = base_config();
    config.accelerator = "tcg";

    const auto plan = plan_launch(config, available_whpx());
    EXPECT_EQ(plan.accelerator, "tcg");
    EXPECT_FALSE(plan.hardware_accelerated);
}

TEST(QemuCommandBuilder, ExplicitWhpxRequestFallsBackInsteadOfFailing) {
    InstanceConfig config = base_config();
    config.accelerator = "whpx";

    const auto plan = plan_launch(config, VirtualizationInfo{});
    EXPECT_EQ(plan.accelerator, "tcg");
    EXPECT_FALSE(plan.warnings.empty());
}

TEST(QemuCommandBuilder, KeepsPathsWithSpacesInOneArgument) {
    InstanceConfig config = base_config();
    config.disk_image_path = "C:\\My Virtual Machines\\VelDroid\\system.qcow2";

    const auto plan = plan_launch(config, available_whpx());
    const std::string* drive = find_prefixed(plan.argv, "file=");
    ASSERT_NE(drive, nullptr);
    EXPECT_NE(drive->find("C:\\My Virtual Machines\\VelDroid\\system.qcow2"),
              std::string::npos);
}

TEST(QemuCommandBuilder, EscapesCommasInDrivePaths) {
    InstanceConfig config = base_config();
    config.disk_image_path = "C:\\VMs\\odd,name\\system.qcow2";

    const auto plan = plan_launch(config, available_whpx());
    const std::string* drive = find_prefixed(plan.argv, "file=");
    ASSERT_NE(drive, nullptr);
    EXPECT_NE(drive->find("odd,,name"), std::string::npos);
}

TEST(QemuCommandBuilder, HeadlessModeDisablesDisplay) {
    QemuLaunchOptions options;
    options.headless = true;

    const auto plan = plan_launch(base_config(), available_whpx(), options);
    EXPECT_TRUE(has_pair(plan.argv, "-display", "none"));
}

TEST(QemuCommandBuilder, WindowedModeUsesSdl) {
    const auto plan = plan_launch(base_config(), available_whpx());
    EXPECT_TRUE(has_pair(plan.argv, "-display", "sdl"));
}

TEST(QemuCommandBuilder, OmitsAudioDevicesWhenDisabled) {
    InstanceConfig config = base_config();
    config.audio_enabled = false;

    const auto plan = plan_launch(config, available_whpx());
    EXPECT_FALSE(has_argument(plan.argv, "-audiodev"));
    EXPECT_FALSE(has_argument(plan.argv, "intel-hda"));
}

TEST(QemuCommandBuilder, IncludesAudioDevicesWhenEnabled) {
    const auto plan = plan_launch(base_config(), available_whpx());
    EXPECT_TRUE(has_argument(plan.argv, "-audiodev"));
    EXPECT_TRUE(has_argument(plan.argv, "intel-hda"));
}

TEST(QemuCommandBuilder, WarnsAndUsesDefaultDiskWhenPathMissing) {
    InstanceConfig config = base_config();
    config.disk_image_path.clear();

    const auto plan = plan_launch(config, available_whpx());
    const std::string* drive = find_prefixed(plan.argv, "file=");
    ASSERT_NE(drive, nullptr);
    EXPECT_NE(drive->find("instances/gaming/system.qcow2"), std::string::npos);
    EXPECT_FALSE(plan.warnings.empty());
}

TEST(QemuCommandBuilder, WarnsWhenRendererPreferenceIsNotImplemented) {
    InstanceConfig config = base_config();
    config.renderer = "gfxstream";

    const auto plan = plan_launch(config, available_whpx());
    EXPECT_FALSE(plan.warnings.empty());
    EXPECT_TRUE(has_pair(plan.argv, "-device", "virtio-gpu-pci"));
}

TEST(QemuCommandBuilder, UsesRawDiskFormatWhenRequested) {
    QemuLaunchOptions options;
    options.disk_format = "raw";

    const auto plan = plan_launch(base_config(), available_whpx(), options);
    const std::string* drive = find_prefixed(plan.argv, "file=");
    ASSERT_NE(drive, nullptr);
    EXPECT_NE(drive->find("format=raw"), std::string::npos);
    EXPECT_TRUE(plan.warnings.empty());
}

TEST(QemuCommandBuilder, WarnsAndFallsBackOnAnUnknownDiskFormat) {
    QemuLaunchOptions options;
    options.disk_format = "vmdk";

    const auto plan = plan_launch(base_config(), available_whpx(), options);
    const std::string* drive = find_prefixed(plan.argv, "file=");
    ASSERT_NE(drive, nullptr);
    EXPECT_NE(drive->find("format=qcow2"), std::string::npos);
    EXPECT_FALSE(plan.warnings.empty());
}

TEST(QemuCommandBuilder, RefusesOpenGlWithoutAGraphicsBridge) {
    QemuLaunchOptions options;
    options.request_gl = true;

    const auto plan = plan_launch(base_config(), available_whpx(), options);
    EXPECT_TRUE(has_pair(plan.argv, "-display", "sdl"));
    EXPECT_FALSE(has_argument(plan.argv, "sdl,gl=on"));
    EXPECT_FALSE(plan.warnings.empty());
}

TEST(QemuCommandBuilder, ReplacesCommasInInstanceNames) {
    InstanceConfig config = base_config();
    config.display_name = "Work, Play";

    const auto plan = plan_launch(config, available_whpx());
    EXPECT_TRUE(has_pair(plan.argv, "-name", "Work  Play"));
}

TEST(QemuCommandBuilder, FallsBackToAVisibleNameWhenEverythingIsEmpty) {
    InstanceConfig config = base_config();
    config.display_name.clear();
    config.id.clear();

    const auto plan = plan_launch(config, available_whpx());
    EXPECT_TRUE(has_pair(plan.argv, "-name", "VelDroid"));
}

TEST(QemuCommandBuilder, FallsBackToAVisibleNameWhenTheNameIsOnlySeparators) {
    InstanceConfig config = base_config();
    config.display_name = ",,,";

    const auto plan = plan_launch(config, available_whpx());
    EXPECT_TRUE(has_pair(plan.argv, "-name", "VelDroid"));
}

TEST(QemuCommandBuilder, CommandLineForDisplayQuotesSpaces) {
    const std::vector<std::string> argv = {"C:\\Program Files\\VelDroid\\qemu.exe", "-m", "4096M"};
    const std::string line = command_line_for_display(argv);

    EXPECT_EQ(line, "\"C:\\Program Files\\VelDroid\\qemu.exe\" -m 4096M");
}
