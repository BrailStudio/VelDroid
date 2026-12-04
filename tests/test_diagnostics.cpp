#include "veldroid/core/diagnostics.hpp"

#include "veldroid/core/hardware_probe.hpp"
#include "veldroid/core/version.hpp"

#include <gtest/gtest.h>
#include <nlohmann/json.hpp>

#include <atomic>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

namespace fs = std::filesystem;

using veldroid::core::collect_diagnostics;
using veldroid::core::describe_support_bundle;
using veldroid::core::diagnostics_to_json;
using veldroid::core::diagnostics_to_text;
using veldroid::core::export_support_bundle;
using veldroid::core::format_bytes;
using veldroid::core::GpuVendor;
using veldroid::core::HardwareInfo;
using veldroid::core::plan_support_bundle;
using veldroid::core::StaticHardwareProbe;
using veldroid::core::SupportBundleFile;
using veldroid::core::SupportBundlePlan;
using veldroid::core::SupportBundlePolicy;

std::string unique_name(std::string_view prefix) {
    static std::atomic<std::uint64_t> counter{0};
    const auto ticks = std::chrono::steady_clock::now().time_since_epoch().count();
    return std::string(prefix) + "-" + std::to_string(ticks) + "-" +
           std::to_string(counter.fetch_add(1));
}

class TempDirectory {
public:
    TempDirectory() : path_(fs::temp_directory_path() / unique_name("veldroid-diag-test")) {
        std::error_code ignored;
        fs::create_directories(path_, ignored);
    }
    ~TempDirectory() {
        std::error_code ignored;
        fs::remove_all(path_, ignored);
    }

    TempDirectory(const TempDirectory&) = delete;
    TempDirectory& operator=(const TempDirectory&) = delete;

    const fs::path& path() const { return path_; }

private:
    fs::path path_;
};

HardwareInfo full_hardware() {
    HardwareInfo info;
    info.cpu.vendor = "GenuineIntel";
    info.cpu.model = "Test CPU";
    info.cpu.physical_cores = 8;
    info.cpu.logical_cores = 16;
    info.cpu.virtualization_firmware_enabled = true;
    info.cpu.nested_paging_supported = true;
    info.memory.total_bytes = 32ULL * 1024ULL * 1024ULL * 1024ULL;
    info.memory.available_bytes = 16ULL * 1024ULL * 1024ULL * 1024ULL;
    info.gpu.vendor = GpuVendor::Nvidia;
    info.gpu.name = "Test GPU";
    info.gpu.driver_version = "1.2.3";
    info.gpu.d3d11_supported = true;
    info.os.name = "Windows 11";
    info.os.major_version = 10;
    info.os.build_number = 22631;
    info.os.is_64_bit = true;
    info.storage.free_bytes = 500ULL * 1024ULL * 1024ULL * 1024ULL;
    info.storage.solid_state_known = true;
    info.storage.solid_state = true;
    info.virtualization.cpu_supported = true;
    info.virtualization.whpx_available = true;
    info.virtualization.hypervisor_present = true;
    info.virtualization.detail = "WHPX is available for CPU acceleration.";
    return info;
}

bool contains(const std::string& text, std::string_view needle) {
    return text.find(needle) != std::string::npos;
}

std::string read_text(const fs::path& path) {
    std::ifstream stream(path, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(stream),
                       std::istreambuf_iterator<char>());
}

void write_text(const fs::path& path, std::string_view text) {
    std::ofstream stream(path, std::ios::binary | std::ios::trunc);
    stream.write(text.data(), static_cast<std::streamsize>(text.size()));
}

bool listed_as_unmeasured(const nlohmann::json& report, std::string_view field) {
    for (const auto& entry : report["unmeasured_fields"]) {
        if (entry.is_string() && entry.get<std::string>() == field) {
            return true;
        }
    }
    return false;
}

} // namespace

TEST(Diagnostics, ByteFormattingUsesBinaryUnits) {
    EXPECT_EQ(format_bytes(0), "0 bytes");
    EXPECT_EQ(format_bytes(1024), "1.0 KiB");
    EXPECT_EQ(format_bytes(1536), "1.5 KiB");
    EXPECT_EQ(format_bytes(32ULL * 1024ULL * 1024ULL), "32.0 MiB");
}

