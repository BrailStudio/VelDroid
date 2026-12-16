#include "veldroid/core/profile_advisor.hpp"

#include <gtest/gtest.h>

using veldroid::core::GpuInfo;
using veldroid::core::GpuVendor;
using veldroid::core::HardwareInfo;
using veldroid::core::PerformancePreset;
using veldroid::core::ResourceAllocation;
using veldroid::core::allocation_for_preset;
using veldroid::core::leaks_host_headroom;
using veldroid::core::recommend;
using veldroid::core::safe_ram_limit_mb;
using veldroid::core::safe_vcpu_limit;
using veldroid::core::validate_allocation;

namespace {

constexpr std::uint64_t kGb = 1024ULL * 1024ULL * 1024ULL;

HardwareInfo host(std::uint64_t ram_gb, std::uint32_t logical_cores, GpuVendor gpu) {
    HardwareInfo info;
    info.cpu.physical_cores = logical_cores / 2;
    info.cpu.logical_cores = logical_cores;
    info.memory.total_bytes = ram_gb * kGb;
    info.memory.available_bytes = (ram_gb * kGb) / 2;
    info.gpu.vendor = gpu;
    info.gpu.name = "Test GPU";
    info.os.build_number = 22631;
    return info;
}

} // namespace

TEST(ProfileAdvisor, RecommendsHighForCapableHost) {
    const auto result = recommend(host(32, 16, GpuVendor::Nvidia));

    EXPECT_EQ(result.preset, PerformancePreset::High);
    EXPECT_LE(result.allocation.vcpus, 8);
    EXPECT_LE(result.allocation.ram_mb, 8192);
    EXPECT_FALSE(result.rationale.empty());
}

TEST(ProfileAdvisor, RecommendsMediumForMainstreamHost) {
    const auto result = recommend(host(8, 8, GpuVendor::Intel));

    EXPECT_EQ(result.preset, PerformancePreset::Medium);
    EXPECT_LE(result.allocation.vcpus, 7);
    EXPECT_LE(result.allocation.ram_mb, 4096);
}

TEST(ProfileAdvisor, RecommendsLowForLimitedHost) {
    const auto result = recommend(host(4, 4, GpuVendor::Intel));

    EXPECT_EQ(result.preset, PerformancePreset::Low);
    EXPECT_LE(result.allocation.vcpus, 3);
    EXPECT_LE(result.allocation.ram_mb, 2048);
}

TEST(ProfileAdvisor, UnknownHostFallsBackToConservativeProfile) {
    HardwareInfo unknown;
    const auto result = recommend(unknown);

    EXPECT_EQ(result.preset, PerformancePreset::Low);
    EXPECT_LT(result.allocation.ram_mb, 4096);
    EXPECT_FALSE(result.rationale.empty());
}

TEST(ProfileAdvisor, NeverAllocatesAllLogicalProcessors) {
    const auto result = recommend(host(16, 4, GpuVendor::Amd));
    EXPECT_LT(result.allocation.vcpus, 4);
}

TEST(ProfileAdvisor, NeverAllocatesMoreThanHalfOfHostMemory) {
    const auto result = recommend(host(8, 8, GpuVendor::Intel));
    EXPECT_LE(result.allocation.ram_mb, 4096);
}

TEST(ProfileAdvisor, RejectsAllocationThatStarvesWindows) {
    const auto info = host(16, 8, GpuVendor::Nvidia);
    const ResourceAllocation greedy{4, 15000, 1920, 1080, 320, 60};

    const auto report = validate_allocation(info, greedy);
    EXPECT_FALSE(report.ok());
}

TEST(ProfileAdvisor, RejectsAllocationOfEveryCpu) {
    const auto info = host(16, 8, GpuVendor::Nvidia);
    const ResourceAllocation greedy{8, 4096, 1920, 1080, 320, 60};

    const auto report = validate_allocation(info, greedy);
    EXPECT_FALSE(report.ok());
}

