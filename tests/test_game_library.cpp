#include "support/temp_directory.hpp"

#include "veldroid/gaming/game_library.hpp"

#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <memory>
#include <string>
#include <string_view>
#include <system_error>

namespace {

namespace fs = std::filesystem;

using veldroid::gaming::CompatibilityStatus;
using veldroid::gaming::GameLibraryEntry;
using veldroid::gaming::GameLibraryStore;
using veldroid::gaming::LibraryListing;
using veldroid::gaming::LibraryLoadStatus;
using veldroid::test::TempDirectory;

bool write_text(const fs::path& path, std::string_view text) {
    std::ofstream stream(path, std::ios::binary | std::ios::trunc);
    if (!stream) {
        return false;
    }
    stream.write(text.data(), static_cast<std::streamsize>(text.size()));
    stream.close();
    return stream.good();
}

GameLibraryEntry sample_entry() {
    GameLibraryEntry entry;
    entry.package_id = "com.example.game";
    entry.display_name = "Example Game";
    entry.version_name = "1.2.3";
    entry.version_code = 42;
    entry.min_sdk = 24;
    entry.target_sdk = 35;
    entry.abi = "x86_64";
    entry.has_native_code = true;
    entry.source_apk = "C:\\Games\\example.apk";
    entry.source_bytes = 123456789U;
    entry.added_at_utc = "2026-12-08T00:00:00Z";
    entry.compatibility = CompatibilityStatus::PartiallyTested;
    entry.last_tested_version = "0.1.0";
    entry.known_issues = {"Audio crackles in menus"};
    return entry;
}

std::unique_ptr<GameLibraryStore> open_store(const fs::path& directory) {
    std::string error;
    auto store = GameLibraryStore::open(directory, error);
    EXPECT_TRUE(store != nullptr) << error;
    return store;
}

} // namespace

TEST(GameLibrary, SerializeRoundTrip) {
    const auto original = sample_entry();
    const auto text = veldroid::gaming::to_json_string(original);

    std::string error;
    const auto parsed = veldroid::gaming::parse_game_library_entry(text, &error);
    ASSERT_TRUE(parsed.has_value()) << error;

    EXPECT_EQ(parsed->schema_version, GameLibraryEntry::kSchemaVersion);
    EXPECT_EQ(parsed->package_id, original.package_id);
    EXPECT_EQ(parsed->display_name, original.display_name);
    EXPECT_EQ(parsed->version_name, original.version_name);
    EXPECT_EQ(parsed->version_code, original.version_code);
    ASSERT_TRUE(parsed->min_sdk.has_value());
    EXPECT_EQ(*parsed->min_sdk, 24);
    ASSERT_TRUE(parsed->target_sdk.has_value());
    EXPECT_EQ(*parsed->target_sdk, 35);
    EXPECT_EQ(parsed->abi, original.abi);
    EXPECT_EQ(parsed->has_native_code, original.has_native_code);
    EXPECT_EQ(parsed->source_apk, original.source_apk);
    EXPECT_EQ(parsed->source_bytes, original.source_bytes);
    EXPECT_EQ(parsed->added_at_utc, original.added_at_utc);
    EXPECT_EQ(parsed->compatibility, CompatibilityStatus::PartiallyTested);
    EXPECT_EQ(parsed->last_tested_version, original.last_tested_version);
    EXPECT_EQ(parsed->known_issues, original.known_issues);
}

TEST(GameLibrary, MinimalEntryDefaultsToUnverified) {
    std::string error;
    const auto parsed = veldroid::gaming::parse_game_library_entry(
        R"({"schema_version":1,"package_id":"com.example.game"})", &error);
    ASSERT_TRUE(parsed.has_value()) << error;

    EXPECT_EQ(parsed->compatibility, CompatibilityStatus::Unverified);
    EXPECT_TRUE(parsed->display_name.empty());
    EXPECT_FALSE(parsed->min_sdk.has_value());
    EXPECT_EQ(parsed->version_code, 0);
    EXPECT_FALSE(parsed->has_native_code);
}

TEST(GameLibrary, RejectsANewerSchema) {
    std::string error;
    const auto parsed = veldroid::gaming::parse_game_library_entry(
        R"({"schema_version":2,"package_id":"com.example.game"})", &error);
    EXPECT_FALSE(parsed.has_value());
    EXPECT_NE(error.find("newer"), std::string::npos);
}

