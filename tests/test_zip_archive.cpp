#include "support/zip_builder.hpp"

#include "veldroid/packages/zip_archive.hpp"

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace packages = veldroid::packages;
using veldroid::test::TemporaryFile;
using veldroid::test::ZipFixtureEntry;
using veldroid::test::build_zip;

namespace {

void write_u16(std::vector<std::uint8_t>& bytes, std::size_t offset, std::uint16_t value) {
    bytes[offset] = static_cast<std::uint8_t>(value & 0xFFU);
    bytes[offset + 1] = static_cast<std::uint8_t>((value >> 8U) & 0xFFU);
}

void write_u32(std::vector<std::uint8_t>& bytes, std::size_t offset, std::uint32_t value) {
    bytes[offset] = static_cast<std::uint8_t>(value & 0xFFU);
    bytes[offset + 1] = static_cast<std::uint8_t>((value >> 8U) & 0xFFU);
    bytes[offset + 2] = static_cast<std::uint8_t>((value >> 16U) & 0xFFU);
    bytes[offset + 3] = static_cast<std::uint8_t>((value >> 24U) & 0xFFU);
}

std::uint32_t read_u32_at(const std::vector<std::uint8_t>& bytes, std::size_t offset) {
    std::uint32_t value = 0;
    value |= static_cast<std::uint32_t>(bytes[offset]);
    value |= static_cast<std::uint32_t>(bytes[offset + 1]) << 8U;
    value |= static_cast<std::uint32_t>(bytes[offset + 2]) << 16U;
    value |= static_cast<std::uint32_t>(bytes[offset + 3]) << 24U;
    return value;
}

std::vector<ZipFixtureEntry> sample_entries() {
    return {
        {"AndroidManifest.xml", 4096},
        {"classes.dex", 8192},
        {"assets/", 0},
    };
}

} // namespace

TEST(ZipArchive, ReadsNamesSizesAndDirectories) {
    const TemporaryFile file("veldroid_zip_basic.zip", build_zip(sample_entries()));
    const auto directory = packages::read_zip_directory(file.path());

    ASSERT_TRUE(directory.ok) << directory.error;
    ASSERT_EQ(directory.entries.size(), 3U);
    EXPECT_EQ(directory.entries[0].name, "AndroidManifest.xml");
    EXPECT_EQ(directory.entries[0].uncompressed_size, 4096U);
    EXPECT_EQ(directory.entries[0].compression_method, 0U);
    EXPECT_FALSE(directory.entries[0].is_directory);
    EXPECT_EQ(directory.entries[1].name, "classes.dex");
    EXPECT_EQ(directory.entries[1].uncompressed_size, 8192U);
    EXPECT_EQ(directory.entries[2].name, "assets/");
    EXPECT_TRUE(directory.entries[2].is_directory);
}

TEST(ZipArchive, AcceptsAnEmptyArchive) {
    const TemporaryFile file("veldroid_zip_empty.zip", build_zip({}));
    const auto directory = packages::read_zip_directory(file.path());

    ASSERT_TRUE(directory.ok) << directory.error;
    EXPECT_TRUE(directory.entries.empty());
}

TEST(ZipArchive, RejectsMissingFiles) {
    const auto directory = packages::read_zip_directory(
        std::filesystem::path(::testing::TempDir()) / "veldroid_zip_absent_9f2.zip");

    EXPECT_FALSE(directory.ok);
    EXPECT_NE(directory.error.find("Cannot open"), std::string::npos);
}

TEST(ZipArchive, RejectsTinyFiles) {
    const TemporaryFile file("veldroid_zip_tiny.zip", {0x50U, 0x4BU, 0x05U, 0x06U});
    const auto directory = packages::read_zip_directory(file.path());

    EXPECT_FALSE(directory.ok);
    EXPECT_NE(directory.error.find("too small"), std::string::npos);
}

TEST(ZipArchive, RejectsFilesWithoutAnEndRecord) {
    const TemporaryFile file("veldroid_zip_noeocd.zip", std::vector<std::uint8_t>(64, 0x7AU));
    const auto directory = packages::read_zip_directory(file.path());

    EXPECT_FALSE(directory.ok);
    EXPECT_NE(directory.error.find("end-of-central-directory"), std::string::npos);
}

TEST(ZipArchive, RejectsZip64ArchivesExplicitly) {
    auto bytes = build_zip(sample_entries());
    const std::size_t eocd = bytes.size() - 22;
    write_u16(bytes, eocd + 10, 0xFFFFU);
    const TemporaryFile file("veldroid_zip_zip64.zip", bytes);
    const auto directory = packages::read_zip_directory(file.path());

    EXPECT_FALSE(directory.ok);
    EXPECT_NE(directory.error.find("ZIP64"), std::string::npos);
}

TEST(ZipArchive, RejectsADirectoryOutsideTheFile) {
    auto bytes = build_zip(sample_entries());
    const std::size_t eocd = bytes.size() - 22;
    write_u32(bytes, eocd + 16, 0x7FFFFFFFU);
    const TemporaryFile file("veldroid_zip_bad_offset.zip", bytes);
    const auto directory = packages::read_zip_directory(file.path());

    EXPECT_FALSE(directory.ok);
    EXPECT_NE(directory.error.find("outside the file"), std::string::npos);
}

TEST(ZipArchive, RejectsATruncatedCentralDirectory) {
    auto bytes = build_zip(sample_entries());
    const std::size_t eocd = bytes.size() - 22;
    write_u32(bytes, eocd + 12, 50U);
    const TemporaryFile file("veldroid_zip_truncated.zip", bytes);
    const auto directory = packages::read_zip_directory(file.path());

    EXPECT_FALSE(directory.ok);
    EXPECT_NE(directory.error.find("truncated"), std::string::npos);
}

TEST(ZipArchive, RejectsEntriesWithNoName) {
    auto bytes = build_zip(sample_entries());
    const std::size_t eocd = bytes.size() - 22;
    const std::size_t first_header = read_u32_at(bytes, eocd + 16);
    write_u16(bytes, first_header + 28, 0U);
    const TemporaryFile file("veldroid_zip_noname.zip", bytes);
    const auto directory = packages::read_zip_directory(file.path());

    EXPECT_FALSE(directory.ok);
    EXPECT_NE(directory.error.find("name length"), std::string::npos);
}

TEST(ZipArchive, RejectsNamesContainingNulBytes) {
    const std::string name("bad\0name", 8);
    const TemporaryFile file("veldroid_zip_nulname.zip",
                             build_zip({{name, 0}, {"AndroidManifest.xml", 0}}));
    const auto directory = packages::read_zip_directory(file.path());

    EXPECT_FALSE(directory.ok);
    EXPECT_NE(directory.error.find("NUL"), std::string::npos);
}
