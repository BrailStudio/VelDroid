#include "veldroid/core/log.hpp"

#include "veldroid/core/instance_config.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <chrono>
#include <cctype>
#include <cstdint>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

namespace veldroid::core {
namespace {

constexpr int level_rank(LogLevel level) {
    return static_cast<int>(level);
}

std::filesystem::path rotated_sibling(const std::filesystem::path& path, int index) {
    auto result = path;
    result += "." + std::to_string(index);
    return result;
}

bool is_sensitive_field(std::string_view key) {
    std::string lower;
    lower.reserve(key.size());
    for (const char character : key) {
        lower.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(character))));
    }

    // These names are suppressed no matter what the caller intended. Logging a
    // keycode is as forbidden as logging a password.
    static constexpr std::string_view kNeedles[] = {
        "password", "passwd",  "secret",    "token",     "api_key",
        "apikey",   "private", "credential", "clipboard", "keystroke",
        "key_event", "keycode", "key_code",  "session_key",
    };
    for (const auto needle : kNeedles) {
        if (lower.find(needle) != std::string::npos) {
            return true;
        }
    }
    return false;
}

/// Returns the length of a valid UTF-8 sequence at `index`, or 0 when the bytes
/// there are not a well-formed code point. Rejects overlong forms, surrogates
/// and values above U+10FFFF, because nlohmann's serialiser refuses them.
std::size_t utf8_sequence_length(std::string_view text, std::size_t index) {
    const auto lead = static_cast<unsigned char>(text[index]);
    std::size_t length = 0;
    if ((lead & 0xE0U) == 0xC0U) {
        length = 2;
    } else if ((lead & 0xF0U) == 0xE0U) {
        length = 3;
    } else if ((lead & 0xF8U) == 0xF0U) {
        length = 4;
    } else {
        return 0;
    }

    if (index + length > text.size()) {
        return 0;
    }
    for (std::size_t offset = 1; offset < length; ++offset) {
        if ((static_cast<unsigned char>(text[index + offset]) & 0xC0U) != 0x80U) {
            return 0;
        }
    }

    std::uint32_t code_point = 0;
    if (length == 2) {
        code_point = lead & 0x1FU;
    } else if (length == 3) {
        code_point = lead & 0x0FU;
    } else {
        code_point = lead & 0x07U;
    }
    for (std::size_t offset = 1; offset < length; ++offset) {
        code_point = (code_point << 6U) |
                     (static_cast<unsigned char>(text[index + offset]) & 0x3FU);
    }

    static constexpr std::uint32_t kMinimum[] = {0, 0, 0x80U, 0x800U, 0x10000U};
    if (code_point < kMinimum[length] || code_point > 0x10FFFFU) {
        return 0;
    }
    if (code_point >= 0xD800U && code_point <= 0xDFFFU) {
        return 0;
    }
    return length;
}

std::string clean_text(std::string_view input, std::size_t max_bytes) {
    std::string out;
    out.reserve(std::min(input.size(), max_bytes));

    for (std::size_t index = 0; index < input.size();) {
        const auto byte = static_cast<unsigned char>(input[index]);

        if (byte == '\r' || byte == '\n' || byte == '\t') {
            if (out.size() < max_bytes) {
                out.push_back(' ');
            }
            ++index;
            continue;
        }
        if (byte < 0x20U || byte == 0x7FU) {
            if (out.size() < max_bytes) {
                out.push_back('?');
            }
            ++index;
            continue;
        }
        if (byte < 0x80U) {
            if (out.size() < max_bytes) {
                out.push_back(static_cast<char>(byte));
            }
            ++index;
            continue;
        }

        const auto length = utf8_sequence_length(input, index);
        if (length == 0) {
            if (out.size() < max_bytes) {
                out.push_back('?');
            }
            ++index;
            continue;
        }
        if (out.size() + length > max_bytes) {
            break;
        }
        out.append(input.data() + index, length);
        index += length;
    }

    return out;
}

} // namespace