TEST(GameLibrary, RejectsAMissingPackageId) {
    std::string error;
    const auto parsed =
        veldroid::gaming::parse_game_library_entry(R"({"schema_version":1})", &error);
    EXPECT_FALSE(parsed.has_value());
    EXPECT_NE(error.find("package_id"), std::string::npos);
}

TEST(GameLibrary, RejectsAnUnknownCompatibilityValue) {
    std::string error;
    const auto parsed = veldroid::gaming::parse_game_library_entry(
        R"({"schema_version":1,"package_id":"com.example.game","compatibility":"perfect"})",
        &error);
    EXPECT_FALSE(parsed.has_value());
    EXPECT_NE(error.find("compatibility"), std::string::npos);
}

TEST(GameLibrary, RejectsMalformedJson) {
    std::string error;
    const auto parsed = veldroid::gaming::parse_game_library_entry("{not json", &error);
    EXPECT_FALSE(parsed.has_value());
    EXPECT_NE(error.find("invalid JSON"), std::string::npos);
}

TEST(GameLibrary, ValidateFlagsUnsafePackageIds) {
    auto entry = sample_entry();
    entry.package_id = "../escape";

    const auto report = veldroid::gaming::validate(entry);
    EXPECT_FALSE(report.ok());
    EXPECT_FALSE(veldroid::gaming::is_package_id(entry.package_id));
}

TEST(GameLibrary, ValidateWarnsAboutNativeCodeWithoutAnAbi) {
    auto entry = sample_entry();
    entry.abi.clear();

    const auto report = veldroid::gaming::validate(entry);
    EXPECT_TRUE(report.ok());

    bool found = false;
    for (const auto& issue : report.issues()) {
        if (issue.code == "library.abi.unknown") {
            found = true;
        }
    }
    EXPECT_TRUE(found);
}

TEST(GameLibrary, OpenCreatesTheDirectoryAndLock) {
    TempDirectory directory;
    const auto nested = directory.path() / "library";

    const auto store = open_store(nested);
    ASSERT_TRUE(store != nullptr);
    EXPECT_TRUE(fs::exists(nested / ".library.lock"));
}

TEST(GameLibrary, SaveThenLoad) {
    TempDirectory directory;
    const auto store = open_store(directory.path());
    ASSERT_TRUE(store != nullptr);

    const auto original = sample_entry();
    std::string error;
    ASSERT_TRUE(store->save(original, error)) << error;

    const auto loaded = store->load(original.package_id);
    ASSERT_EQ(loaded.status, LibraryLoadStatus::Loaded) << loaded.error;
    ASSERT_TRUE(loaded.entry.has_value());
    EXPECT_EQ(loaded.entry->display_name, "Example Game");
    EXPECT_EQ(loaded.entry->version_code, 42);
}

TEST(GameLibrary, SaveReplacesThePreviousEntry) {
    TempDirectory directory;
    const auto store = open_store(directory.path());
    ASSERT_TRUE(store != nullptr);

    std::string error;
    ASSERT_TRUE(store->save(sample_entry(), error)) << error;

    auto renamed = sample_entry();
    renamed.display_name = "Renamed Game";
    ASSERT_TRUE(store->save(renamed, error)) << error;

    const auto loaded = store->load(renamed.package_id);
    ASSERT_EQ(loaded.status, LibraryLoadStatus::Loaded) << loaded.error;
    EXPECT_EQ(loaded.entry->display_name, "Renamed Game");

    std::size_t json_files = 0;
    for (const auto& item : fs::directory_iterator(directory.path())) {
        if (item.path().extension() == ".json") {
            ++json_files;
        }
    }
    EXPECT_EQ(json_files, 1U);
}

TEST(GameLibrary, LoadReportsMissingEntries) {
    TempDirectory directory;
    const auto store = open_store(directory.path());
    ASSERT_TRUE(store != nullptr);

    const auto loaded = store->load("com.example.absent");
    EXPECT_EQ(loaded.status, LibraryLoadStatus::NotFound);
    EXPECT_FALSE(loaded.entry.has_value());
    EXPECT_TRUE(loaded.error.empty());
}

