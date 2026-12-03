#include "veldroid/core/instance_config.hpp"

#include <gtest/gtest.h>

using veldroid::core::InstanceConfig;
using veldroid::core::PerformancePreset;
using veldroid::core::make_instance_id;
using veldroid::core::parse_instance_config;
using veldroid::core::to_json_string;
using veldroid::core::validate;

namespace {

InstanceConfig sample_config() {
    InstanceConfig config;
    config.id = "gaming";
    config.display_name = "Gaming instance";
    config.preset = PerformancePreset::High;
    config.cpu_cores = 6;
    config.ram_mb = 6144;
    config.width = 1600;
    config.height = 900;
    config.dpi = 320;
    config.fps_target = 90;
    config.disk_image_path = "C:\\VelDroid\\instances\\gaming\\system.qcow2";
    config.shared_folders = {"C:\\Users\\Public\\Downloads"};
    return config;
}

} // namespace

TEST(InstanceConfig, RoundTripsThroughJson) {
    const InstanceConfig original = sample_config();
    std::string error;
    const auto parsed = parse_instance_config(to_json_string(original), &error);

    ASSERT_TRUE(parsed.has_value()) << error;
    EXPECT_EQ(parsed->id, original.id);
    EXPECT_EQ(parsed->display_name, original.display_name);
    EXPECT_EQ(parsed->preset, original.preset);
    EXPECT_EQ(parsed->cpu_cores, original.cpu_cores);
    EXPECT_EQ(parsed->ram_mb, original.ram_mb);
    EXPECT_EQ(parsed->fps_target, original.fps_target);
    EXPECT_EQ(parsed->disk_image_path, original.disk_image_path);
    ASSERT_EQ(parsed->shared_folders.size(), 1U);
    EXPECT_EQ(parsed->shared_folders.front(), original.shared_folders.front());
}

TEST(InstanceConfig, AppliesSafeDefaultsForOlderPartialDocuments) {
    const std::string document = R"({
        "schema_version": 1,
        "id": "default",
        "display_name": "Default"
    })";

    std::string error;
    const auto parsed = parse_instance_config(document, &error);
    ASSERT_TRUE(parsed.has_value()) << error;
    EXPECT_EQ(parsed->ram_mb, 2048);
    EXPECT_EQ(parsed->cpu_cores, 2);
    EXPECT_EQ(parsed->fps_target, 60);
    EXPECT_EQ(parsed->preset, PerformancePreset::Medium);
    EXPECT_TRUE(parsed->audio_enabled);
}

TEST(InstanceConfig, RejectsMissingSchemaVersion) {
    std::string error;
    const auto parsed = parse_instance_config(R"({"id":"x","display_name":"X"})", &error);
    EXPECT_FALSE(parsed.has_value());
    EXPECT_NE(error.find("schema_version"), std::string::npos);
}

TEST(InstanceConfig, RejectsNewerSchemaVersion) {
    std::string error;
    const auto parsed =
        parse_instance_config(R"({"schema_version":99,"id":"x","display_name":"X"})", &error);
    EXPECT_FALSE(parsed.has_value());
    EXPECT_NE(error.find("newer"), std::string::npos);
}

TEST(InstanceConfig, RejectsMalformedJson) {
    std::string error;
    const auto parsed = parse_instance_config("{not json", &error);
    EXPECT_FALSE(parsed.has_value());
    EXPECT_FALSE(error.empty());
}

TEST(InstanceConfig, ValidationReportsUnsafeValues) {
    InstanceConfig config = sample_config();
    config.display_name.clear();
    config.ram_mb = 128;
    config.cpu_cores = 0;
    config.width = 100;

    const auto report = validate(config);
    EXPECT_FALSE(report.ok());
    EXPECT_GE(report.error_count(), 4U);
}

TEST(InstanceConfig, ValidationWarnsButAllowsUnvalidatedFps) {
    InstanceConfig config = sample_config();
    config.fps_target = 45;

    const auto report = validate(config);
    EXPECT_TRUE(report.ok());
    EXPECT_TRUE(report.has_warnings());
}

TEST(InstanceConfig, ValidationAcceptsDefaultInstance) {
    InstanceConfig config;
    config.id = "default";
    config.display_name = "VelDroid";

    EXPECT_TRUE(validate(config).ok());
}

TEST(InstanceConfig, InstanceIdsAreFilesystemSafe) {
    EXPECT_EQ(make_instance_id("My Cool Instance!"), "my-cool-instance");
    EXPECT_EQ(make_instance_id("  spaced  out  "), "spaced-out");
    EXPECT_EQ(make_instance_id("!!!"), "instance");
}

TEST(InstanceConfig, InstanceIdsAreTruncatedToSafeLength) {
    const std::string id = make_instance_id(std::string(120, 'a'));
    EXPECT_LE(id.size(), 48U);
    EXPECT_EQ(id, std::string(48, 'a'));
}