TEST(Diagnostics, FullReportIsReadableAndStructured) {
    const auto probe = StaticHardwareProbe(full_hardware());
    const auto report = collect_diagnostics(probe, "gaming", 1'700'000'000'000);

    EXPECT_EQ(report.product_name, "VelDroid");
    EXPECT_EQ(report.product_version, veldroid::kVersionString);
    EXPECT_EQ(report.instance_id, "gaming");
    EXPECT_EQ(report.hardware_backend, "static");

    const auto text = diagnostics_to_text(report);
    EXPECT_TRUE(contains(text, "VelDroid 0.1.0 diagnostics"));
    EXPECT_TRUE(contains(text, "Generated: 2023-11-14T22:13:20Z"));
    EXPECT_TRUE(contains(text, "Instance: gaming"));
    EXPECT_TRUE(contains(text, "Test CPU"));
    EXPECT_TRUE(contains(text, "8 physical / 16 logical"));
    EXPECT_TRUE(contains(text, "WHPX: available"));
    EXPECT_TRUE(contains(text, "D3D11: confirmed"));
    EXPECT_TRUE(contains(text, "Vulkan: not confirmed"));
    EXPECT_TRUE(contains(text, "Media: solid state"));
    EXPECT_FALSE(contains(text, "Not measured"));

    const auto json = nlohmann::json::parse(diagnostics_to_json(report));
    EXPECT_EQ(json["schema"], "veldroid.diagnostics.v1");
    EXPECT_EQ(json["product"], "VelDroid");
    EXPECT_EQ(json["version"], veldroid::kVersionString);
    EXPECT_EQ(json["generated_at_ms"], 1'700'000'000'000);
    EXPECT_EQ(json["instance_id"], "gaming");
    EXPECT_EQ(json["hardware_backend"], "static");
    EXPECT_EQ(json["hardware"]["cpu"]["model"], "Test CPU");
    EXPECT_EQ(json["hardware"]["gpu"]["vendor"], "nvidia");
    EXPECT_TRUE(json["hardware"]["virtualization"]["whpx_available"].get<bool>());
    EXPECT_TRUE(json["unmeasured_fields"].empty());
    EXPECT_TRUE(json["facts"].empty());
}

TEST(Diagnostics, MissingMeasurementsAreNotReportedAsZero) {
    const auto probe = StaticHardwareProbe(HardwareInfo{});
    const auto report = collect_diagnostics(probe, "", 123);

    const auto text = diagnostics_to_text(report);
    EXPECT_TRUE(contains(text, "CPU: Not measured"));
    EXPECT_TRUE(contains(text, "Cores: Not measured"));
    EXPECT_TRUE(contains(text, "Memory: Not measured total"));
    EXPECT_TRUE(contains(text, "Media: Not measured"));
    EXPECT_TRUE(contains(text, "WHPX: not available"));
    EXPECT_FALSE(contains(text, "0 physical"));

    const auto json = nlohmann::json::parse(diagnostics_to_json(report));
    EXPECT_TRUE(listed_as_unmeasured(json, "cpu.model"));
    EXPECT_TRUE(listed_as_unmeasured(json, "memory.total_bytes"));
    EXPECT_TRUE(listed_as_unmeasured(json, "os.build_number"));
    EXPECT_TRUE(listed_as_unmeasured(json, "virtualization.detail"));
    EXPECT_EQ(json["instance_id"], "");
}

TEST(Diagnostics, UnsafeInstanceIdsAreNeverIncluded) {
    const auto probe = StaticHardwareProbe(HardwareInfo{});
    const auto report = collect_diagnostics(probe, "../escape", 123);

    EXPECT_TRUE(report.instance_id.empty());
    ASSERT_EQ(report.facts.size(), 1U);
    EXPECT_EQ(report.facts.front().name, "instance_id");
    EXPECT_TRUE(contains(diagnostics_to_text(report), "not included"));
    EXPECT_EQ(nlohmann::json::parse(diagnostics_to_json(report))["instance_id"], "");
}

TEST(Diagnostics, NewlinesInFactsCannotBreakTheReport) {
    auto report = collect_diagnostics(StaticHardwareProbe(HardwareInfo{}), "", 123);
    report.facts.push_back({"renderer", "software\nrenderer"});
    report.instance_id = "gaming\nmore";

    const auto text = diagnostics_to_text(report);
    EXPECT_TRUE(contains(text, "software renderer"));
    EXPECT_NE(text.find("gaming more"), std::string::npos);

    const auto json = nlohmann::json::parse(diagnostics_to_json(report));
    EXPECT_EQ(json["facts"]["renderer"], "software renderer");
    EXPECT_EQ(json["instance_id"], "gaming more");
}