TEST(GameLibrary, LoadRejectsAFileNameMismatch) {
    TempDirectory directory;
    const auto store = open_store(directory.path());
    ASSERT_TRUE(store != nullptr);

    ASSERT_TRUE(write_text(directory.path() / "com.other.game.json",
                           veldroid::gaming::to_json_string(sample_entry())));

    const auto loaded = store->load("com.other.game");
    EXPECT_EQ(loaded.status, LibraryLoadStatus::Invalid);
    EXPECT_NE(loaded.error.find("does not match"), std::string::npos);
}

TEST(GameLibrary, LoadReportsNewerSchemas) {
    TempDirectory directory;
    const auto store = open_store(directory.path());
    ASSERT_TRUE(store != nullptr);

    ASSERT_TRUE(write_text(directory.path() / "com.example.game.json",
                           R"({"schema_version":2,"package_id":"com.example.game"})"));

    const auto loaded = store->load("com.example.game");
    EXPECT_EQ(loaded.status, LibraryLoadStatus::NewerSchema);
    EXPECT_NE(loaded.error.find("newer"), std::string::npos);
}

TEST(GameLibrary, ListSkipsUnreadableFiles) {
    TempDirectory directory;
    const auto store = open_store(directory.path());
    ASSERT_TRUE(store != nullptr);

    std::string error;
    auto second = sample_entry();
    second.package_id = "com.example.alpha";
    second.display_name = "Alpha Game";
    ASSERT_TRUE(store->save(sample_entry(), error)) << error;
    ASSERT_TRUE(store->save(second, error)) << error;

    ASSERT_TRUE(write_text(directory.path() / "broken.json", "{not json"));
    ASSERT_TRUE(write_text(directory.path() / "notes.txt", "ignored"));
    ASSERT_TRUE(write_text(directory.path() / ".hidden.json", "ignored"));

    LibraryListing listing;
    ASSERT_TRUE(store->list(listing, error)) << error;

    ASSERT_EQ(listing.entries.size(), 2U);
    EXPECT_EQ(listing.entries.front().display_name, "Alpha Game");
    EXPECT_EQ(listing.entries.back().display_name, "Example Game");

    ASSERT_EQ(listing.problems.size(), 1U);
    EXPECT_NE(listing.problems.front().find("broken.json"), std::string::npos);
}

TEST(GameLibrary, SaveRejectsInvalidEntries) {
    TempDirectory directory;
    const auto store = open_store(directory.path());
    ASSERT_TRUE(store != nullptr);

    auto bad = sample_entry();
    bad.package_id = "not a package";

    std::string error;
    EXPECT_FALSE(store->save(bad, error));
    EXPECT_FALSE(error.empty());

    std::size_t json_files = 0;
    for (const auto& item : fs::directory_iterator(directory.path())) {
        if (item.path().extension() == ".json") {
            ++json_files;
        }
    }
    EXPECT_EQ(json_files, 0U);
}

TEST(GameLibrary, RemoveDeletesTheEntry) {
    TempDirectory directory;
    const auto store = open_store(directory.path());
    ASSERT_TRUE(store != nullptr);

    std::string error;
    ASSERT_TRUE(store->save(sample_entry(), error)) << error;
    ASSERT_TRUE(fs::exists(directory.path() / "com.example.game.json"));

    EXPECT_TRUE(store->remove("com.example.game", error)) << error;
    EXPECT_FALSE(fs::exists(directory.path() / "com.example.game.json"));
    EXPECT_EQ(store->load("com.example.game").status, LibraryLoadStatus::NotFound);

    // Removing an entry that is already gone is not an error.
    EXPECT_TRUE(store->remove("com.example.game", error)) << error;
}

TEST(GameLibrary, SecondStoreIsRefused) {
    TempDirectory directory;

    std::string first_error;
    auto first = GameLibraryStore::open(directory.path(), first_error);
    ASSERT_TRUE(first != nullptr) << first_error;

    std::string second_error;
    auto second = GameLibraryStore::open(directory.path(), second_error);
    EXPECT_TRUE(second == nullptr);
    EXPECT_FALSE(second_error.empty());
}

TEST(GameLibrary, PathForRejectsUnsafeNames) {
    TempDirectory directory;
    const auto store = open_store(directory.path());
    ASSERT_TRUE(store != nullptr);

    EXPECT_TRUE(store->path_for("../escape").empty());
    EXPECT_TRUE(store->path_for("no-dot").empty());
    EXPECT_EQ(store->path_for("com.example.game").filename(),
              fs::path("com.example.game.json"));
}