std::string_view to_string(LogLevel level) {
    switch (level) {
    case LogLevel::Debug:
        return "debug";
    case LogLevel::Info:
        return "info";
    case LogLevel::Warning:
        return "warning";
    case LogLevel::Error:
        return "error";
    }
    return "unknown";
}

std::optional<LogLevel> log_level_from_string(std::string_view value) {
    if (value == "debug") {
        return LogLevel::Debug;
    }
    if (value == "info") {
        return LogLevel::Info;
    }
    if (value == "warning") {
        return LogLevel::Warning;
    }
    if (value == "error") {
        return LogLevel::Error;
    }
    return std::nullopt;
}

ValidationReport validate(const LogRecord& record) {
    ValidationReport report;

    if (record.component.empty()) {
        report.error("log.component.empty", "log component is required");
    } else if (record.component.size() > kMaxLogComponentBytes) {
        report.error("log.component.too_long",
                     "log component is longer than " +
                         std::to_string(kMaxLogComponentBytes) + " bytes");
    }

    if (record.message.empty()) {
        report.warning("log.message.empty", "log record has no message");
    } else if (record.message.size() > kMaxLogMessageBytes) {
        report.error("log.message.too_long",
                     "log message is longer than " +
                         std::to_string(kMaxLogMessageBytes) + " bytes");
    }

    if (record.timestamp_ms < 0) {
        report.error("log.timestamp.invalid",
                     "timestamp_ms must not be negative; zero means the logger stamps it");
    }

    if (record.instance_id.size() > kMaxLogInstanceIdBytes) {
        report.error("log.instance_id.too_long",
                     "instance id is longer than " +
                         std::to_string(kMaxLogInstanceIdBytes) + " bytes");
    } else if (!record.instance_id.empty() && !is_safe_instance_id(record.instance_id)) {
        report.warning("log.instance_id.unsafe",
                       "instance id is not a safe file-name component");
    }

    if (record.fields.size() > kMaxLogFields) {
        report.error("log.fields.too_many",
                     "at most " + std::to_string(kMaxLogFields) +
                         " structured fields are allowed");
    }

    for (const auto& [key, value] : record.fields) {
        if (key.empty()) {
            report.error("log.field.empty_key", "structured field key is empty");
        } else if (key.size() > kMaxLogFieldKeyBytes) {
            report.error("log.field.key_too_long",
                         "field '" + key + "' is too long");
        }
        if (value.size() > kMaxLogFieldValueBytes) {
            report.error("log.field.value_too_long",
                         "field '" + key + "' is too long");
        }
        if (is_sensitive_field(key)) {
            report.warning("log.field.sensitive",
                           "field '" + key + "' will be suppressed");
        }
    }

    return report;
}

LogRecord sanitise(LogRecord record) {
    record.component = clean_text(record.component, kMaxLogComponentBytes);
    if (record.component.empty()) {
        record.component = "unknown";
    }
    record.message = clean_text(record.message, kMaxLogMessageBytes);
    record.instance_id = clean_text(record.instance_id, kMaxLogInstanceIdBytes);
    if (!record.instance_id.empty() && !is_safe_instance_id(record.instance_id)) {
        // Logs must not become a path or line-injection channel. The writer
        // only ever accepts instance ids the configuration store would accept.
        record.instance_id.clear();
    }

    std::map<std::string, std::string> fields;
    std::uint32_t suppressed = 0;
    for (const auto& [key, value] : record.fields) {
        if (fields.size() >= kMaxLogFields || key.empty() || is_sensitive_field(key)) {
            ++suppressed;
            continue;
        }
        auto clean_key = clean_text(key, kMaxLogFieldKeyBytes);
        if (clean_key.empty()) {
            ++suppressed;
            continue;
        }
        fields.emplace(std::move(clean_key), clean_text(value, kMaxLogFieldValueBytes));
    }

    record.fields = std::move(fields);
    record.suppressed_fields = suppressed;
    return record;
}