TEST(ProfileAdvisor, AcceptsRecommendedAllocation) {
    const auto info = host(16, 8, GpuVendor::Nvidia);
    const auto result = recommend(info);

    const auto report = validate_allocation(info, result.allocation);
    const std::string detail = report.issues().empty() ? std::string{} : report.issues().front().message;
    EXPECT_TRUE(report.ok()) << detail;
}

TEST(ProfileAdvisor, WarnsWhenFpsTargetIsOptimistic) {
    const auto info = host(16, 8, GpuVendor::Nvidia);
    const ResourceAllocation allocation{4, 4096, 1920, 1080, 320, 144};

    const auto report = validate_allocation(info, allocation);
    EXPECT_TRUE(report.ok());
    EXPECT_TRUE(report.has_warnings());
}

TEST(ProfileAdvisor, HeadroomCheckMatchesReserve) {
    const auto info = host(16, 8, GpuVendor::Nvidia);
    EXPECT_TRUE(leaks_host_headroom(info, ResourceAllocation{4, 15000, 1920, 1080, 320, 60}));
    EXPECT_FALSE(leaks_host_headroom(info, ResourceAllocation{4, 4096, 1920, 1080, 320, 60}));
}

TEST(ProfileAdvisor, SafeLimitsMatchTheHostBudget) {
    const auto info = host(8, 8, GpuVendor::Intel);

    EXPECT_EQ(safe_ram_limit_mb(info), 4096);
    EXPECT_EQ(safe_vcpu_limit(info), 7);
}

TEST(ProfileAdvisor, SafeLimitsCapGuestRamAtEightGigabytes) {
    const auto info = host(32, 16, GpuVendor::Nvidia);

    EXPECT_EQ(safe_ram_limit_mb(info), 8192);
    EXPECT_EQ(safe_vcpu_limit(info), 15);
}

TEST(ProfileAdvisor, SafeLimitsOnUnknownHostStayConservative) {
    const HardwareInfo unknown;

    EXPECT_EQ(safe_ram_limit_mb(unknown), 2048);
    EXPECT_EQ(safe_vcpu_limit(unknown), 1);
}

TEST(ProfileAdvisor, SafeLimitsNeverOfferAnUnsafeAllocation) {
    const auto info = host(16, 8, GpuVendor::Nvidia);
    const ResourceAllocation at_ceiling{safe_vcpu_limit(info), safe_ram_limit_mb(info), 1920, 1080, 320, 60};

    const auto report = validate_allocation(info, at_ceiling);
    EXPECT_TRUE(report.ok());
    EXPECT_FALSE(leaks_host_headroom(info, at_ceiling));
}

TEST(ProfileAdvisor, PresetAllocationMatchesTheRecommendation) {
    const auto info = host(8, 8, GpuVendor::Intel);

    const auto medium = allocation_for_preset(PerformancePreset::Medium, info);
    ASSERT_TRUE(medium.has_value());
    EXPECT_EQ(medium->vcpus, 4);
    EXPECT_EQ(medium->ram_mb, 4096);
    EXPECT_EQ(medium->width, 1920);
    EXPECT_EQ(medium->height, 1080);
    EXPECT_EQ(medium->dpi, 320);
    EXPECT_EQ(medium->fps_target, 60);
}

TEST(ProfileAdvisor, PresetAllocationClampsToCoresAndMemory) {
    const auto info = host(4, 4, GpuVendor::Intel);

    const auto high = allocation_for_preset(PerformancePreset::High, info);
    ASSERT_TRUE(high.has_value());
    EXPECT_EQ(high->vcpus, 3);
    EXPECT_EQ(high->ram_mb, 2048);
    EXPECT_EQ(high->fps_target, 120);
}

TEST(ProfileAdvisor, CustomHasNoFixedPresetAllocation) {
    const auto info = host(16, 8, GpuVendor::Nvidia);
    EXPECT_FALSE(allocation_for_preset(PerformancePreset::Custom, info).has_value());
}
