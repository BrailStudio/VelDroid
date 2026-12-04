#include "veldroid/core/file_lock.hpp"

#include <system_error>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#else
#include <cerrno>
#include <fcntl.h>
#include <sys/file.h>
#include <unistd.h>
#endif

namespace veldroid::core {
namespace {

#ifdef _WIN32

std::string os_error(const char* action) {
    const int code = static_cast<int>(GetLastError());
    return std::string(action) + " failed (error " + std::to_string(code) + "): " +
           std::system_category().message(code);
}

#else

std::string os_error(const char* action) {
    const int code = errno;
    return std::string(action) + " failed (error " + std::to_string(code) + "): " +
           std::generic_category().message(code);
}

#endif

} // namespace

std::unique_ptr<FileLock> FileLock::try_acquire(const std::filesystem::path& path,
                                                std::string& error) {
    error.clear();
    if (path.empty()) {
        error = "lock file path is empty";
        return nullptr;
    }

    auto lock = std::unique_ptr<FileLock>(new FileLock());

#ifdef _WIN32
    const HANDLE handle = ::CreateFileW(path.c_str(), GENERIC_READ | GENERIC_WRITE,
                                        FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
                                        OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (handle == INVALID_HANDLE_VALUE) {
        error = "could not open the lock file: " + os_error("CreateFile");
        return nullptr;
    }

    OVERLAPPED overlapped{};
    if (::LockFileEx(handle, LOCKFILE_EXCLUSIVE_LOCK | LOCKFILE_FAIL_IMMEDIATELY, 0, MAXDWORD,
                     MAXDWORD, &overlapped) == FALSE) {
        const DWORD code = ::GetLastError();
        ::CloseHandle(handle);
        if (code == ERROR_LOCK_VIOLATION) {
            error = "another VelDroid process already owns this lock: " + path.string();
        } else {
            error = "could not lock " + path.string() + " (Win32 error " +
                    std::to_string(static_cast<int>(code)) + "): " +
                    std::system_category().message(static_cast<int>(code));
        }
        return nullptr;
    }
    lock->native_ = reinterpret_cast<std::intptr_t>(handle);
#else
    int flags = O_RDWR | O_CREAT;
#ifdef O_CLOEXEC
    flags |= O_CLOEXEC;
#endif
    const int fd = ::open(path.c_str(), flags, 0644);
    if (fd < 0) {
        error = "could not open the lock file: " + os_error("open");
        return nullptr;
    }
    if (::flock(fd, LOCK_EX | LOCK_NB) != 0) {
        const int code = errno;
        ::close(fd);
        if (code == EWOULDBLOCK) {
            error = "another VelDroid process already owns this lock: " + path.string();
        } else {
            error = "could not lock " + path.string() + " (error " +
                    std::to_string(code) + "): " + std::generic_category().message(code);
        }
        return nullptr;
    }
    lock->native_ = static_cast<std::intptr_t>(fd);
#endif

    return lock;
}

FileLock::~FileLock() {
    if (native_ == -1) {
        return;
    }

#ifdef _WIN32
    const HANDLE handle = reinterpret_cast<HANDLE>(native_);
    OVERLAPPED overlapped{};
    ::UnlockFileEx(handle, 0, MAXDWORD, MAXDWORD, &overlapped);
    ::CloseHandle(handle);
#else
    const int fd = static_cast<int>(native_);
    ::flock(fd, LOCK_UN);
    ::close(fd);
#endif
}

} // namespace veldroid::core