std::string to_json_line(const LogRecord& record) {
    try {
        nlohmann::json value;
        value["schema"] = "veldroid.log.v1";
        value["timestamp_ms"] = record.timestamp_ms;
        value["level"] = std::string(to_string(record.level));
        value["component"] = record.component;
        value["instance_id"] = record.instance_id;
        value["message"] = record.message;
        if (!record.fields.empty()) {
            value["fields"] = record.fields;
        }
        value["suppressed_fields"] = record.suppressed_fields;
        return value.dump();
    } catch (const nlohmann::json::exception&) {
        return R"({"schema":"veldroid.log.v1","timestamp_ms":0,"level":"error","component":"logger","instance_id":"","message":"record could not be serialised","suppressed_fields":0})";
    }
}

std::int64_t system_clock_ms() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(
               std::chrono::system_clock::now().time_since_epoch())
        .count();
}

Logger::Logger(LogSink& sink, LogLevel minimum)
    : Logger(sink, minimum, &system_clock_ms) {}

Logger::Logger(LogSink& sink, LogLevel minimum, LogClock clock)
    : sink_(sink), minimum_(minimum), clock_(std::move(clock)) {
    if (!clock_) {
        clock_ = &system_clock_ms;
    }
}

void Logger::set_minimum_level(LogLevel minimum) {
    std::lock_guard<std::mutex> guard(mutex_);
    minimum_ = minimum;
}

LogLevel Logger::minimum_level() const {
    std::lock_guard<std::mutex> guard(mutex_);
    return minimum_;
}

bool Logger::log(LogRecord record) {
    std::lock_guard<std::mutex> guard(mutex_);
    if (level_rank(record.level) < level_rank(minimum_)) {
        return true;
    }

    record.timestamp_ms = clock_();
    const auto safe = sanitise(std::move(record));
    try {
        return sink_.write(to_json_line(safe));
    } catch (...) {
        // A logging failure must never take the process down.
        return false;
    }
}

RotatingFileSink::RotatingFileSink(std::filesystem::path path, LogRotationPolicy policy)
    : path_(std::move(path)), policy_(policy) {}

RotatingFileSink::~RotatingFileSink() = default;

std::unique_ptr<RotatingFileSink> RotatingFileSink::open(
    std::filesystem::path path, LogRotationPolicy policy, std::string& error) {
    if (path.empty()) {
        error = "log path is empty";
        return nullptr;
    }
    if (policy.max_bytes == 0) {
        error = "log rotation max_bytes must be greater than zero";
        return nullptr;
    }
    if (policy.max_files < 0) {
        error = "log rotation max_files must not be negative";
        return nullptr;
    }

    std::error_code ec;
    if (path.has_parent_path()) {
        std::filesystem::create_directories(path.parent_path(), ec);
        if (ec) {
            error = "could not create the log directory: " + ec.message();
            return nullptr;
        }
    }

    auto sink = std::unique_ptr<RotatingFileSink>(new RotatingFileSink(std::move(path), policy));
    if (!sink->open_active(error)) {
        return nullptr;
    }

    const auto size = std::filesystem::file_size(sink->path_, ec);
    if (!ec) {
        sink->size_ = size;
    }
    return sink;
}

bool RotatingFileSink::open_active(std::string& error) {
    stream_.open(path_, std::ios::binary | std::ios::app);
    if (!stream_) {
        error = "could not open the log file";
        return false;
    }
    return true;
}

