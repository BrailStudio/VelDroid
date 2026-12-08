#include "veldroid/gaming/keymap_store.hpp"

#include "veldroid/core/atomic_file.hpp"
#include "veldroid/core/file_lock.hpp"
#include "veldroid/gaming/game_profile.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <cctype>
#include <cstddef>
#include <exception>
#include <optional>
#include <system_error>
#include <utility>

namespace veldroid::gaming {

using nlohmann::json;

namespace {

/// A keymap is normally a few kilobytes. Anything past this bound was not
/// written by this build, so it is refused instead of read without a limit.
constexpr std::size_t kMaxProfileBytes = 512U * 1024U;

/// Long enough for a readable profile name, short enough for the Windows path
/// limit together with the game directory and the ".json" suffix.
constexpr std::size_t kMaxProfileNameLength = 48U;

/// Package ids become directory names. The same generous bound as the game
/// library keeps two path components inside the Windows limit.
constexpr std::size_t kMaxGameIdFileName = 200U;

bool is_windows_device_name(std::string_view name) {
    std::string upper(name);
    std::transform(upper.begin(), upper.end(), upper.begin(), [](unsigned char value) {
        return static_cast<char>(std::toupper(value));
    });

    static constexpr std::array<std::string_view, 4> kReserved = {"CON", "PRN", "AUX", "NUL"};
    for (const auto reserved : kReserved) {
        if (upper == reserved) {
            return true;
        }
    }
    if (upper.size() == 4 && upper[3] >= '1' && upper[3] <= '9' &&
        (upper.compare(0, 3, "COM") == 0 || upper.compare(0, 3, "LPT") == 0)) {
        return true;
    }
    return false;
}

/// Reads only `schema_version`, so a rejected profile can still be reported as
/// "newer" instead of "corrupt".
std::optional<int> read_schema_version(std::string_view text) {
    json document;
    try {
        document = json::parse(text.begin(), text.end());
    } catch (const json::exception&) {
        return std::nullopt;
    }
    if (!document.is_object()) {
        return std::nullopt;
    }
    const auto found = document.find("schema_version");
    if (found == document.end() || !found->is_number_integer()) {
        return std::nullopt;
    }
    try {
        return found->get<int>();
    } catch (const json::exception&) {
        return std::nullopt;
    }
}

/// Which identity fields the document actually contains. `parse_keymap`
/// defaults a missing profile name to "default", which would otherwise look
/// like a mismatch for a file stored under another name.
struct IdentityFields {
    bool has_game_id = false;
    bool has_profile_name = false;
};

IdentityFields read_identity_fields(std::string_view text) {
    IdentityFields fields;
    json document;
    try {
        document = json::parse(text.begin(), text.end());
    } catch (const json::exception&) {
        return fields;
    }
    if (!document.is_object()) {
        return fields;
    }
    fields.has_game_id = document.contains("game_id");
    fields.has_profile_name = document.contains("profile_name");
    return fields;
}

} // namespace

bool is_safe_profile_name(std::string_view name) {
    if (name.empty() || name.size() > kMaxProfileNameLength) {
        return false;
    }
    for (const char raw : name) {
        const auto byte = static_cast<unsigned char>(raw);
        if (std::isalnum(byte) == 0 && byte != '-' && byte != '_') {
            return false;
        }
    }
    return !is_windows_device_name(name);
}

KeymapStore::KeymapStore(std::filesystem::path root, std::unique_ptr<core::FileLock> lock)
    : directory_(std::move(root)), lock_(std::move(lock)) {}

KeymapStore::~KeymapStore() = default;

std::unique_ptr<KeymapStore> KeymapStore::open(std::filesystem::path root, std::string& error) {
    if (root.empty()) {
        error = "keymap directory is empty";
        return nullptr;
    }

    std::error_code ec;
    std::filesystem::create_directories(root, ec);
    if (ec) {
        error = "could not create the keymap directory: " + ec.message();
        return nullptr;
    }
    if (!std::filesystem::is_directory(root, ec) || ec) {
        error = "keymap path is not a directory";
        return nullptr;
    }

    auto lock = core::FileLock::try_acquire(root / ".keymaps.lock", error);
    if (!lock) {
        return nullptr;
    }

    return std::unique_ptr<KeymapStore>(new KeymapStore(std::move(root), std::move(lock)));
}

const std::filesystem::path& KeymapStore::directory() const {
    return directory_;
}

std::filesystem::path KeymapStore::path_for(std::string_view game_id,
                                            std::string_view profile_name) const {
    if (!is_package_id(game_id) || game_id.size() > kMaxGameIdFileName ||
        !is_safe_profile_name(profile_name)) {
        return {};
    }
    return directory_ / std::string(game_id) / (std::string(profile_name) + ".json");
}

KeymapLoadResult KeymapStore::load(std::string_view game_id,
                                   std::string_view profile_name) const {
    KeymapLoadResult result;

    const auto path = path_for(game_id, profile_name);
    if (path.empty()) {
        result.status = KeymapLoadStatus::Invalid;
        result.error = "game id or profile name is not a safe file name";
        return result;
    }

    std::error_code ec;
    const bool exists = std::filesystem::exists(path, ec);
    if (ec) {
        result.status = KeymapLoadStatus::Invalid;
        result.error = "could not inspect the keymap profile: " + ec.message();
        return result;
    }
    if (!exists) {
        result.status = KeymapLoadStatus::NotFound;
        return result;
    }

    std::string text;
    std::string error;
    if (!core::read_small_file(path, kMaxProfileBytes, text, error)) {
        result.status = KeymapLoadStatus::Invalid;
        result.error = std::move(error);
        return result;
    }

    auto profile = parse_keymap(text, &error);
    if (!profile) {
        const auto schema = read_schema_version(text);
        if (schema.has_value() && *schema > KeymapProfile::kSchemaVersion) {
            result.status = KeymapLoadStatus::NewerSchema;
            result.error = "keymap profile was written by a newer VelDroid version (schema " +
                           std::to_string(*schema) + ", this build supports up to " +
                           std::to_string(KeymapProfile::kSchemaVersion) + ")";
        } else {
            result.status = KeymapLoadStatus::Invalid;
            result.error =
                error.empty() ? std::string("keymap profile could not be parsed") : error;
        }
        return result;
    }

    const auto identity = read_identity_fields(text);
    if (identity.has_game_id && std::string_view(profile->game_id) != game_id) {
        result.status = KeymapLoadStatus::Invalid;
        result.error = "keymap profile game id '" + profile->game_id +
                       "' does not match the directory '" + std::string(game_id) + "'";
        return result;
    }
    if (identity.has_profile_name && std::string_view(profile->profile_name) != profile_name) {
        result.status = KeymapLoadStatus::Invalid;
        result.error = "keymap profile name '" + profile->profile_name +
                       "' does not match the file name '" + std::string(profile_name) + "'";
        return result;
    }

    profile->game_id = std::string(game_id);
    profile->profile_name = std::string(profile_name);
    result.status = KeymapLoadStatus::Loaded;
    result.profile = std::move(*profile);
    return result;
}

bool KeymapStore::list_profiles(std::string_view game_id, std::vector<std::string>& out,
                                std::string& error) const {
    out.clear();

    if (!is_package_id(game_id) || game_id.size() > kMaxGameIdFileName) {
        error = "game id is not a safe directory name";
        return false;
    }

    const auto directory = directory_ / std::string(game_id);
    std::error_code ec;
    if (!std::filesystem::exists(directory, ec)) {
        if (ec) {
            error = "could not inspect the keymap directory: " + ec.message();
            return false;
        }
        return true;
    }
    if (!std::filesystem::is_directory(directory, ec) || ec) {
        error = "keymap path for '" + std::string(game_id) + "' is not a directory";
        return false;
    }

    std::filesystem::directory_iterator iterator(directory, ec);
    if (ec) {
        error = "could not list the keymap directory: " + ec.message();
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

        auto stem = path.stem().string();
        if (!is_safe_profile_name(stem)) {
            continue;
        }
        out.push_back(std::move(stem));
    }

    std::sort(out.begin(), out.end());
    return true;
}

bool KeymapStore::save(const KeymapProfile& profile, std::string& error) {
    if (!is_package_id(profile.game_id) || profile.game_id.size() > kMaxGameIdFileName) {
        error = "keymap game id must be a package id";
        return false;
    }
    if (!is_safe_profile_name(profile.profile_name)) {
        error = "keymap profile name must be 1-48 letters, digits, '-' or '_'";
        return false;
    }

    const auto report = validate(profile);
    if (!report.ok()) {
        error = "keymap profile is invalid";
        for (const auto& issue : report.issues()) {
            if (issue.severity == core::Severity::Error) {
                error += ": " + issue.code + " (" + issue.message + ")";
                break;
            }
        }
        return false;
    }

    const auto destination = path_for(profile.game_id, profile.profile_name);
    if (destination.empty()) {
        error = "game id or profile name is not a safe file name";
        return false;
    }

    std::error_code ec;
    std::filesystem::create_directories(destination.parent_path(), ec);
    if (ec) {
        error = "could not create the game keymap directory: " + ec.message();
        return false;
    }

    std::string body;
    try {
        body = to_json_string(profile, true);
        body.push_back('\n');
    } catch (const std::exception& exception) {
        error = std::string("could not serialise keymap profile: ") + exception.what();
        return false;
    }

    std::string write_error;
    if (!core::write_file_atomically(destination, body, write_error)) {
        error = "could not write keymap profile: " + write_error;
        return false;
    }
    return true;
}

bool KeymapStore::remove(std::string_view game_id, std::string_view profile_name,
                         std::string& error) {
    const auto path = path_for(game_id, profile_name);
    if (path.empty()) {
        error = "game id or profile name is not a safe file name";
        return false;
    }

    std::error_code ec;
    std::filesystem::remove(path, ec);
    if (ec) {
        error = "could not remove the keymap profile: " + ec.message();
        return false;
    }

    // Leaving an empty per-game directory behind would make an uninstalled game
    // look present in listings, so remove it when it is now empty.
    const auto directory = path.parent_path();
    std::filesystem::remove(directory, ec);
    return true;
}

} // namespace veldroid::gaming
