#include "veldroid/gaming/game_library.hpp"

#include "veldroid/core/atomic_file.hpp"
#include "veldroid/core/file_lock.hpp"
#include "veldroid/core/validation.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <system_error>
#include <utility>

namespace veldroid::gaming {

using nlohmann::json;

namespace {

/// A library entry is a few hundred bytes. Anything larger is not something
/// this build wrote, so it is refused instead of read without a bound.
constexpr std::size_t kMaxEntryBytes = 256U * 1024U;

/// Package ids become file names. Keeping them well under the Windows path
/// limit leaves room for the directory and the ".json" extension.
constexpr std::size_t kMaxPackageIdFileName = 200U;

std::optional<int> read_schema_version(std::string_view text, std::string& error) {
    json document;
    try {
        document = json::parse(text.begin(), text.end());
    } catch (const json::parse_error& exception) {
        error = std::string("invalid JSON: ") + exception.what();
        return std::nullopt;
    }
    if (!document.is_object()) {
        error = "game library entry must be a JSON object";
        return std::nullopt;
    }
    const auto found = document.find("schema_version");
    if (found == document.end() || !found->is_number_integer()) {
        error = "missing or invalid schema_version";
        return std::nullopt;
    }
    try {
        return found->get<int>();
    } catch (const json::exception&) {
        error = "invalid schema_version";
        return std::nullopt;
    }
}

/// The ABI to show for an APK. x86_64 wins when it is present because that is
/// the guest ABI; otherwise the first usable directory is reported as-is.
std::string preferred_abi(const packages::ApkInspection& inspection) {
    for (const auto abi : inspection.native_abis) {
        if (abi == packages::ApkAbi::X86_64) {
            return packages::to_string(abi);
        }
    }
    if (inspection.native_abis.empty()) {
        return {};
    }
    return packages::to_string(inspection.native_abis.front());
}

/// UTF-8 text for a path, so a non-ASCII user name survives the JSON round trip
/// on Windows, where `path::string()` uses the ANSI code page.
std::string path_to_utf8(const std::filesystem::path& path) {
    const auto utf8 = path.u8string();
    return std::string(reinterpret_cast<const char*>(utf8.data()), utf8.size());
}

} // namespace

std::string to_json_string(const GameLibraryEntry& entry, bool pretty) {
    json document;
    document["schema_version"] = GameLibraryEntry::kSchemaVersion;
    document["package_id"] = entry.package_id;
    document["display_name"] = entry.display_name;
    document["version_name"] = entry.version_name;
    document["version_code"] = entry.version_code;
    if (entry.min_sdk.has_value()) {
        document["min_sdk"] = *entry.min_sdk;
    }
    if (entry.target_sdk.has_value()) {
        document["target_sdk"] = *entry.target_sdk;
    }
    document["abi"] = entry.abi;
    document["has_native_code"] = entry.has_native_code;
    document["source_apk"] = entry.source_apk;
    document["source_bytes"] = entry.source_bytes;
    document["added_at_utc"] = entry.added_at_utc;
    document["compatibility"] = to_string(entry.compatibility);
    document["last_tested_version"] = entry.last_tested_version;
    document["known_issues"] = entry.known_issues;

    return pretty ? document.dump(2) : document.dump();
}

std::optional<GameLibraryEntry> parse_game_library_entry(std::string_view text,
                                                         std::string* error) {
    const auto fail = [error](std::string message) -> std::optional<GameLibraryEntry> {
        if (error != nullptr) {
            *error = std::move(message);
        }
        return std::nullopt;
    };

    json document;
    try {
        document = json::parse(text.begin(), text.end());
    } catch (const json::parse_error& exception) {
        return fail(std::string("invalid JSON: ") + exception.what());
    }

    if (!document.is_object()) {
        return fail("game library entry must be a JSON object");
    }

    try {
        const int schema = document.value("schema_version", 0);
        if (schema <= 0) {
            return fail("missing or invalid schema_version");
        }
        if (schema > GameLibraryEntry::kSchemaVersion) {
            return fail("game library entry was written by a newer VelDroid version (schema " +
                        std::to_string(schema) + ")");
        }

        GameLibraryEntry entry;
        entry.schema_version = GameLibraryEntry::kSchemaVersion;
        entry.package_id = document.value("package_id", std::string{});
        if (entry.package_id.empty()) {
            return fail("package_id is required");
        }

        entry.display_name = document.value("display_name", std::string{});
        entry.version_name = document.value("version_name", std::string{});
        entry.version_code = document.value("version_code", std::int64_t{0});

        if (const auto found = document.find("min_sdk");
            found != document.end() && !found->is_null()) {
            if (!found->is_number_integer()) {
                return fail("min_sdk must be an integer");
            }
            entry.min_sdk = found->get<int>();
        }
        if (const auto found = document.find("target_sdk");
            found != document.end() && !found->is_null()) {
            if (!found->is_number_integer()) {
                return fail("target_sdk must be an integer");
            }
            entry.target_sdk = found->get<int>();
        }

        entry.abi = document.value("abi", std::string{});
        entry.has_native_code = document.value("has_native_code", false);
        entry.source_apk = document.value("source_apk", std::string{});
        entry.added_at_utc = document.value("added_at_utc", std::string{});

        if (const auto found = document.find("source_bytes");
            found != document.end() && !found->is_null()) {
            if (!found->is_number_integer() && !found->is_number_unsigned()) {
                return fail("source_bytes must be an integer");
            }
            const auto bytes = found->get<std::int64_t>();
            if (bytes < 0) {
                return fail("source_bytes must not be negative");
            }
            entry.source_bytes = static_cast<std::uint64_t>(bytes);
        }

        const auto compatibility = compatibility_status_from_string(
            document.value("compatibility", std::string("unverified")));
        if (!compatibility.has_value()) {
            return fail("unknown compatibility status");
        }
        entry.compatibility = *compatibility;
        entry.last_tested_version = document.value("last_tested_version", std::string{});

        if (const auto found = document.find("known_issues");
            found != document.end() && found->is_array()) {
            for (const auto& issue : *found) {
                if (issue.is_string()) {
                    entry.known_issues.push_back(issue.get<std::string>());
                }
            }
        }

        return entry;
    } catch (const json::exception& exception) {
        return fail(std::string("invalid game library entry: ") + exception.what());
    }
}

core::ValidationReport validate(const GameLibraryEntry& entry) {
    core::ValidationReport report;

    if (!is_package_id(entry.package_id)) {
        report.error("library.package_id.invalid",
                     "Package id must look like 'com.example.game' (letters, digits, '_' and dots).");
    }
    if (entry.version_code < 0) {
        report.error("library.version_code.negative", "versionCode must not be negative.");
    }
    if (entry.min_sdk.has_value() && *entry.min_sdk < 1) {
        report.error("library.min_sdk.range", "minSdkVersion must be at least 1 when present.");
    }
    if (entry.target_sdk.has_value() && *entry.target_sdk < 1) {
        report.error("library.target_sdk.range", "targetSdkVersion must be at least 1 when present.");
    }
    if (entry.min_sdk.has_value() && entry.target_sdk.has_value() &&
        *entry.target_sdk < *entry.min_sdk) {
        report.warning("library.target_sdk.below_min",
                       "targetSdkVersion is lower than minSdkVersion.");
    }
    if (entry.has_native_code && entry.abi.empty()) {
        report.warning("library.abi.unknown",
                       "The APK has native code but no usable ABI was recorded.");
    }
    if (entry.compatibility == CompatibilityStatus::Tested &&
        entry.last_tested_version.empty()) {
        report.warning("library.tested.version_missing",
                       "A game marked as Tested must record the VelDroid version it was tested on.");
    }
    if (entry.compatibility == CompatibilityStatus::Incompatible &&
        entry.known_issues.empty()) {
        report.warning("library.incompatible.no_reason",
                       "A game marked as Incompatible should explain the known issue.");
    }

    return report;
}

LibraryEntryBuild library_entry_from_inspection(const packages::ApkInspection& inspection,
                                                std::string source_apk,
                                                std::uint64_t source_bytes,
                                                std::string added_at_utc) {
    LibraryEntryBuild build;

    if (!inspection.ok) {
        build.error =
            inspection.error.empty() ? "The APK could not be inspected." : inspection.error;
        return build;
    }
    if (!inspection.manifest.has_value()) {
        build.error =
            "The APK has no readable AndroidManifest.xml, so its package id is unknown.";
        return build;
    }

    const auto& manifest = *inspection.manifest;
    if (!is_package_id(manifest.package_name)) {
        build.error = "The APK manifest does not declare a usable package id.";
        return build;
    }
    if (!manifest.split.empty()) {
        build.error = "This APK is a split part ('" + manifest.split +
                      "'); a library record needs the base APK, and split installs are not "
                      "implemented yet.";
        return build;
    }
    if (inspection.is_split) {
        build.error = "Split APK bundles cannot be added to the library yet.";
        return build;
    }

    build.entry.package_id = manifest.package_name;
    build.entry.display_name = manifest.label;
    build.entry.version_name = manifest.version_name;
    if (manifest.version_code.has_value()) {
        build.entry.version_code = *manifest.version_code;
    }
    if (manifest.min_sdk.api_level.has_value()) {
        build.entry.min_sdk = *manifest.min_sdk.api_level;
    }
    if (manifest.target_sdk.api_level.has_value()) {
        build.entry.target_sdk = *manifest.target_sdk.api_level;
    }
    build.entry.abi = preferred_abi(inspection);
    build.entry.has_native_code = inspection.has_native_code;
    build.entry.source_apk = std::move(source_apk);
    build.entry.source_bytes = source_bytes;
    build.entry.added_at_utc = std::move(added_at_utc);
    build.entry.compatibility = CompatibilityStatus::Unverified;

    build.ok = true;
    return build;
}

AddApkResult add_apk_to_library(GameLibraryStore& store,
                                const std::filesystem::path& apk_path,
                                std::string added_at_utc) {
    AddApkResult result;

    std::error_code ec;
    if (!std::filesystem::is_regular_file(apk_path, ec) || ec) {
        result.error = "The APK path is not a readable file.";
        return result;
    }
    const auto bytes = std::filesystem::file_size(apk_path, ec);
    if (ec) {
        result.error = "Could not read the APK size: " + ec.message();
        return result;
    }

    const auto inspection = packages::inspect_apk_file(apk_path);
    result.warnings = inspection.warnings;
    if (!inspection.ok) {
        result.error =
            inspection.error.empty() ? "The APK could not be inspected." : inspection.error;
        return result;
    }

    auto built = library_entry_from_inspection(inspection, path_to_utf8(apk_path),
                                               static_cast<std::uint64_t>(bytes),
                                               std::move(added_at_utc));
    if (!built.ok) {
        result.error = std::move(built.error);
        return result;
    }

    std::string save_error;
    if (!store.save(built.entry, save_error)) {
        result.error = "The library record could not be saved: " + save_error;
        return result;
    }

    result.entry = std::move(built.entry);
    result.ok = true;
    return result;
}

GameLibraryStore::GameLibraryStore(std::filesystem::path directory,
                                   std::unique_ptr<core::FileLock> lock)
    : directory_(std::move(directory)), lock_(std::move(lock)) {}

GameLibraryStore::~GameLibraryStore() = default;

std::unique_ptr<GameLibraryStore> GameLibraryStore::open(std::filesystem::path directory,
                                                         std::string& error) {
    if (directory.empty()) {
        error = "game library directory is empty";
        return nullptr;
    }

    std::error_code ec;
    std::filesystem::create_directories(directory, ec);
    if (ec) {
        error = "could not create the game library directory: " + ec.message();
        return nullptr;
    }
    if (!std::filesystem::is_directory(directory, ec) || ec) {
        error = "game library path is not a directory";
        return nullptr;
    }

    auto lock = core::FileLock::try_acquire(directory / ".library.lock", error);
    if (!lock) {
        return nullptr;
    }

    return std::unique_ptr<GameLibraryStore>(
        new GameLibraryStore(std::move(directory), std::move(lock)));
}

const std::filesystem::path& GameLibraryStore::directory() const {
    return directory_;
}

std::filesystem::path GameLibraryStore::path_for(std::string_view package_id) const {
    if (!is_package_id(package_id) || package_id.size() > kMaxPackageIdFileName) {
        return {};
    }
    return directory_ / (std::string(package_id) + ".json");
}

LibraryLoadResult GameLibraryStore::load(std::string_view package_id) const {
    LibraryLoadResult result;

    const auto path = path_for(package_id);
    if (path.empty()) {
        result.status = LibraryLoadStatus::Invalid;
        result.error = "package id is not a safe file name";
        return result;
    }

    std::error_code ec;
    const bool exists = std::filesystem::exists(path, ec);
    if (ec) {
        result.status = LibraryLoadStatus::Invalid;
        result.error = "could not inspect the game library entry: " + ec.message();
        return result;
    }
    if (!exists) {
        result.status = LibraryLoadStatus::NotFound;
        return result;
    }

    std::string text;
    std::string error;
    if (!core::read_small_file(path, kMaxEntryBytes, text, error)) {
        result.status = LibraryLoadStatus::Invalid;
        result.error = std::move(error);
        return result;
    }

    auto entry = parse_game_library_entry(text, &error);
    if (!entry) {
        std::string ignored;
        const auto schema = read_schema_version(text, ignored);
        if (schema.has_value() && *schema > GameLibraryEntry::kSchemaVersion) {
            result.status = LibraryLoadStatus::NewerSchema;
            result.error =
                "game library entry was written by a newer VelDroid version (schema " +
                std::to_string(*schema) + ", this build supports up to " +
                std::to_string(GameLibraryEntry::kSchemaVersion) + ")";
        } else {
            result.status = LibraryLoadStatus::Invalid;
            result.error =
                error.empty() ? std::string("game library entry could not be parsed") : error;
        }
        return result;
    }

    if (std::string_view(entry->package_id) != package_id) {
        result.status = LibraryLoadStatus::Invalid;
        result.error = "game library entry package id '" + entry->package_id +
                       "' does not match the file name '" + std::string(package_id) + "'";
        return result;
    }

    result.status = LibraryLoadStatus::Loaded;
    result.entry = std::move(*entry);
    return result;
}

bool GameLibraryStore::list(LibraryListing& out, std::string& error) const {
    out = LibraryListing{};

    std::error_code ec;
    std::filesystem::directory_iterator iterator(directory_, ec);
    if (ec) {
        error = "could not list the game library directory: " + ec.message();
        return false;
    }

    for (const auto& item : iterator) {
        const auto path = item.path();
        const auto name = path.filename().string();
        if (name.empty() || name.front() == '.') {
            continue;
        }

        std::error_code file_ec;
        if (path.extension() != ".json" || !item.is_regular_file(file_ec)) {
            continue;
        }

        std::string text;
        std::string read_error;
        if (!core::read_small_file(path, kMaxEntryBytes, text, read_error)) {
            out.problems.push_back(name + ": " + read_error);
            continue;
        }

        std::string parse_error;
        auto entry = parse_game_library_entry(text, &parse_error);
        if (!entry) {
            out.problems.push_back(name + ": " +
                                   (parse_error.empty() ? std::string("could not be parsed")
                                                        : parse_error));
            continue;
        }

        const auto stem = path.stem().string();
        if (std::string_view(entry->package_id) != stem) {
            out.problems.push_back(name + ": package id '" + entry->package_id +
                                   "' does not match the file name");
            continue;
        }

        out.entries.push_back(std::move(*entry));
    }

    std::sort(out.entries.begin(), out.entries.end(),
              [](const GameLibraryEntry& left, const GameLibraryEntry& right) {
                  const std::string& left_name =
                      left.display_name.empty() ? left.package_id : left.display_name;
                  const std::string& right_name =
                      right.display_name.empty() ? right.package_id : right.display_name;
                  if (left_name != right_name) {
                      return left_name < right_name;
                  }
                  return left.package_id < right.package_id;
              });
    return true;
}

bool GameLibraryStore::save(const GameLibraryEntry& entry, std::string& error) {
    const auto report = validate(entry);
    if (!report.ok()) {
        error = "game library entry is invalid";
        for (const auto& issue : report.issues()) {
            if (issue.severity == core::Severity::Error) {
                error += ": " + issue.code + " (" + issue.message + ")";
                break;
            }
        }
        return false;
    }

    const auto destination = path_for(entry.package_id);
    if (destination.empty()) {
        error = "package id is not a safe file name";
        return false;
    }

    std::string body;
    try {
        body = to_json_string(entry, true);
        body.push_back('\n');
    } catch (const std::exception& exception) {
        error = std::string("could not serialise game library entry: ") + exception.what();
        return false;
    }

    std::string write_error;
    if (!core::write_file_atomically(destination, body, write_error)) {
        error = "could not write game library entry: " + write_error;
        return false;
    }
    return true;
}

bool GameLibraryStore::remove(std::string_view package_id, std::string& error) {
    const auto path = path_for(package_id);
    if (path.empty()) {
        error = "package id is not a safe file name";
        return false;
    }

    std::error_code ec;
    std::filesystem::remove(path, ec);
    if (ec) {
        error = "could not remove the game library entry: " + ec.message();
        return false;
    }
    return true;
}

} // namespace veldroid::gaming
