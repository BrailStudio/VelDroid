#include "support/arsc_builder.hpp"

#include "veldroid/packages/resource_table.hpp"

#include <gtest/gtest.h>

#include <cstdint>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace packages = veldroid::packages;
using veldroid::test::ArscEncoding;
using veldroid::test::ArscEntry;
using veldroid::test::ArscTypeChunk;
using veldroid::test::build_arsc;

namespace {

constexpr std::uint8_t kPackageId = 0x7FU;
constexpr std::uint8_t kTypeId = 0x01U;

constexpr std::uint32_t resource_id(std::uint32_t package_id, std::uint32_t type_id,
                                     std::uint32_t entry_index) {
    return (package_id << 24U) | (type_id << 16U) | entry_index;
}

constexpr std::uint32_t kLabelId = resource_id(kPackageId, kTypeId, 0U);

ArscTypeChunk chunk(bool default_config, std::vector<ArscEntry> entries) {
    ArscTypeChunk result;
    result.default_config = default_config;
    result.entries = std::move(entries);
    return result;
}

packages::ResourceStringLookup lookup(const std::vector<std::uint8_t>& table,
                                      std::uint32_t id) {
    return packages::resolve_string_resource(std::span<const std::uint8_t>(table), id);
}

} // namespace

TEST(ResourceTable, ResolvesDefaultString) {
    const auto table = build_arsc({chunk(true, {{"Hollow Knight"}})});

    const auto result = lookup(table, kLabelId);

    ASSERT_TRUE(result.resolved);
    EXPECT_EQ(result.value, "Hollow Knight");
    EXPECT_TRUE(result.error.empty());
}

TEST(ResourceTable, PrefersDefaultConfigurationOverFallback) {
    const auto table = build_arsc({
        chunk(false, {{"Generic"}}),
        chunk(true, {{"Preferred"}}),
    });

    const auto result = lookup(table, kLabelId);

    ASSERT_TRUE(result.resolved);
    EXPECT_EQ(result.value, "Preferred");
}

TEST(ResourceTable, FallsBackToNonDefaultConfiguration) {
    const auto table = build_arsc({chunk(false, {{"Nur Deutsch"}})});

    const auto result = lookup(table, kLabelId);

    ASSERT_TRUE(result.resolved);
    EXPECT_EQ(result.value, "Nur Deutsch");
    EXPECT_TRUE(result.error.empty());
}

TEST(ResourceTable, ResolvesThroughOffset16Encoding) {
    const auto table = build_arsc({chunk(true, {{"First"}, {"Second"}})}, kPackageId, kTypeId,
                                  ArscEncoding::Offset16);

    const auto second = lookup(table, resource_id(kPackageId, kTypeId, 1U));

    ASSERT_TRUE(second.resolved);
    EXPECT_EQ(second.value, "Second");
}

TEST(ResourceTable, ResolvesThroughSparseEncoding) {
    const auto table = build_arsc({chunk(true, {{"First"}, {"Second"}})}, kPackageId, kTypeId,
                                  ArscEncoding::Sparse);

    const auto second = lookup(table, resource_id(kPackageId, kTypeId, 1U));

    ASSERT_TRUE(second.resolved);
    EXPECT_EQ(second.value, "Second");
}

TEST(ResourceTable, ReportsMissingPackage) {
    const auto table = build_arsc({chunk(true, {{"Label"}})});

    const auto result = lookup(table, resource_id(0x7EU, kTypeId, 0U));

    EXPECT_FALSE(result.resolved);
    EXPECT_NE(result.error.find("no package"), std::string::npos);
}

TEST(ResourceTable, UnknownTypeOrEntryIsUnresolvedWithoutError) {
    const auto table = build_arsc({chunk(true, {{"Label"}})});

    const auto wrong_type = lookup(table, resource_id(kPackageId, 0x02U, 0U));
    const auto wrong_entry = lookup(table, resource_id(kPackageId, kTypeId, 5U));

    EXPECT_FALSE(wrong_type.resolved);
    EXPECT_TRUE(wrong_type.error.empty());
    EXPECT_FALSE(wrong_entry.resolved);
    EXPECT_TRUE(wrong_entry.error.empty());
}

TEST(ResourceTable, ComplexEntryDoesNotResolve) {
    const auto table = build_arsc({chunk(true, {{"", true}})});

    const auto result = lookup(table, kLabelId);

    EXPECT_FALSE(result.resolved);
    EXPECT_TRUE(result.error.empty());
}

TEST(ResourceTable, ReferenceValueDoesNotResolve) {
    const auto table = build_arsc({chunk(true, {{"@string/base", false, 0x01U}})});

    const auto result = lookup(table, kLabelId);

    EXPECT_FALSE(result.resolved);
    EXPECT_TRUE(result.error.empty());
}

TEST(ResourceTable, IntegerValueDoesNotResolve) {
    const auto table = build_arsc({chunk(true, {{"42", false, 0x10U}})});

    const auto result = lookup(table, kLabelId);

    EXPECT_FALSE(result.resolved);
    EXPECT_TRUE(result.error.empty());
}

TEST(ResourceTable, TruncatedTableReportsAnError) {
    auto table = build_arsc({chunk(true, {{"Label"}})});
    table.pop_back();

    const auto result = lookup(table, kLabelId);

    EXPECT_FALSE(result.resolved);
    EXPECT_FALSE(result.error.empty());
}

TEST(ResourceTable, TooSmallBufferReportsAnError) {
    const std::vector<std::uint8_t> table{0x02U, 0x00U, 0x0CU, 0x00U};

    const auto result = lookup(table, kLabelId);

    EXPECT_FALSE(result.resolved);
    EXPECT_FALSE(result.error.empty());
}

TEST(ResourceTable, NonTableChunkReportsAnError) {
    // A minimal well-formed chunk of the unrelated XML type.
    const std::vector<std::uint8_t> table{0x03U, 0x00U, 0x08U, 0x00U,
                                          0x08U, 0x00U, 0x00U, 0x00U};

    const auto result = lookup(table, kLabelId);

    EXPECT_FALSE(result.resolved);
    EXPECT_NE(result.error.find("resource table"), std::string::npos);
}

TEST(ResourceTable, TableWithoutPackageReportsAnError) {
    const auto table = build_arsc({});

    const auto result = lookup(table, kLabelId);

    EXPECT_FALSE(result.resolved);
    EXPECT_NE(result.error.find("no package"), std::string::npos);
}
