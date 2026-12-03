#include "veldroid/core/config_store.hpp"

#include <algorithm>
#include <atomic>
#include <cstdint>
#include <exception>
#include <fstream>
#include <iterator>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>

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

/// A configuration file is a few kilobytes. Refusing anything larger keeps a
/// corrupt or hostile file from being read into memory without a bound.
constexpr std::uintmax_t kMaxConfigBytes = 1024U * 1024U;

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
    const int dir_fd = ::open(parent.c_str(), O_RDONLY | O_DIRECTORY);
    if (dir_fd >= 0) {
        ::fsync(dir_fd);
        ::close(dir_fd);
    }
#endif
    return true;
}

#endif

bool read_file(const std::filesystem::path& path, std::string& out, std::string& error) {
    std::error_code ec;
    const auto size = std::filesystem::file_size(path, ec);
    if (ec) {
        error = "cannot read configuration size: " + ec.message();
        return false;
    }
    if (size > kMaxConfigBytes) {
        error = "configuration file is larger than 1 MiB";
        return false;
    }

    std::ifstream stream(path, std::ios::binary);
    if (!stream) {
        error = "cannot open configuration file";
        return false;
    }

    out.assign(std::istreambuf_iterator<char>(stream), std::istreambuf_iterator<char>());
    if (stream.bad()) {
        error = "failed while reading configuration file";
        return false;
    }
    return true;
}

} // namespace

namespace detail {

class WriterLock {
public:
    ~WriterLock();

    WriterLock(const WriterLock&) = delete;
    WriterLock& operator=(const WriterLock&) = delete;

