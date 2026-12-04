#pragma once

#include "veldroid/core/validation.hpp"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace veldroid::core {

/// Bounds that keep one record small and one log line readable. They are part
/// of the format: a longer value is truncated, not written in full.
inline constexpr std::size_t kMaxLogComponentBytes = 64;
inline constexpr std::size_t kMaxLogMessageBytes = 4096;
inline constexpr std::size_t kMaxLogInstanceIdBytes = 48;
inline constexpr std::size_t kMaxLogFieldKeyBytes = 64;
inline constexpr std::size_t kMaxLogFieldValueBytes = 256;
inline constexpr std::size_t kMaxLogFields = 16;

enum class LogLevel {
    Debug,
    Info,
    Warning,
    Error,
};

[[nodiscard]] std::string_view to_string(LogLevel level);
[[nodiscard]] std::optional<LogLevel> log_level_from_string(std::string_view value);

/// One structured log record. `timestamp_ms` is filled by the logger, so a
/// record built by hand only needs level, component and message.
struct LogRecord {
    LogLevel level = LogLevel::Info;
    std::string component;
    std::string message;
    /// Empty means the record is not tied to an instance.
    std::string instance_id;
    /// Unix epoch milliseconds.
    std::int64_t timestamp_ms = 0;
    std::map<std::string, std::string> fields;
    /// Set by `sanitise`; a caller-supplied value is overwritten. Counts fields
    /// that were dropped because of size, a sensitive key or the field cap.
    std::uint32_t suppressed_fields = 0;
};

/// Checks the documented limits and flags fields that the redaction policy will
/// suppress. Passing this is not required to log: `sanitise` always produces a
/// safe record.
[[nodiscard]] ValidationReport validate(const LogRecord& record);

/// Returns a copy that is safe to serialise: control characters normalised,
/// text truncated on code-point boundaries, sensitive fields removed, an unsafe
/// instance id cleared and the number of suppressed fields recorded.
[[nodiscard]] LogRecord sanitise(LogRecord record);

/// One JSON object, no trailing newline. Keys are emitted in a stable order.
/// Falls back to a minimal record rather than throwing on unencodable text.
[[nodiscard]] std::string to_json_line(const LogRecord& record);

class LogSink {
public:
    virtual ~LogSink() = default;

    /// Writes one already-formatted line. Returns false on failure; a sink must
    /// not throw for an ordinary I/O error.
    [[nodiscard]] virtual bool write(std::string_view line) = 0;
};

using LogClock = std::function<std::int64_t()>;

/// Unix epoch milliseconds from the system clock.
[[nodiscard]] std::int64_t system_clock_ms();

/// Applies level filtering and timestamps records, then writes them to a sink.
/// Thread-safe. The sink must outlive the logger.
class Logger {
public:
    explicit Logger(LogSink& sink, LogLevel minimum = LogLevel::Info);
    Logger(LogSink& sink, LogLevel minimum, LogClock clock);

    Logger(const Logger&) = delete;
    Logger& operator=(const Logger&) = delete;
    Logger(Logger&&) = delete;
    Logger& operator=(Logger&&) = delete;

    void set_minimum_level(LogLevel minimum);
    [[nodiscard]] LogLevel minimum_level() const;

    /// Stamps the record with the clock, filters, sanitises and writes it.
    /// Returns false only when the sink failed; a filtered record returns true.
    [[nodiscard]] bool log(LogRecord record);

private:
    LogSink& sink_;
    LogLevel minimum_;
    LogClock clock_;
    mutable std::mutex mutex_;
};

struct LogRotationPolicy {
    /// Rotate before a line that would push the active file past this size.
    std::uintmax_t max_bytes = 4U * 1024U * 1024U;
    /// Rotated files kept: `app.log.1` ... `app.log.N`. Zero discards old data.
    int max_files = 3;
};

/// The active log file followed by the rotated siblings the policy retains.
/// The files do not have to exist. An empty input path yields an empty list.
[[nodiscard]] std::vector<std::filesystem::path> log_file_paths(
    const std::filesystem::path& path, const LogRotationPolicy& policy);

/// Removes the active log and its rotated siblings. Missing files are ignored.
/// Stops at the first file that cannot be removed, for example because a sink is
/// still open, and reports it in `error`. Returns the number removed.
[[nodiscard]] std::size_t remove_log_files(const std::filesystem::path& path,
                                           const LogRotationPolicy& policy,
                                           std::string& error);

/// Appends JSON lines to a file and rotates by size.
///
/// Not thread-safe; use it through a `Logger`, which serialises writes. Write
/// failures are reported through the return value and `last_error`, never as
/// exceptions, because logging must not crash the process.
class RotatingFileSink final : public LogSink {
public:
    [[nodiscard]] static std::unique_ptr<RotatingFileSink> open(
        std::filesystem::path path, LogRotationPolicy policy, std::string& error);

    ~RotatingFileSink() override;

    RotatingFileSink(const RotatingFileSink&) = delete;
    RotatingFileSink& operator=(const RotatingFileSink&) = delete;

    [[nodiscard]] bool write(std::string_view line) override;

    [[nodiscard]] const std::filesystem::path& path() const;
    [[nodiscard]] std::uintmax_t size_bytes() const;
    [[nodiscard]] std::uint64_t rotations() const;
    [[nodiscard]] const std::string& last_error() const;

private:
    RotatingFileSink(std::filesystem::path path, LogRotationPolicy policy);

    [[nodiscard]] bool open_active(std::string& error);
    [[nodiscard]] bool rotate(std::string& error);
    [[nodiscard]] std::filesystem::path rotated_path(int index) const;

    std::filesystem::path path_;
    LogRotationPolicy policy_;
    std::ofstream stream_;
    std::uintmax_t size_ = 0;
    std::uint64_t rotations_ = 0;
    std::string last_error_;
};

} // namespace veldroid::core
