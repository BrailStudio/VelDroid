#pragma once

#include <atomic>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>
#include <system_error>

namespace veldroid::test {

/// A unique directory under the system temporary directory, removed when the
/// object dies. Tests create real files, so every store test needs one.
class TempDirectory {
public:
    explicit TempDirectory(std::string_view prefix = "veldroid-test")
        : path_(std::filesystem::temp_directory_path() /
                unique_name(prefix)) {
        std::error_code ignored;
        std::filesystem::create_directories(path_, ignored);
    }
    ~TempDirectory() {
        std::error_code ignored;
        std::filesystem::remove_all(path_, ignored);
    }

    TempDirectory(const TempDirectory&) = delete;
    TempDirectory& operator=(const TempDirectory&) = delete;
    TempDirectory(TempDirectory&&) = delete;
    TempDirectory& operator=(TempDirectory&&) = delete;

    [[nodiscard]] const std::filesystem::path& path() const { return path_; }

private:
    static std::string unique_name(std::string_view prefix) {
        static std::atomic<std::uint64_t> counter{0};
        const auto ticks = std::chrono::steady_clock::now().time_since_epoch().count();
        return std::string(prefix) + "-" + std::to_string(ticks) + "-" +
               std::to_string(counter.fetch_add(1));
    }

    std::filesystem::path path_;
};

} // namespace veldroid::test
