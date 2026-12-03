#include "veldroid/core/config_store.hpp"

#include <gtest/gtest.h>

#include <atomic>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <initializer_list>
#include <string>
#include <string_view>
#include <utility>

namespace {

namespace fs = std::filesystem;

using veldroid::core::ConfigLoadStatus;
using veldroid::core::InstanceConfig;
using veldroid::core::InstanceConfigStore;
using veldroid::core::validate;

std::string unique_name(std::string_view prefix) {
    static std::atomic<std::uint64_t> counter{0};
    const auto ticks = std::chrono::steady_clock::now().time_since_epoch().count();
    return std::string(prefix) + "-" + std::to_string(ticks) + "-" +
           std::to_string(counter.fetch_add(1));
}

class TempDirectory {
public:
    TempDirectory() : path_(fs::temp_directory_path() / unique_name("veldroid-config-test")) {}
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

InstanceConfig test_config(std::string id) {
    InstanceConfig config;
    config.id = std::move(id);
    config.display_name = "Test instance";
    config.cpu_cores = 4;
    config.ram_mb = 4096;
    config.width = 1920;
    config.height = 1080;
    config.fps_target = 60;
    config.shared_folders = {"C:\\Users\\Public\\Downloads"};
    return config;
}

bool write_text(const fs::path& path, std::string_view text) {
    std::ofstream stream(path, std::ios::binary | std::ios::trunc);
    if (!stream) {
        return false;
    }
    stream.write(text.data(), static_cast<std::streamsize>(text.size()));
    stream.close();
    return stream.good();
}

bool only_expected_files(const fs::path& directory,
                         std::initializer_list<const char*> expected) {
    for (const auto& entry : fs::directory_iterator(directory)) {
        const auto name = entry.path().filename().string();
        bool known = false;
        for (const char* candidate : expected) {
            if (name == candidate) {
                known = true;
                break;
            }
        }
        if (!known) {
            return false;
        }
    }
    return true;
}

} // namespace

TEST(ConfigStore, OpenCreatesTheDirectoryAndLock) {
    TempDirectory directory;
    const auto nested = directory.path() / "config";

    std::string error;
    const auto store = InstanceConfigStore::open(nested, error);
    ASSERT_TRUE(store != nullptr) << error;
    EXPECT_TRUE(fs::is_directory(nested));
    EXPECT_TRUE(fs::exists(nested / ".writer.lock"));
}

TEST(ConfigStore, RoundTripsThroughTheFilesystem) {
    TempDirectory directory;
    std::string error;
    const auto store = InstanceConfigStore::open(directory.path(), error);
    ASSERT_TRUE(store != nullptr) << error;

    const auto config = test_config("gaming");
    ASSERT_TRUE(store->save(config, error)) << error;
    EXPECT_TRUE(fs::exists(directory.path() / "gaming.json"));

    const auto loaded = store->load("gaming");
    ASSERT_EQ(loaded.status, ConfigLoadStatus::Loaded) << loaded.error;
    ASSERT_TRUE(loaded.config.has_value());
    EXPECT_EQ(loaded.config->id, "gaming");
    EXPECT_EQ(loaded.config->display_name, config.display_name);
    EXPECT_EQ(loaded.config->cpu_cores, config.cpu_cores);
    EXPECT_EQ(loaded.config->ram_mb, config.ram_mb);
    EXPECT_EQ(loaded.config->shared_folders, config.shared_folders);
    EXPECT_TRUE(only_expected_files(directory.path(), {"gaming.json", ".writer.lock"}));
}

TEST(ConfigStore, MissingFileIsNotFound) {
    TempDirectory directory;
    std::string error;
    const auto store = InstanceConfigStore::open(directory.path(), error);
    ASSERT_TRUE(store != nullptr) << error;

    const auto loaded = store->load("absent");
    EXPECT_EQ(loaded.status, ConfigLoadStatus::NotFound);
    EXPECT_FALSE(loaded.config.has_value());
    EXPECT_TRUE(loaded.error.empty());
}

TEST(ConfigStore, CorruptFileIsRejected) {
    TempDirectory directory;
    std::string error;
    const auto store = InstanceConfigStore::open(directory.path(), error);
    ASSERT_TRUE(store != nullptr) << error;
    ASSERT_TRUE(write_text(directory.path() / "broken.json", "{not json"));

    const auto loaded = store->load("broken");
    EXPECT_EQ(loaded.status, ConfigLoadStatus::Invalid);
    EXPECT_FALSE(loaded.config.has_value());
    EXPECT_FALSE(loaded.error.empty());
}

TEST(ConfigStore, WrongTypedFieldIsRejectedNotFatal) {
    TempDirectory directory;
    std::string error;
    const auto store = InstanceConfigStore::open(directory.path(), error);
    ASSERT_TRUE(store != nullptr) << error;
    ASSERT_TRUE(write_text(directory.path() / "typed.json",
                           R"({"schema_version":1,"id":"typed","display_name":5})"));

    const auto loaded = store->load("typed");
    EXPECT_EQ(loaded.status, ConfigLoadStatus::Invalid);
    EXPECT_FALSE(loaded.config.has_value());
    EXPECT_FALSE(loaded.error.empty());
}

TEST(ConfigStore, NewerSchemaIsRefused) {
    TempDirectory directory;
    std::string error;
    const auto store = InstanceConfigStore::open(directory.path(), error);
    ASSERT_TRUE(store != nullptr) << error;
    ASSERT_TRUE(write_text(directory.path() / "future.json",
                           R"({"schema_version":99,"id":"future","display_name":"Future"})"));

    const auto loaded = store->load("future");
    EXPECT_EQ(loaded.status, ConfigLoadStatus::NewerSchema);
    EXPECT_FALSE(loaded.config.has_value());
    EXPECT_NE(loaded.error.find("newer"), std::string::npos);
}

TEST(ConfigStore, FileIdMustMatchItsName) {
    TempDirectory directory;
    std::string error;
    const auto store = InstanceConfigStore::open(directory.path(), error);
    ASSERT_TRUE(store != nullptr) << error;
    ASSERT_TRUE(write_text(directory.path() / "alpha.json",
                           R"({"schema_version":1,"id":"beta","display_name":"Beta"})"));

    const auto loaded = store->load("alpha");
    EXPECT_EQ(loaded.status, ConfigLoadStatus::Invalid);
    EXPECT_NE(loaded.error.find("does not match"), std::string::npos);
}

TEST(ConfigStore, MissingIdTakesTheFileName) {
    TempDirectory directory;
    std::string error;
    const auto store = InstanceConfigStore::open(directory.path(), error);
    ASSERT_TRUE(store != nullptr) << error;
    ASSERT_TRUE(write_text(directory.path() / "partial.json",
                           R"({"schema_version":1,"display_name":"Partial"})"));

    const auto loaded = store->load("partial");
    ASSERT_EQ(loaded.status, ConfigLoadStatus::Loaded) << loaded.error;
    ASSERT_TRUE(loaded.config.has_value());
    EXPECT_EQ(loaded.config->id, "partial");
}

TEST(ConfigStore, SaveReplacesAnExistingFile) {
    TempDirectory directory;
    std::string error;
    const auto store = InstanceConfigStore::open(directory.path(), error);
    ASSERT_TRUE(store != nullptr) << error;

    auto config = test_config("gaming");
    ASSERT_TRUE(store->save(config, error)) << error;

    config.display_name = "Renamed instance";
    config.ram_mb = 8192;
    ASSERT_TRUE(store->save(config, error)) << error;

    const auto loaded = store->load("gaming");
    ASSERT_EQ(loaded.status, ConfigLoadStatus::Loaded) << loaded.error;
    ASSERT_TRUE(loaded.config.has_value());
    EXPECT_EQ(loaded.config->display_name, "Renamed instance");
    EXPECT_EQ(loaded.config->ram_mb, 8192);
    EXPECT_TRUE(only_expected_files(directory.path(), {"gaming.json", ".writer.lock"}));
}

TEST(ConfigStore, SaveRefusesInvalidConfiguration) {
    TempDirectory directory;
    std::string error;
    const auto store = InstanceConfigStore::open(directory.path(), error);
    ASSERT_TRUE(store != nullptr) << error;

    auto config = test_config("gaming");
    config.ram_mb = 1;

    error.clear();
    EXPECT_FALSE(store->save(config, error));
    EXPECT_FALSE(error.empty());
    EXPECT_FALSE(fs::exists(directory.path() / "gaming.json"));
    EXPECT_TRUE(only_expected_files(directory.path(), {".writer.lock"}));
}

TEST(ConfigStore, FailedSaveLeavesThePreviousFileIntact) {
    TempDirectory directory;
    std::string error;
    const auto store = InstanceConfigStore::open(directory.path(), error);
    ASSERT_TRUE(store != nullptr) << error;

    const auto good = test_config("gaming");
    ASSERT_TRUE(store->save(good, error)) << error;

    auto bad = good;
    bad.ram_mb = 1;
    EXPECT_FALSE(store->save(bad, error));

    const auto loaded = store->load("gaming");
    ASSERT_EQ(loaded.status, ConfigLoadStatus::Loaded) << loaded.error;
    ASSERT_TRUE(loaded.config.has_value());
    EXPECT_EQ(loaded.config->ram_mb, 4096);
}

TEST(ConfigStore, WarningsDoNotBlockSaving) {
    TempDirectory directory;
    std::string error;
    const auto store = InstanceConfigStore::open(directory.path(), error);
    ASSERT_TRUE(store != nullptr) << error;

    auto config = test_config("gaming");
    config.fps_target = 45;
    ASSERT_TRUE(validate(config).ok());
    EXPECT_TRUE(store->save(config, error)) << error;
}

TEST(ConfigStore, UnsafeIdsNeverBecomePaths) {
    TempDirectory directory;
    std::string error;
    const auto store = InstanceConfigStore::open(directory.path(), error);
    ASSERT_TRUE(store != nullptr) << error;

    EXPECT_TRUE(store->path_for("../escape").empty());
    EXPECT_TRUE(store->path_for("").empty());
    EXPECT_TRUE(store->path_for("Uppercase").empty());

    auto config = test_config("gaming");
    config.id = "../escape";
    EXPECT_FALSE(store->save(config, error));

    const auto loaded = store->load("../escape");
    EXPECT_EQ(loaded.status, ConfigLoadStatus::Invalid);
}

TEST(ConfigStore, PathForAppendsJson) {
    TempDirectory directory;
    std::string error;
    const auto store = InstanceConfigStore::open(directory.path(), error);
    ASSERT_TRUE(store != nullptr) << error;
    EXPECT_EQ(store->path_for("gaming"), directory.path() / "gaming.json");
}

TEST(ConfigStore, CreatesMissingDirectories) {
    TempDirectory directory;
    const auto nested = directory.path() / "one" / "two";

    std::string error;
    const auto store = InstanceConfigStore::open(nested, error);
    ASSERT_TRUE(store != nullptr) << error;
    ASSERT_TRUE(store->save(test_config("nested"), error)) << error;

    const auto loaded = store->load("nested");
    EXPECT_EQ(loaded.status, ConfigLoadStatus::Loaded) << loaded.error;
}

TEST(ConfigStore, OnlyOneWriterOwnsTheDirectory) {
    TempDirectory directory;
    std::string error;
    auto first = InstanceConfigStore::open(directory.path(), error);
    ASSERT_TRUE(first != nullptr) << error;

    std::string second_error;
    const auto second = InstanceConfigStore::open(directory.path(), second_error);
    EXPECT_TRUE(second == nullptr);
    EXPECT_NE(second_error.find("already owns"), std::string::npos);

    first.reset();

    std::string third_error;
    const auto third = InstanceConfigStore::open(directory.path(), third_error);
    EXPECT_TRUE(third != nullptr) << third_error;
}