bool RotatingFileSink::write(std::string_view line) {
    last_error_.clear();

    if (!stream_.is_open()) {
        last_error_ = "log file is not open";
        return false;
    }
    if (line.find('\n') != std::string_view::npos ||
        line.find('\r') != std::string_view::npos) {
        last_error_ = "log line contains a newline";
        return false;
    }

    const auto needed = static_cast<std::uintmax_t>(line.size()) + 1U;
    const bool would_exceed =
        size_ > 0 &&
        (size_ >= policy_.max_bytes || needed > policy_.max_bytes - size_);
    if (would_exceed) {
        std::string error;
        if (!rotate(error)) {
            last_error_ = error.empty() ? "log rotation failed" : error;
            return false;
        }
    }

    stream_.write(line.data(), static_cast<std::streamsize>(line.size()));
    stream_.put('\n');
    stream_.flush();
    if (!stream_) {
        last_error_ = "could not write to the log file";
        return false;
    }

    size_ += needed;
    return true;
}

bool RotatingFileSink::rotate(std::string& error) {
    stream_.close();
    std::error_code ec;

    if (policy_.max_files == 0) {
        std::filesystem::remove(path_, ec);
        if (ec) {
            error = "could not remove the old log file: " + ec.message();
        }
    } else {
        std::filesystem::remove(rotated_path(policy_.max_files), ec);
        if (ec) {
            error = "could not remove the oldest log file: " + ec.message();
        }

        if (error.empty()) {
            for (int index = policy_.max_files - 1; index >= 1; --index) {
                const auto from = rotated_path(index);
                if (!std::filesystem::exists(from, ec)) {
                    if (ec) {
                        error = "could not inspect the rotated logs: " + ec.message();
                        break;
                    }
                    continue;
                }
                std::filesystem::rename(from, rotated_path(index + 1), ec);
                if (ec) {
                    error = "could not rotate the logs: " + ec.message();
                    break;
                }
            }
        }

        if (error.empty() && std::filesystem::exists(path_, ec)) {
            if (ec) {
                error = "could not inspect the log file: " + ec.message();
            } else {
                std::filesystem::rename(path_, rotated_path(1), ec);
                if (ec) {
                    error = "could not rotate the log file: " + ec.message();
                }
            }
        }
    }

    if (!error.empty()) {
        // Keep logging into the existing file instead of losing records.
        stream_.open(path_, std::ios::binary | std::ios::app);
        return false;
    }

    stream_.open(path_, std::ios::binary | std::ios::trunc);
    if (!stream_) {
        error = "could not reopen the log file after rotation";
        return false;
    }

    size_ = 0;
    ++rotations_;
    return true;
}

std::filesystem::path RotatingFileSink::rotated_path(int index) const {
    return rotated_sibling(path_, index);
}

std::vector<std::filesystem::path> log_file_paths(const std::filesystem::path& path,
                                                  const LogRotationPolicy& policy) {
    std::vector<std::filesystem::path> files;
    if (path.empty()) {
        return files;
    }
    files.push_back(path);
    for (int index = 1; index <= policy.max_files; ++index) {
        files.push_back(rotated_sibling(path, index));
    }
    return files;
}

std::size_t remove_log_files(const std::filesystem::path& path,
                             const LogRotationPolicy& policy,
                             std::string& error) {
    error.clear();
    if (path.empty()) {
        error = "log path is empty";
        return 0;
    }

    std::size_t removed = 0;
    for (const auto& candidate : log_file_paths(path, policy)) {
        std::error_code ec;
        const bool exists = std::filesystem::exists(candidate, ec);
        if (ec) {
            error = "could not inspect " + candidate.string() + ": " + ec.message();
            return removed;
        }
        if (!exists) {
            continue;
        }
        if (!std::filesystem::remove(candidate, ec) || ec) {
            error = "could not remove " + candidate.string() + ": " +
                    (ec ? ec.message() : std::string("unknown error"));
            return removed;
        }
        ++removed;
    }
    return removed;
}

const std::filesystem::path& RotatingFileSink::path() const {
    return path_;
}

std::uintmax_t RotatingFileSink::size_bytes() const {
    return size_;
}

std::uint64_t RotatingFileSink::rotations() const {
    return rotations_;
}

const std::string& RotatingFileSink::last_error() const {
    return last_error_;
}

} // namespace veldroid::core
