#pragma once

#include "veldroid/gaming/game_profile.hpp"
#include "veldroid/packages/apk_inspector.hpp"

#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace veldroid::core {
class FileLock;
}

namespace veldroid::gaming {

/// One row of the user's game library: what APK inspection found plus the
/// compatibility status that testing earns later.
///
/// This record is not an install claim. Adding an APK writes metadata only;
/// Android installation still needs the guest transport, and compatibility
/// stays `Unverified` until a test on listed hardware says otherwise.
struct GameLibraryEntry {
    static constexpr int kSchemaVersion = 1;

    int schema_version = kSchemaVersion;
    std::string package_id;
    /// Empty when the manifest carried no label. The UI falls back to
    /// `package_id`; this is never invented.
    std::string display_name;
    std::string version_name;
    std::int64_t version_code = 0;
    std::optional<int> min_sdk;
    std::optional<int> target_sdk;
    /// Native ABI directory seen in the APK, for example "x86_64". Empty when
    /// the APK has no native libraries or the ABI could not be determined.
    std::string abi;
    bool has_native_code = false;
    /// The APK the user picked. Informational: it is not re-read at launch and
    /// does not guarantee the package is installed in the guest.
    std::string source_apk;
    std::uint64_t source_bytes = 0;
    /// ISO-8601 UTC timestamp supplied by the caller; empty when unknown.
    std::string added_at_utc;

    CompatibilityStatus compatibility = CompatibilityStatus::Unverified;
    std::string last_tested_version;
    std::vector<std::string> known_issues;
};

[[nodiscard]] std::string to_json_string(const GameLibraryEntry& entry, bool pretty = true);

/// Parses one entry document. Rejects invalid JSON, a missing package id, a
/// newer schema version and an unknown compatibility value.
[[nodiscard]] std::optional<GameLibraryEntry> parse_game_library_entry(
    std::string_view text, std::string* error);

[[nodiscard]] core::ValidationReport validate(const GameLibraryEntry& entry);

/// Outcome of `library_entry_from_inspection`. `entry` is only filled when
/// `ok` is true; `error` is user-facing and actionable.
struct LibraryEntryBuild {
    bool ok = false;
    std::string error;
    GameLibraryEntry entry;
};

/// Builds a library record from a finished APK inspection.
///
/// Requires a successful inspection with a readable manifest, because the
/// package id keys the record. A split part or a split bundle is refused for
/// now: parts share the base package id and the split install flow does not
/// exist yet. `display_name` is the manifest's literal application label and
/// stays empty when the label is absent or is an unresolved resource
/// reference; the UI falls back to the package id. `source_apk`, `source_bytes`
/// and `added_at_utc` are supplied by the caller, and compatibility stays
/// `Unverified` until testing says otherwise.
[[nodiscard]] LibraryEntryBuild library_entry_from_inspection(
    const packages::ApkInspection& inspection, std::string source_apk,
    std::uint64_t source_bytes, std::string added_at_utc);

enum class LibraryLoadStatus {
    /// No entry file exists for that package id.
    NotFound,
    /// The entry was read and parsed.
    Loaded,
    /// The file exists but cannot be used (unreadable, corrupt, wrong package).
    Invalid,
    /// The file was written by a newer build with a higher schema version.
    NewerSchema,
};

/// Outcome of `GameLibraryStore::load`. `entry` is only set for `Loaded`.
struct LibraryLoadResult {
    LibraryLoadStatus status = LibraryLoadStatus::NotFound;
    std::optional<GameLibraryEntry> entry;
    std::string error;
};

/// Result of listing the library directory. A file that cannot be read is
/// reported in `problems` and skipped; it never hides the other entries.
struct LibraryListing {
    std::vector<GameLibraryEntry> entries;
    /// One message per skipped file, prefixed with its file name.
    std::vector<std::string> problems;
};

/// Owns one directory of `<package_id>.json` game library records and an
/// exclusive writer lock on it.
///
/// Like `InstanceConfigStore`, only the service should own a store; until the
/// IPC service exists, the single desktop process hosts it and is its only
/// writer (docs/ARCHITECTURE.md). Files are written through
/// `core::write_file_atomically()`, so a crashed save leaves the previous entry
/// intact. Not thread-safe; callers serialise access.
class GameLibraryStore {
public:
    /// Creates `directory` if needed and takes the writer lock. Returns nullptr
    /// and fills `error` when the directory cannot be used or another process
    /// already owns it.
    [[nodiscard]] static std::unique_ptr<GameLibraryStore> open(
        std::filesystem::path directory, std::string& error);

    ~GameLibraryStore();

    GameLibraryStore(const GameLibraryStore&) = delete;
    GameLibraryStore& operator=(const GameLibraryStore&) = delete;
    GameLibraryStore(GameLibraryStore&&) = delete;
    GameLibraryStore& operator=(GameLibraryStore&&) = delete;

    [[nodiscard]] const std::filesystem::path& directory() const;

    /// `<directory>/<package_id>.json`. Returns an empty path when the package
    /// id is not a safe, bounded file name.
    [[nodiscard]] std::filesystem::path path_for(std::string_view package_id) const;

    /// Reads one entry. A missing file is `NotFound`, never an error string. A
    /// file whose package id disagrees with its name is rejected.
    [[nodiscard]] LibraryLoadResult load(std::string_view package_id) const;

    /// Reads every `*.json` file, sorted by display name then package id.
    /// Unreadable or invalid files are described in `problems`.
    [[nodiscard]] bool list(LibraryListing& out, std::string& error) const;

    /// Validates, serialises, flushes and atomically replaces the entry for its
    /// package id. A failed save leaves the previous file untouched.
    [[nodiscard]] bool save(const GameLibraryEntry& entry, std::string& error);

    /// Deletes the entry file. A missing file is not an error.
    [[nodiscard]] bool remove(std::string_view package_id, std::string& error);

private:
    GameLibraryStore(std::filesystem::path directory,
                     std::unique_ptr<core::FileLock> lock);

    std::filesystem::path directory_;
    std::unique_ptr<core::FileLock> lock_;
};

/// Outcome of `add_apk_to_library`. `warnings` carries inspection warnings even
/// when adding fails, so the UI can explain what was seen.
struct AddApkResult {
    bool ok = false;
    std::string error;
    std::vector<std::string> warnings;
    std::optional<GameLibraryEntry> entry;
};

/// Reads the file size, inspects the APK, converts the result and saves the
/// record. Nothing is installed: the entry describes the APK. A file that
/// cannot be read or inspected, a conversion refusal or a save failure leaves
/// the library unchanged. The caller supplies the timestamp.
[[nodiscard]] AddApkResult add_apk_to_library(GameLibraryStore& store,
                                              const std::filesystem::path& apk_path,
                                              std::string added_at_utc);

} // namespace veldroid::gaming
