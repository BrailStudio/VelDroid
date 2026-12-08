#include "support/temp_directory.hpp"

#include "veldroid/core/atomic_file.hpp"

#include <gtest/gtest.h>

#include <cstddef>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

namespace {

namespace fs = std::filesystem;

using veldroid::core::read_small_file;
using veldroid::core::write_file_atomically;
using veldroid::test::TempDirectory;

std::vector<fs::path> directory_entries(const fs::path& directory) {
    std::vector<fs::path> entries;
    for (const auto& entry : fs::directory_iterator(directory)) {
        entries.push_back(entry.path());
    }
    return entries;
}

std::string read_all(const fs::path& path) {
    std::ifstream stream(path, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(stream),
                       std::istreambuf_iterator<char>());
}

} // namespace

TEST(AtomicFile, WritesANewFile) {
    TempDirectory directory;
    const auto destination = directory.path() / "record.json";

    std::string error;
    ASSERT_TRUE(write_file_atomically(destination, "{\"value\":1}\n", error)) << error;

    EXPECT_TRUE(fs::is_regular_file(destination));
    EXPECT_EQ(read_all(destination), "{\"value\":1}\n");
    EXPECT_EQ(directory_entries(directory.path()).size(), 1U);
}

TEST(AtomicFile, ReplacesThePreviousContent) {
    TempDirectory directory;
    const auto destination = directory.path() / "record.json";

    std::string error;
    ASSERT_TRUE(write_file_atomically(destination, "first", error)) << error;
    ASSERT_TRUE(write_file_atomically(destination, "second and longer", error)) << error;

    EXPECT_EQ(read_all(destination), "second and longer");
    EXPECT_EQ(directory_entries(directory.path()).size(), 1U);
}

TEST(AtomicFile, WritesAnEmptyFile) {
    TempDirectory directory;
    const auto destination = directory.path() / "empty.json";

    std::string error;
    ASSERT_TRUE(write_file_atomically(destination, "", error)) << error;

    EXPECT_TRUE(fs::is_regular_file(destination));
    EXPECT_TRUE(read_all(destination).empty());
}

TEST(AtomicFile, RejectsAnEmptyDestination) {
    std::string error;
    EXPECT_FALSE(write_file_atomically({}, "data", error));
    EXPECT_FALSE(error.empty());
}

TEST(AtomicFile, FailsWhenTheParentDirectoryIsMissing) {
    TempDirectory directory;
    const auto destination = directory.path() / "missing" / "record.json";

    std::string error;
    EXPECT_FALSE(write_file_atomically(destination, "data", error));
    EXPECT_FALSE(error.empty());
    EXPECT_TRUE(directory_entries(directory.path()).empty());
}

TEST(AtomicFile, LeavesTheDestinationUntouchedWhenReplacingFails) {
    TempDirectory directory;
    const auto destination = directory.path() / "record.json";
    std::error_code ec;
    ASSERT_TRUE(fs::create_directory(destination, ec)) << ec.message();

    std::string error;
    EXPECT_FALSE(write_file_atomically(destination, "data", error));
    EXPECT_FALSE(error.empty());

    // The directory is not a file, so the failed save must not have turned it
    // into one, and no temporary file may be left behind.
    EXPECT_TRUE(fs::is_directory(destination));
    const auto entries = directory_entries(directory.path());
    ASSERT_EQ(entries.size(), 1U);
    EXPECT_EQ(entries.front(), destination);
}

TEST(AtomicFile, ReadsSmallFiles) {
    TempDirectory directory;
    const auto path = directory.path() / "record.json";

    std::string write_error;
    ASSERT_TRUE(write_file_atomically(path, "payload", write_error)) << write_error;

    std::string text;
    std::string error;
    ASSERT_TRUE(read_small_file(path, 64, text, error)) << error;
    EXPECT_EQ(text, "payload");
}

TEST(AtomicFile, RejectsFilesLargerThanTheLimit) {
    TempDirectory directory;
    const auto path = directory.path() / "record.json";

    std::string write_error;
    ASSERT_TRUE(write_file_atomically(path, std::string(32, 'x'), write_error)) << write_error;

    std::string text;
    std::string error;
    EXPECT_FALSE(read_small_file(path, 16, text, error));
    EXPECT_NE(error.find("larger than"), std::string::npos);
}

TEST(AtomicFile, ReportsMissingFiles) {
    TempDirectory directory;
    const auto path = directory.path() / "absent.json";

    std::string text;
    std::string error;
    EXPECT_FALSE(read_small_file(path, 64, text, error));
    EXPECT_FALSE(error.empty());
}