TEST(Diagnostics, PlanListsEveryPathAndExclusion) {
    TempDirectory directory;
    const auto source = directory.path() / "app.log";
    write_text(source, "hello\n");

    const auto report = collect_diagnostics(StaticHardwareProbe(HardwareInfo{}), "", 123);
    std::string error;
    const auto plan = plan_support_bundle(
        report, directory.path() / "bundle",
        std::vector<SupportBundleFile>{{source, "app.log"}}, SupportBundlePolicy{}, error);

    ASSERT_TRUE(error.empty()) << error;
    EXPECT_EQ(plan.destination, directory.path() / "bundle");
    EXPECT_EQ(plan.files.size(), 1U);
    EXPECT_EQ(plan.total_bytes, 6U);

    const auto preview = describe_support_bundle(plan);
    EXPECT_TRUE(contains(preview, source.string()));
    EXPECT_TRUE(contains(preview, "app.log"));
    EXPECT_TRUE(contains(preview, "Never included"));
    EXPECT_TRUE(contains(preview, "explicit consent"));
    EXPECT_TRUE(contains(preview, "diagnostics.txt"));
}

TEST(Diagnostics, ExportRequiresConsentAndWritesOnlyPlannedFiles) {
    TempDirectory directory;
    const auto source = directory.path() / "app.log";
    write_text(source, "hello\n");
    const auto destination = directory.path() / "bundle";

    const auto report = collect_diagnostics(StaticHardwareProbe(HardwareInfo{}), "", 123);
    std::string error;
    const auto plan = plan_support_bundle(
        report, destination, std::vector<SupportBundleFile>{{source, "app.log"}},
        SupportBundlePolicy{}, error);
    ASSERT_TRUE(error.empty()) << error;

    EXPECT_FALSE(export_support_bundle(plan, false, error));
    EXPECT_TRUE(contains(error, "consent"));
    EXPECT_FALSE(fs::exists(destination));

    error.clear();
    ASSERT_TRUE(export_support_bundle(plan, true, error)) << error;
    EXPECT_TRUE(fs::is_directory(destination));
    EXPECT_EQ(read_text(destination / "app.log"), "hello\n");
    EXPECT_TRUE(contains(read_text(destination / "diagnostics.txt"), "Not measured"));

    const auto json = nlohmann::json::parse(read_text(destination / "diagnostics.json"));
    EXPECT_EQ(json["schema"], "veldroid.diagnostics.v1");

    error.clear();
    EXPECT_FALSE(export_support_bundle(plan, true, error));
    EXPECT_TRUE(contains(error, "not empty"));
}

TEST(Diagnostics, ExportIntoAnExistingEmptyDirectoryIsAllowed) {
    TempDirectory directory;
    const auto source = directory.path() / "app.log";
    write_text(source, "data");
    const auto destination = directory.path() / "bundle";
    ASSERT_TRUE(fs::create_directory(destination));

    const auto report = collect_diagnostics(StaticHardwareProbe(HardwareInfo{}), "", 123);
    std::string error;
    const auto plan = plan_support_bundle(
        report, destination, std::vector<SupportBundleFile>{{source, "app.log"}},
        SupportBundlePolicy{}, error);
    ASSERT_TRUE(error.empty()) << error;
    EXPECT_TRUE(export_support_bundle(plan, true, error)) << error;
    EXPECT_TRUE(fs::exists(destination / "app.log"));
}

TEST(Diagnostics, ExportRefusesADestinationThatIsNotADirectory) {
    TempDirectory directory;
    const auto source = directory.path() / "app.log";
    write_text(source, "data");
    const auto destination = directory.path() / "file";
    write_text(destination, "occupied");

    const auto report = collect_diagnostics(StaticHardwareProbe(HardwareInfo{}), "", 123);
    std::string error;
    const auto plan = plan_support_bundle(
        report, destination, std::vector<SupportBundleFile>{{source, "app.log"}},
        SupportBundlePolicy{}, error);
    ASSERT_TRUE(error.empty()) << error;

    EXPECT_FALSE(export_support_bundle(plan, true, error));
    EXPECT_TRUE(contains(error, "not a directory"));
    EXPECT_EQ(read_text(destination), "occupied");
}

