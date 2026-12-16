#pragma once

#include "veldroid/core/instance_config.hpp"

#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <string_view>

namespace veldroid::core {

class FileLock;

enum class ConfigLoadStatus {
    /// No configuration file exists for that instance yet.
    NotFound,
    /// A configuration was read and parsed.
    Loaded,
    /// The file exists but cannot be used (corrupt JSON, unsafe name, bad id).
    Invalid,
    /// The file was written by a newer build with a higher schema version.
    NewerSchema,
};

/// Outcome of `InstanceConfigStore::load`. `config` is only set for `Loaded`.
struct ConfigLoadResult {
    ConfigLoadStatus status = ConfigLoadStatus::NotFound;
    std::optional<InstanceConfig> config;
    std::string error;
};

/// Owns one directory of instance configuration files and an exclusive
/// single-writer lock on it.
///
/// The lock is an OS advisory lock, not a stale file marker, so a crashed
/// process releases it automatically. Only the service should own a store; UI
/// processes go through the service instead of writing configuration directly.
/// Until the IPC service exists, the single desktop process hosts the store and
/// is its only writer (docs/ARCHITECTURE.md).
///
/// Not thread-safe. Callers serialise access, which the lock already assumes.
class InstanceConfigStore {
public:
    /// Creates `directory` if needed and takes the writer lock. Returns nullptr
    /// and fills `error` when the directory cannot be used or another process
    /// already owns it.
    [[nodiscard]] static std::unique_ptr<InstanceConfigStore> open(
        std::filesystem::path directory, std::string& error);

    ~InstanceConfigStore();

    InstanceConfigStore(const InstanceConfigStore&) = delete;
    InstanceConfigStore& operator=(const InstanceConfigStore&) = delete;
    InstanceConfigStore(InstanceConfigStore&&) = delete;
    InstanceConfigStore& operator=(InstanceConfigStore&&) = delete;

    [[nodiscard]] const std::filesystem::path& directory() const;

    /// `<directory>/<id>.json`. Returns an empty path for an unsafe id.
    [[nodiscard]] std::filesystem::path path_for(std::string_view id) const;

    /// Reads and parses one instance. A missing file is `NotFound`, never an
    /// error string. A file whose `id` disagrees with its name is rejected, but
    /// a file that omits `id` takes the name as its id.
    [[nodiscard]] ConfigLoadResult load(std::string_view id) const;

    /// Validates, serialises to a temporary file in the same directory, flushes
    /// it to disk, then renames it over the destination. A failed save leaves
    /// the previous file untouched.
    [[nodiscard]] bool save(const InstanceConfig& config, std::string& error);

private:
    InstanceConfigStore(std::filesystem::path directory,
                        std::unique_ptr<FileLock> lock);

    std::filesystem::path directory_;
    std::unique_ptr<FileLock> lock_;
};

} // namespace veldroid::core
