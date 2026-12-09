#include "support/arsc_builder.hpp"
#include "support/axml_builder.hpp"
#include "support/temp_directory.hpp"
#include "support/zip_builder.hpp"

#include "veldroid/gaming/game_library.hpp"

#include <gtest/gtest.h>

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <memory>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

namespace {

namespace fs = std::filesystem;
namespace packages = veldroid::packages;

using veldroid::gaming::CompatibilityStatus;
using veldroid::gaming::GameLibraryEntry;
using veldroid::gaming::GameLibraryStore;
using veldroid::gaming::LibraryListing;
using veldroid::gaming::LibraryLoadStatus;
using veldroid::test::TemporaryFile;
using veldroid::test::TempDirectory;
using veldroid::test::ZipFixtureEntry;
using veldroid::test::build_zip;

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

std::vector<std::uint8_t> sample_manifest() {
    constexpr const char* kAndroid = "http://schemas.android.com/apk/res/android";

    veldroid::test::AxmlElement manifest;
    manifest.name = "manifest";
    manifest.attributes = {
        veldroid::test::string_attribute("", "package", "com.example.game"),
        veldroid::test::int_attribute(kAndroid, "versionCode", 7,
                                      packages::kAndroidAttrVersionCode),
        veldroid::test::string_attribute(kAndroid, "versionName", "1.2.3",
                                         packages::kAndroidAttrVersionName),
    };

    veldroid::test::AxmlElement sdk;
    sdk.name = "uses-sdk";
    sdk.attributes = {
        veldroid::test::int_attribute(kAndroid, "minSdkVersion", 24,
                                      packages::kAndroidAttrMinSdkVersion),
        veldroid::test::int_attribute(kAndroid, "targetSdkVersion", 35,
                                      packages::kAndroidAttrTargetSdkVersion),
    };
    manifest.children.push_back(std::move(sdk));

    veldroid::test::AxmlElement application;
    application.name = "application";
    application.attributes = {veldroid::test::string_attribute(
        kAndroid, "label", "Example Game", packages::kAndroidAttrLabel)};
    manifest.children.push_back(std::move(application));

    return veldroid::test::build_axml(manifest);
}

/// Same APK manifest, but the application label is a `@string/...` reference
/// instead of a literal. `resources.arsc` supplies the value.
std::vector<std::uint8_t> referenced_label_manifest(std::uint32_t label_id) {
    constexpr const char* kAndroid = "http://schemas.android.com/apk/res/android";

    veldroid::test::AxmlElement manifest;
    manifest.name = "manifest";
    manifest.attributes = {
        veldroid::test::string_attribute("", "package", "com.example.game"),
        veldroid::test::int_attribute(kAndroid, "versionCode", 7,
                                      packages::kAndroidAttrVersionCode),
        veldroid::test::string_attribute(kAndroid, "versionName", "1.2.3",
                                         packages::kAndroidAttrVersionName),
    };

    veldroid::test::AxmlElement sdk;
    sdk.name = "uses-sdk";
    sdk.attributes = {
        veldroid::test::int_attribute(kAndroid, "minSdkVersion", 24,
                                      packages::kAndroidAttrMinSdkVersion),
        veldroid::test::int_attribute(kAndroid, "targetSdkVersion", 35,
                                      packages::kAndroidAttrTargetSdkVersion),
    };
    manifest.children.push_back(std::move(sdk));

    veldroid::test::AxmlElement application;
    application.name = "application";
    application.attributes = {veldroid::test::reference_attribute(
        kAndroid, "label", label_id, packages::kAndroidAttrLabel)};
    manifest.children.push_back(std::move(application));

    return veldroid::test::build_axml(manifest);
}

std::vector<std::uint8_t> label_resource_table(std::string label) {
    veldroid::test::ArscTypeChunk chunk;
    chunk.default_config = true;
    chunk.entries.push_back(veldroid::test::ArscEntry{std::move(label)});
    return veldroid::test::build_arsc({chunk});
}

packages::ApkInspection sample_inspection() {
    packages::ApkInspection inspection;
    inspection.ok = true;
    inspection.has_native_code = true;
    inspection.native_abis = {packages::ApkAbi::Arm64V8a, packages::ApkAbi::X86_64};

    packages::ManifestInfo manifest;
    manifest.package_name = "com.example.game";
    manifest.version_code = 7;
    manifest.version_name = "1.2.3";
    manifest.min_sdk.api_level = 24;
    manifest.target_sdk.api_level = 35;
    inspection.manifest = std::move(manifest);
    return inspection;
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

TEST(GameLibrary, BuildsAnEntryFromInspection) {
    const auto built = veldroid::gaming::library_entry_from_inspection(
        sample_inspection(), "C:\\Games\\example.apk", 99U, "2026-12-08T00:00:00Z");
    ASSERT_TRUE(built.ok) << built.error;

    EXPECT_EQ(built.entry.package_id, "com.example.game");
    EXPECT_EQ(built.entry.version_code, 7);
    EXPECT_EQ(built.entry.version_name, "1.2.3");
    ASSERT_TRUE(built.entry.min_sdk.has_value());
    EXPECT_EQ(*built.entry.min_sdk, 24);
    ASSERT_TRUE(built.entry.target_sdk.has_value());
    EXPECT_EQ(*built.entry.target_sdk, 35);
    EXPECT_EQ(built.entry.abi, "x86_64");
    EXPECT_TRUE(built.entry.has_native_code);
    EXPECT_EQ(built.entry.source_apk, "C:\\Games\\example.apk");
    EXPECT_EQ(built.entry.source_bytes, 99U);
    EXPECT_EQ(built.entry.added_at_utc, "2026-12-08T00:00:00Z");
    EXPECT_EQ(built.entry.compatibility, CompatibilityStatus::Unverified);
    EXPECT_TRUE(built.entry.display_name.empty());
}

TEST(GameLibrary, RejectsAnInspectionWithoutAManifest) {
    auto inspection = sample_inspection();
    inspection.manifest.reset();

    const auto built = veldroid::gaming::library_entry_from_inspection(
        inspection, "example.apk", 1U, "");
    EXPECT_FALSE(built.ok);
    EXPECT_NE(built.error.find("package id is unknown"), std::string::npos);
}

TEST(GameLibrary, RejectsAFailedInspection) {
    auto inspection = sample_inspection();
    inspection.ok = false;
    inspection.error = "The file is not an APK.";

    const auto built = veldroid::gaming::library_entry_from_inspection(
        inspection, "example.apk", 1U, "");
    EXPECT_FALSE(built.ok);
    EXPECT_EQ(built.error, "The file is not an APK.");
}

TEST(GameLibrary, RejectsASplitPart) {
    auto inspection = sample_inspection();
    inspection.manifest->split = "config.arm64_v8a";

    const auto built = veldroid::gaming::library_entry_from_inspection(
        inspection, "example.apk", 1U, "");
    EXPECT_FALSE(built.ok);
    EXPECT_NE(built.error.find("split part"), std::string::npos);
}

TEST(GameLibrary, RejectsASplitBundle) {
    auto inspection = sample_inspection();
    inspection.is_split = true;

    const auto built = veldroid::gaming::library_entry_from_inspection(
        inspection, "example.apk", 1U, "");
    EXPECT_FALSE(built.ok);
    EXPECT_NE(built.error.find("Split APK bundles"), std::string::npos);
}

TEST(GameLibrary, BuildsAnEntryFromARealApk) {
    const auto manifest = sample_manifest();
    const std::vector<ZipFixtureEntry> entries = {
        ZipFixtureEntry{"AndroidManifest.xml", static_cast<std::uint32_t>(manifest.size()),
                        manifest, true},
        ZipFixtureEntry{"lib/x86_64/libgame.so", 4U, {1U, 2U, 3U, 4U}},
    };
    const auto archive = build_zip(entries);
    const TemporaryFile file("veldroid_library_game.apk", archive);

    const auto inspection = packages::inspect_apk_file(file.path());
    ASSERT_TRUE(inspection.ok) << inspection.error;
    ASSERT_TRUE(inspection.manifest.has_value());

    const auto built = veldroid::gaming::library_entry_from_inspection(
        inspection, file.path().string(), archive.size(), "2026-12-08T00:00:00Z");
    ASSERT_TRUE(built.ok) << built.error;

    EXPECT_EQ(built.entry.package_id, "com.example.game");
    EXPECT_EQ(built.entry.display_name, "Example Game");
    EXPECT_EQ(built.entry.version_code, 7);
    EXPECT_EQ(built.entry.version_name, "1.2.3");
    ASSERT_TRUE(built.entry.min_sdk.has_value());
    EXPECT_EQ(*built.entry.min_sdk, 24);
    EXPECT_EQ(built.entry.abi, "x86_64");
    EXPECT_TRUE(built.entry.has_native_code);
    EXPECT_EQ(built.entry.source_bytes, archive.size());
}

TEST(GameLibrary, AddsAnApkToTheLibrary) {
    TempDirectory directory;
    const auto store = open_store(directory.path());
    ASSERT_TRUE(store != nullptr);

    const auto manifest = sample_manifest();
    const std::vector<ZipFixtureEntry> entries = {
        ZipFixtureEntry{"AndroidManifest.xml", static_cast<std::uint32_t>(manifest.size()),
                        manifest, true},
        ZipFixtureEntry{"lib/x86_64/libgame.so", 4U, {1U, 2U, 3U, 4U}},
    };
    const auto archive = build_zip(entries);
    const TemporaryFile file("veldroid_added_game.apk", archive);

    const auto added = veldroid::gaming::add_apk_to_library(*store, file.path(),
                                                            "2026-12-08T01:00:00Z");
    ASSERT_TRUE(added.ok) << added.error;
    ASSERT_TRUE(added.entry.has_value());
    EXPECT_TRUE(added.warnings.empty());
    EXPECT_EQ(added.entry->package_id, "com.example.game");
    EXPECT_EQ(added.entry->display_name, "Example Game");
    EXPECT_EQ(added.entry->source_bytes, archive.size());

    const auto loaded = store->load("com.example.game");
    ASSERT_EQ(loaded.status, LibraryLoadStatus::Loaded) << loaded.error;
    EXPECT_EQ(loaded.entry->version_name, "1.2.3");
    EXPECT_EQ(loaded.entry->added_at_utc, "2026-12-08T01:00:00Z");
}

TEST(GameLibrary, ResolvesAReferencedLabelFromResources) {
    constexpr std::uint32_t kLabelId = 0x7F010000U;
    const auto manifest = referenced_label_manifest(kLabelId);
    const auto table = label_resource_table("Referenced Game");
    const std::vector<ZipFixtureEntry> entries = {
        ZipFixtureEntry{"AndroidManifest.xml", static_cast<std::uint32_t>(manifest.size()),
                        manifest, true},
        ZipFixtureEntry{"resources.arsc", static_cast<std::uint32_t>(table.size()), table},
        ZipFixtureEntry{"lib/x86_64/libgame.so", 4U, {1U, 2U, 3U, 4U}},
    };
    const auto archive = build_zip(entries);
    const TemporaryFile file("veldroid_referenced_label.apk", archive);

    const auto inspection = packages::inspect_apk_file(file.path());
    ASSERT_TRUE(inspection.ok) << inspection.error;
    ASSERT_TRUE(inspection.manifest.has_value());
    EXPECT_TRUE(inspection.warnings.empty());

    const auto built = veldroid::gaming::library_entry_from_inspection(
        inspection, file.path().string(), archive.size(), "2026-12-08T00:00:00Z");
    ASSERT_TRUE(built.ok) << built.error;
    EXPECT_EQ(built.entry.display_name, "Referenced Game");
    EXPECT_EQ(built.entry.version_name, "1.2.3");
    EXPECT_EQ(built.entry.compatibility, CompatibilityStatus::Unverified);
}

TEST(GameLibrary, AddApkReportsAMissingFile) {
    TempDirectory directory;
    const auto store = open_store(directory.path());
    ASSERT_TRUE(store != nullptr);

    const auto added = veldroid::gaming::add_apk_to_library(
        *store, directory.path() / "absent.apk", "");
    EXPECT_FALSE(added.ok);
    EXPECT_FALSE(added.error.empty());
    EXPECT_FALSE(added.entry.has_value());
}

TEST(GameLibrary, AddApkRejectsNonApkFiles) {
    TempDirectory directory;
    const auto store = open_store(directory.path());
    ASSERT_TRUE(store != nullptr);

    const TemporaryFile file("veldroid_notes.txt", {1U, 2U, 3U});
    const auto added = veldroid::gaming::add_apk_to_library(*store, file.path(), "");
    EXPECT_FALSE(added.ok);
    EXPECT_NE(added.error.find(".apk"), std::string::npos);
}

TEST(GameLibrary, AddApkRejectsAnApkWithoutItsManifest) {
    TempDirectory directory;
    const auto store = open_store(directory.path());
    ASSERT_TRUE(store != nullptr);

    const auto archive = build_zip({ZipFixtureEntry{"classes.dex", 3U, {0x64U, 0x65U, 0x78U}}});
    const TemporaryFile file("veldroid_manifestless.apk", archive);

    const auto added = veldroid::gaming::add_apk_to_library(*store, file.path(), "");
    EXPECT_FALSE(added.ok);
    EXPECT_NE(added.error.find("AndroidManifest.xml"), std::string::npos);
    EXPECT_EQ(store->load("com.example.game").status, LibraryLoadStatus::NotFound);
}