TEST(Diagnostics, PlanRejectsUnsafeNamesAndReservedFiles) {
    TempDirectory directory;
    const auto source = directory.path() / "app.log";
    write_text(source, "hello\n");
    const auto report = collect_diagnostics(StaticHardwareProbe(HardwareInfo{}), "", 123);

    std::string error;
    auto plan = plan_support_bundle(
        report, directory.path() / "a",
        std::vector<SupportBundleFile>{{source, "../escape.log"}},
        SupportBundlePolicy{}, error);
    EXPECT_FALSE(error.empty());
    EXPECT_TRUE(plan.destination.empty());

    plan = plan_support_bundle(
        report, directory.path() / "b",
        std::vector<SupportBundleFile>{{source, "sub/dir.log"}},
        SupportBundlePolicy{}, error);
    EXPECT_TRUE(contains(error, "unsafe"));
    EXPECT_TRUE(plan.destination.empty());

    plan = plan_support_bundle(
        report, directory.path() / "c",
        std::vector<SupportBundleFile>{{source, "Diagnostics.TXT"}},
        SupportBundlePolicy{}, error);
    EXPECT_TRUE(contains(error, "reserved"));
    EXPECT_TRUE(plan.destination.empty());

    plan = plan_support_bundle(
        report, directory.path() / "d",
        std::vector<SupportBundleFile>{{source, ".hidden"}},
        SupportBundlePolicy{}, error);
    EXPECT_TRUE(contains(error, "unsafe"));
    EXPECT_TRUE(plan.destination.empty());
}

TEST(Diagnostics, PlanRejectsMissingFilesDuplicatesAndLimits) {
    TempDirectory directory;
    const auto source = directory.path() / "app.log";
    write_text(source, "hello\n");
    const auto report = collect_diagnostics(StaticHardwareProbe(HardwareInfo{}), "", 123);

    std::string error;
    auto plan = plan_support_bundle(
        report, directory.path() / "a",
        std::vector<SupportBundleFile>{{directory.path() / "absent.log", "app.log"}},
        SupportBundlePolicy{}, error);
    EXPECT_TRUE(contains(error, "not a regular file"));
    EXPECT_TRUE(plan.destination.empty());

    plan = plan_support_bundle(
        report, directory.path() / "b",
        std::vector<SupportBundleFile>{{source, "app.log"}, {source, "app.log"}},
        SupportBundlePolicy{}, error);
    EXPECT_TRUE(contains(error, "duplicate"));
    EXPECT_TRUE(plan.destination.empty());

    plan = plan_support_bundle(
        report, directory.path() / "c",
        std::vector<SupportBundleFile>{{source, "app.log"}},
        SupportBundlePolicy{32U * 1024U * 1024U, 0}, error);
    EXPECT_TRUE(contains(error, "too many"));
    EXPECT_TRUE(plan.destination.empty());

    plan = plan_support_bundle(
        report, directory.path() / "d",
        std::vector<SupportBundleFile>{{source, "app.log"}},
        SupportBundlePolicy{1, 16}, error);
    EXPECT_TRUE(contains(error, "size cap"));
    EXPECT_TRUE(plan.destination.empty());

    plan = plan_support_bundle(
        report, directory.path() / "e",
        std::vector<SupportBundleFile>{{source, "app.log"}},
        SupportBundlePolicy{0, 16}, error);
    EXPECT_TRUE(contains(error, "greater than zero"));
    EXPECT_TRUE(plan.destination.empty());

    plan = plan_support_bundle(report, {}, {}, SupportBundlePolicy{}, error);
    EXPECT_TRUE(contains(error, "destination"));
    EXPECT_TRUE(plan.destination.empty());
}

TEST(Diagnostics, PlanRejectsADirectoryAsASource) {
    TempDirectory directory;
    const auto report = collect_diagnostics(StaticHardwareProbe(HardwareInfo{}), "", 123);
    std::string error;
    const auto plan = plan_support_bundle(
        report, directory.path() / "bundle",
        std::vector<SupportBundleFile>{{directory.path(), "app.log"}},
        SupportBundlePolicy{}, error);
    EXPECT_TRUE(contains(error, "not a regular file"));
    EXPECT_TRUE(plan.destination.empty());
}

TEST(Diagnostics, ExportRefusesAnInvalidPlan) {
    TempDirectory directory;
    SupportBundlePlan plan;
    plan.destination = directory.path() / "bundle";
    plan.report = collect_diagnostics(StaticHardwareProbe(HardwareInfo{}), "", 123);
    plan.files.push_back({directory.path() / "absent.log", "app.log"});

    std::string error;
    EXPECT_FALSE(export_support_bundle(plan, true, error));
    EXPECT_TRUE(contains(error, "not a regular file"));
    EXPECT_FALSE(fs::exists(plan.destination));
}
