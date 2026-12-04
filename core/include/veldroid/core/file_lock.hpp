#pragma once

#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>

namespace veldroid::core {

/// An exclusive, non-blocking OS advisory lock on one file.
///
/// The lock belongs to the open handle, so a crashed or killed process releases
/// it automatically. There is no stale marker to delete. On Windows this is
/// `LockFileEx`; on POSIX it is `flock(LOCK_EX | LOCK_NB)`.
///
/// The parent directory must already exist. The lock file is created when it is
/// missing. Not thread-safe by itself; the owning component decides how access
/// to the protected resource is serialised.
class FileLock {
public:
    /// Returns nullptr with a diagnosis when the file cannot be opened or
    /// another handle already holds the lock.
    [[nodiscard]] static std::unique_ptr<FileLock> try_acquire(
        const std::filesystem::path& path, std::string& error);

    ~FileLock();

    FileLock(const FileLock&) = delete;
    FileLock& operator=(const FileLock&) = delete;
    FileLock(FileLock&&) = delete;
    FileLock& operator=(FileLock&&) = delete;

private:
    FileLock() = default;

    /// HANDLE on Windows, file descriptor on POSIX. -1 means no lock.
    std::intptr_t native_ = -1;
};

} // namespace veldroid::core