    static std::unique_ptr<WriterLock> acquire(const std::filesystem::path& path,
                                               std::string& error);

private:
    WriterLock() = default;

#ifdef _WIN32
    HANDLE handle_ = INVALID_HANDLE_VALUE;
#else
    int fd_ = -1;
#endif
};

std::unique_ptr<WriterLock> WriterLock::acquire(const std::filesystem::path& path,
                                                std::string& error) {
    auto lock = std::unique_ptr<WriterLock>(new WriterLock());

#ifdef _WIN32
    const HANDLE handle = ::CreateFileW(path.c_str(), GENERIC_READ | GENERIC_WRITE,
                                        FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
                                        OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (handle == INVALID_HANDLE_VALUE) {
        const auto detail = os_error("CreateFile");
        error = "could not open the configuration lock: " + detail;
        return nullptr;
    }

    OVERLAPPED overlapped{};
    if (::LockFileEx(handle, LOCKFILE_EXCLUSIVE_LOCK | LOCKFILE_FAIL_IMMEDIATELY, 0, MAXDWORD,
                     MAXDWORD, &overlapped) == FALSE) {
        const DWORD code = ::GetLastError();
        ::CloseHandle(handle);
        if (code == ERROR_LOCK_VIOLATION) {
            error = "another VelDroid process already owns this configuration directory";
        } else {
            error = "could not lock the configuration directory (Win32 error " +
                    std::to_string(static_cast<int>(code)) + "): " +
                    std::system_category().message(static_cast<int>(code));
        }
        return nullptr;
    }
    lock->handle_ = handle;
#else
    int flags = O_RDWR | O_CREAT;
#ifdef O_CLOEXEC
    flags |= O_CLOEXEC;
#endif
    const int fd = ::open(path.c_str(), flags, 0644);
    if (fd < 0) {
        const auto detail = os_error("open");
        error = "could not open the configuration lock: " + detail;
        return nullptr;
    }
    if (::flock(fd, LOCK_EX | LOCK_NB) != 0) {
        const int code = errno;
        ::close(fd);
        if (code == EWOULDBLOCK) {
            error = "another VelDroid process already owns this configuration directory";
        } else {
            error = "could not lock the configuration directory (error " +
                    std::to_string(code) + "): " + std::generic_category().message(code);
        }
        return nullptr;
    }
    lock->fd_ = fd;
#endif

    return lock;
}

WriterLock::~WriterLock() {
#ifdef _WIN32
    if (handle_ != INVALID_HANDLE_VALUE) {
        OVERLAPPED overlapped{};
        ::UnlockFileEx(handle_, 0, MAXDWORD, MAXDWORD, &overlapped);
        ::CloseHandle(handle_);
    }
#else
    if (fd_ >= 0) {
        ::flock(fd_, LOCK_UN);
        ::close(fd_);
    }
#endif
}

} // namespace detail

std::unique_ptr<InstanceConfigStore> InstanceConfigStore::open(
    std::filesystem::path directory, std::string& error) {
    if (directory.empty()) {
        error = "configuration directory is empty";
        return nullptr;
    }

    std::error_code ec;
    std::filesystem::create_directories(directory, ec);
    if (ec) {
        error = "could not create the configuration directory: " + ec.message();
        return nullptr;
    }
    if (!std::filesystem::is_directory(directory, ec) || ec) {
        error = "configuration path is not a directory";
        return nullptr;
    }

    auto lock = detail::WriterLock::acquire(directory / ".writer.lock", error);
    if (!lock) {
        return nullptr;
    }

    return std::unique_ptr<InstanceConfigStore>(
        new InstanceConfigStore(std::move(directory), std::move(lock)));
}

InstanceConfigStore::InstanceConfigStore(std::filesystem::path directory,
                                         std::unique_ptr<detail::WriterLock> lock)
    : directory_(std::move(directory)), lock_(std::move(lock)) {}

InstanceConfigStore::~InstanceConfigStore() = default;

const std::filesystem::path& InstanceConfigStore::directory() const {
    return directory_;
}

std::filesystem::path InstanceConfigStore::path_for(std::string_view id) const {
    if (!is_safe_instance_id(id)) {
        return {};
    }
    return directory_ / (std::string(id) + ".json");
}

ConfigLoadResult InstanceConfigStore::load(std::string_view id) const {
    ConfigLoadResult result;

    const auto path = path_for(id);
    if (path.empty()) {
        result.status = ConfigLoadStatus::Invalid;
        result.error = "instance id is not a safe file name";
        return result;
    }

    std::error_code ec;
    const bool exists = std::filesystem::exists(path, ec);
    if (ec) {
        result.status = ConfigLoadStatus::Invalid;
        result.error = "could not inspect the configuration file: " + ec.message();
        return result;
    }
    if (!exists) {
        result.status = ConfigLoadStatus::NotFound;
        return result;
    }

    std::string text;
    std::string error;
    if (!read_file(path, text, error)) {
        result.status = ConfigLoadStatus::Invalid;
        result.error = std::move(error);
        return result;
    }

    auto config = parse_instance_config(text, &error);
    if (!config) {
        std::string ignored;
        const auto schema = instance_config_schema_version(text, &ignored);
        if (schema && *schema > InstanceConfig::kSchemaVersion) {
            result.status = ConfigLoadStatus::NewerSchema;
            result.error =
                "configuration was written by a newer VelDroid version (schema " +
                std::to_string(*schema) + ", this build supports up to " +
                std::to_string(InstanceConfig::kSchemaVersion) + ")";
        } else {
            result.status = ConfigLoadStatus::Invalid;
            result.error =
                error.empty() ? std::string("configuration could not be parsed") : error;
        }
        return result;
    }

    if (config->id.empty()) {
        config->id = std::string(id);
    } else if (std::string_view(config->id) != id) {
        result.status = ConfigLoadStatus::Invalid;
        result.error = "configuration id '" + config->id +
                       "' does not match the file name '" + std::string(id) + "'";
        return result;
    }

    result.status = ConfigLoadStatus::Loaded;
    result.config = std::move(*config);
    return result;
}

bool InstanceConfigStore::save(const InstanceConfig& config, std::string& error) {
    const auto report = validate(config);
    if (!report.ok()) {
        error = "configuration is invalid";
        for (const auto& issue : report.issues()) {
            if (issue.severity == Severity::Error) {
                error += ": " + issue.code + " (" + issue.message + ")";
                break;
            }
        }
        return false;
    }

    const auto destination = path_for(config.id);
    if (destination.empty()) {
        error = "instance id is not a safe file name";
        return false;
    }

    std::string body;
    try {
        body = to_json_string(config, true);
        body.push_back('\n');
    } catch (const std::exception& exception) {
        error = std::string("could not serialise configuration: ") + exception.what();
        return false;
    }

    static std::atomic<std::uint64_t> temporary_sequence{0};
    const auto suffix = temporary_sequence.fetch_add(1, std::memory_order_relaxed);
    const auto temporary =
        directory_ / ("." + config.id + ".json.tmp." + std::to_string(suffix));

    std::string write_error;
    if (!write_file_durable(temporary, body, write_error)) {
        std::error_code ignored;
        std::filesystem::remove(temporary, ignored);
        error = "could not write configuration: " + write_error;
        return false;
    }
    if (!replace_file(temporary, destination, write_error)) {
        std::error_code ignored;
        std::filesystem::remove(temporary, ignored);
        error = "could not replace configuration: " + write_error;
        return false;
    }
    return true;
}

} // namespace veldroid::core
