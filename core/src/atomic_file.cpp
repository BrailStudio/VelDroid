#include "veldroid/core/atomic_file.hpp"

#include <algorithm>
#include <atomic>
#include <cstdint>
#include <fstream>
#include <iterator>
#include <system_error>
#include <utility>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#else
#include <cerrno>
#include <fcntl.h>
#include <sys/types.h>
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

bool write_all(HANDLE handle, std::string_view data, std::string& error) {
    std::size_t offset = 0;
    while (offset < data.size()) {
        const auto chunk = static_cast<DWORD>(
            std::min<std::size_t>(data.size() - offset, 1U << 20U));
        DWORD written = 0;
        if (::WriteFile(handle, data.data() + offset, chunk, &written, nullptr) == FALSE) {
            error = os_error("WriteFile");
            return false;
        }
        if (written == 0) {
            error = "WriteFile wrote no data";
            return false;
        }
        offset += written;
    }
    return true;
}

bool write_file_durable(const std::filesystem::path& path, std::string_view data,
                        std::string& error) {
    const HANDLE handle = ::CreateFileW(path.c_str(), GENERIC_WRITE, FILE_SHARE_READ, nullptr,
                                        CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (handle == INVALID_HANDLE_VALUE) {
        error = os_error("CreateFile");
        return false;
    }

    const bool wrote = write_all(handle, data, error);
    bool flushed = false;
    if (wrote) {
        flushed = ::FlushFileBuffers(handle) != FALSE;
        if (!flushed) {
            error = os_error("FlushFileBuffers");
        }
    }
    ::CloseHandle(handle);
    return wrote && flushed;
}

bool replace_file(const std::filesystem::path& source,
                  const std::filesystem::path& destination, std::string& error) {
    if (::MoveFileExW(source.c_str(), destination.c_str(),
                      MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) == FALSE) {
        error = os_error("MoveFileEx");
        return false;
    }
    return true;
}

std::uint64_t current_process_id() {
    return static_cast<std::uint64_t>(::GetCurrentProcessId());
}

#else

std::string os_error(const char* action) {
    const int code = errno;
    return std::string(action) + " failed (error " + std::to_string(code) + "): " +
           std::generic_category().message(code);
}

bool write_file_durable(const std::filesystem::path& path, std::string_view data,
                        std::string& error) {
    int flags = O_WRONLY | O_CREAT | O_TRUNC;
#ifdef O_CLOEXEC
    flags |= O_CLOEXEC;
#endif
    const int fd = ::open(path.c_str(), flags, 0644);
    if (fd < 0) {
        error = os_error("open");
        return false;
    }

    std::size_t offset = 0;
    while (offset < data.size()) {
        const ssize_t written = ::write(fd, data.data() + offset, data.size() - offset);
        if (written < 0) {
            if (errno == EINTR) {
                continue;
            }
            error = os_error("write");
            ::close(fd);
            return false;
        }
        if (written == 0) {
            error = "write wrote no data";
            ::close(fd);
            return false;
        }
        offset += static_cast<std::size_t>(written);
    }

    if (::fsync(fd) != 0) {
        error = os_error("fsync");
        ::close(fd);
        return false;
    }
    if (::close(fd) != 0) {
        error = os_error("close");
        return false;
    }
    return true;
}

bool replace_file(const std::filesystem::path& source,
                  const std::filesystem::path& destination, std::string& error) {
    if (::rename(source.c_str(), destination.c_str()) != 0) {
        error = os_error("rename");
        return false;
    }

    // Persist the rename itself, so a crash after this point cannot bring the
    // old name back.
#ifdef O_DIRECTORY
    const auto parent = destination.parent_path();
    if (!parent.empty()) {
        const int dir_fd = ::open(parent.c_str(), O_RDONLY | O_DIRECTORY);
        if (dir_fd >= 0) {
            ::fsync(dir_fd);
            ::close(dir_fd);
        }
    }
#endif
    return true;
}

std::uint64_t current_process_id() {
    return static_cast<std::uint64_t>(::getpid());
}

#endif

} // namespace

bool write_file_atomically(const std::filesystem::path& destination, std::string_view content,
                           std::string& error) {
    if (destination.empty() || destination.filename().empty()) {
        error = "destination path is empty";
        return false;
    }

    static std::atomic<std::uint64_t> temporary_sequence{0};
    const auto suffix = temporary_sequence.fetch_add(1, std::memory_order_relaxed);
    const auto temporary =
        destination.parent_path() / ("." + destination.filename().string() + ".tmp." +
                                     std::to_string(current_process_id()) + "." +
                                     std::to_string(suffix));

    std::string write_error;
    if (!write_file_durable(temporary, content, write_error)) {
        std::error_code ignored;
        std::filesystem::remove(temporary, ignored);
        error = "could not write '" + temporary.string() + "': " + write_error;
        return false;
    }
    if (!replace_file(temporary, destination, write_error)) {
        std::error_code ignored;
        std::filesystem::remove(temporary, ignored);
        error = "could not replace '" + destination.string() + "': " + write_error;
        return false;
    }
    return true;
}

bool read_small_file(const std::filesystem::path& path, std::size_t max_bytes, std::string& out,
                     std::string& error) {
    std::error_code ec;
    const auto size = std::filesystem::file_size(path, ec);
    if (ec) {
        error = "cannot read '" + path.string() + "': " + ec.message();
        return false;
    }
    if (size > max_bytes) {
        error = "'" + path.string() + "' is larger than the allowed " +
                std::to_string(max_bytes) + " bytes";
        return false;
    }

    std::ifstream stream(path, std::ios::binary);
    if (!stream) {
        error = "cannot open '" + path.string() + "'";
        return false;
    }

    out.assign(std::istreambuf_iterator<char>(stream), std::istreambuf_iterator<char>());
    if (stream.bad()) {
        error = "failed while reading '" + path.string() + "'";
        return false;
    }
    return true;
}

} // namespace veldroid::core
