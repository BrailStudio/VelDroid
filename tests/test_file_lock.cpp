#include "veldroid/core/file_lock.hpp"

#include <gtest/gtest.h>

#include <atomic>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>

namespace {

namespace fs = std::filesystem;

using veldroid::core::FileLock;

std::string unique_name(std::string_view prefix) {
    static std::atomic<std::uint64_t> counter{0};
    const auto ticks = std::chrono::steady_clock::now().time_since_epoch().count();
    return std::string(prefix) + "-" + std::to_string(ticks) + "-" +
           std::to_string(counter.fetch_add(1));
}

class TempDirectory {
public:
    TempDirectory() : path_(fs::temp_directory_path() / unique_name("veldroid-lock-test")) {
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

} // namespace

TEST(FileLock, SecondHandleIsRefusedAndReleaseAllowsReacquire) {
    TempDirectory directory;
    const auto path = directory.path() / "instance.lock";

    std::string error;
    auto first = FileLock::try_acquire(path, error);
    ASSERT_TRUE(first != nullptr) << error;
    EXPECT_TRUE(fs::exists(path));

    std::string second_error;
    const auto second = FileLock::try_acquire(path, second_error);
    EXPECT_TRUE(second == nullptr);
    EXPECT_NE(second_error.find("already owns"), std::string::npos);

    first.reset();
    std::string third_error;
    const auto third = FileLock::try_acquire(path, third_error);
    EXPECT_TRUE(third != nullptr) << third_error;
}

TEST(FileLock, MissingParentDirectoryIsReported) {
    TempDirectory directory;
    std::string error;
    const auto lock = FileLock::try_acquire(directory.path() / "missing" / "run.lock", error);
    EXPECT_TRUE(lock == nullptr);
    EXPECT_NE(error.find("could not open"), std::string::npos);
}

TEST(FileLock, EmptyPathIsRejected) {
    std::string error;
    const auto lock = FileLock::try_acquire({}, error);
    EXPECT_TRUE(lock == nullptr);
    EXPECT_NE(error.find("empty"), std::string::npos);
}
