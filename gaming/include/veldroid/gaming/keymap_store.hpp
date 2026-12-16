#pragma once

#include "veldroid/gaming/keymap_profile.hpp"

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

/// True when `name` can be one path component for a keymap profile: 1-48
/// characters of letters, digits, '-' and '_'. Windows device names such as
/// "CON" and "NUL" are refused so a save cannot fail with a confusing OS error.
[[nodiscard]] bool is_safe_profile_name(std::string_view name);

enum class KeymapLoadStatus {
    /// No profile file exists for that game and profile.
    NotFound,
    /// The profile was read and parsed.
    Loaded,
    /// The file exists but cannot be used (unreadable, corrupt, wrong game).
    Invalid,
    /// The file was written by a newer build with a higher schema version.
    NewerSchema,
};

/// Outcome of `KeymapStore::load`. `profile` is only set for `Loaded`.
struct KeymapLoadResult {
    KeymapLoadStatus status = KeymapLoadStatus::NotFound;
    std::optional<KeymapProfile> profile;
    std::string error;
};

/// Owns `<root>/<game_id>/<profile>.json` and an exclusive writer lock on the
/// root, following ADR 0005 (keymaps live outside the guest).
///
/// Like the other stores, only the service should own one; files are written
/// through `core::write_file_atomically()`, so a failed save leaves the previous
/// profile intact. Until the IPC service exists, the single desktop process
/// hosts the store and is its only writer (docs/ARCHITECTURE.md). Not
/// thread-safe; callers serialise access.
class KeymapStore {
public:
    /// Creates `root` if needed and takes the writer lock. Returns nullptr and
    /// fills `error` when the directory cannot be used or another process owns
    /// it.
    [[nodiscard]] static std::unique_ptr<KeymapStore> open(
        std::filesystem::path root, std::string& error);

    ~KeymapStore();

    KeymapStore(const KeymapStore&) = delete;
    KeymapStore& operator=(const KeymapStore&) = delete;
    KeymapStore(KeymapStore&&) = delete;
    KeymapStore& operator=(KeymapStore&&) = delete;

    [[nodiscard]] const std::filesystem::path& directory() const;

    /// `<root>/<game_id>/<profile>.json`. Empty when either name is unsafe.
    [[nodiscard]] std::filesystem::path path_for(std::string_view game_id,
                                                 std::string_view profile_name) const;

    /// Reads one profile. A missing file is `NotFound`, never an error string.
    /// A document that omits `game_id` or `profile_name` takes them from its
    /// path; a document that disagrees is rejected.
    [[nodiscard]] KeymapLoadResult load(std::string_view game_id,
                                        std::string_view profile_name) const;

    /// Profile names stored for one game, sorted. A missing game directory is an
    /// empty list. Dotfiles, temporary files and non-JSON files are ignored.
    [[nodiscard]] bool list_profiles(std::string_view game_id,
                                     std::vector<std::string>& out,
                                     std::string& error) const;

    /// Validates, serialises and atomically replaces the profile for its game
    /// and profile name. The game id must be a package id.
    [[nodiscard]] bool save(const KeymapProfile& profile, std::string& error);

    /// Deletes the profile file. A missing file is not an error.
    [[nodiscard]] bool remove(std::string_view game_id, std::string_view profile_name,
                              std::string& error);

private:
    KeymapStore(std::filesystem::path root, std::unique_ptr<core::FileLock> lock);

    std::filesystem::path directory_;
    std::unique_ptr<core::FileLock> lock_;
};

} // namespace veldroid::gaming
