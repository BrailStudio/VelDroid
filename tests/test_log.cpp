#include "veldroid/core/log.hpp"

#include <gtest/gtest.h>
#include <nlohmann/json.hpp>

#include <atomic>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

namespace fs = std::filesystem;

using veldroid::core::kMaxLogFieldValueBytes;
using veldroid::core::kMaxLogMessageBytes;
using veldroid::core::LogLevel;
using veldroid::core::LogRecord;
using veldroid::core::Logger;
using veldroid::core::LogRotationPolicy;
using veldroid::core::LogSink;
using veldroid::core::RotatingFileSink;
using veldroid::core::log_file_paths;
using veldroid::core::log_level_from_string;
using veldroid::core::remove_log_files;
using veldroid::core::sanitise;
using veldroid::core::to_json_line;
using veldroid::core::to_string;
using veldroid::core::validate;

std::string unique_name(std::string_view prefix) {
    static std::atomic<std::uint64_t> counter{0};
    const auto ticks = std::chrono::steady_clock::now().time_since_epoch().count();
    return std::string(prefix) + "-" + std::to_string(ticks) + "-" +
           std::to_string(counter.fetch_add(1));
}

class TempDirectory {
public:
    TempDirectory() : path_(fs::temp_directory_path() / unique_name("veldroid-log-test")) {
        std::error_code ignored;
        fs::create_directories(path_, ignored);
    }
    ~TempDirectory() {
        std::error_code ignored;
        fs::remove_all(path_, ignored);
    }

    TempDirectory(const TempDirectory&) = delete;
    TempDirectory& operator=(const TempDirectory&) = delete;

    const fs::path& path() const { return path_; }

private:
    fs::path path_;
};

class MemorySink final : public LogSink {
public:
    bool write(std::string_view line) override {
        if (fail) {
            return false;
        }
        lines.emplace_back(line);
        return true;
    }

    std::vector<std::string> lines;
    bool fail = false;
};

bool has_code(const veldroid::core::ValidationReport& report, std::string_view code) {
    for (const auto& issue : report.issues()) {
        if (issue.code == code) {
            return true;
        }
    }
    return false;
}

std::string read_text(const fs::path& path) {
    std::ifstream stream(path, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(stream),
                       std::istreambuf_iterator<char>());
}

void write_text(const fs::path& path, std::string_view text) {
    std::ofstream stream(path, std::ios::binary | std::ios::trunc);
    stream.write(text.data(), static_cast<std::streamsize>(text.size()));
}

std::string sixty_byte_line(char digit) {
    return "line-" + std::string(54, 'x') + digit;
}

TEST(Log, LevelsRoundTrip) {
    EXPECT_EQ(to_string(LogLevel::Debug), "debug");
    EXPECT_EQ(to_string(LogLevel::Warning), "warning");
    EXPECT_EQ(to_string(LogLevel::Error), "error");
    ASSERT_TRUE(log_level_from_string("info").has_value());
    EXPECT_EQ(*log_level_from_string("info"), LogLevel::Info);
    EXPECT_FALSE(log_level_from_string("verbose").has_value());
    EXPECT_FALSE(log_level_from_string("").has_value());
}

TEST(Log, LoggerStampsFiltersAndSerialises) {
    MemorySink sink;
    std::int64_t now = 1'700'000'000'000;
    Logger logger(sink, LogLevel::Info, [&now] { return now; });

    LogRecord ignored;
    ignored.level = LogLevel::Debug;
    ignored.component = "core";
    ignored.message = "not written";
    EXPECT_TRUE(logger.log(ignored));
    EXPECT_TRUE(sink.lines.empty());

    LogRecord record;
    record.component = "core";
    record.message = "instance started";
    record.instance_id = "gaming";
    record.fields = {{"cores", "4"}};
    EXPECT_TRUE(logger.log(record));
    ASSERT_EQ(sink.lines.size(), 1U);

    const auto line = nlohmann::json::parse(sink.lines.front());
    EXPECT_EQ(line["schema"], "veldroid.log.v1");
    EXPECT_EQ(line["timestamp_ms"], now);
    EXPECT_EQ(line["level"], "info");
    EXPECT_EQ(line["component"], "core");
    EXPECT_EQ(line["instance_id"], "gaming");
    EXPECT_EQ(line["message"], "instance started");
    EXPECT_EQ(line["fields"]["cores"], "4");
    EXPECT_EQ(line["suppressed_fields"], 0);

    now = 1'700'000'001'000;
    logger.set_minimum_level(LogLevel::Error);
    EXPECT_EQ(logger.minimum_level(), LogLevel::Error);
    LogRecord warning;
    warning.level = LogLevel::Warning;
    warning.component = "core";
    warning.message = "filtered by level";
    EXPECT_TRUE(logger.log(warning));
    EXPECT_EQ(sink.lines.size(), 1U);
}

TEST(Log, SinkFailureIsReportedButNotThrown) {
    MemorySink sink;
    sink.fail = true;
    Logger logger(sink, LogLevel::Debug, [] { return 1; });

    LogRecord record;
    record.component = "core";
    record.message = "write fails";
    EXPECT_FALSE(logger.log(record));
    EXPECT_TRUE(sink.lines.empty());
}

TEST(Log, ValidationUsesZeroAsUnstampedNotInvalid) {
    LogRecord record;
    record.component = "core";
    record.message = "message";
    EXPECT_TRUE(validate(record).ok());

    record.timestamp_ms = -1;
    EXPECT_FALSE(validate(record).ok());
    EXPECT_TRUE(has_code(validate(record), "log.timestamp.invalid"));

    record.timestamp_ms = 123;
    record.component.clear();
    EXPECT_TRUE(has_code(validate(record), "log.component.empty"));
}

TEST(Log, SensitiveFieldsAreDroppedAndCounted) {
    LogRecord record;
    record.component = "core";
    record.message = "credentials entered";
    record.fields = {
        {"password", "hunter2"},   {"apiKey", "secret"},   {"keycode", "30"},
        {"clipboard_text", "..."}, {"cores", "4"},
    };

    const auto report = validate(record);
    EXPECT_TRUE(has_code(report, "log.field.sensitive"));

    const auto clean = sanitise(record);
    ASSERT_EQ(clean.fields.size(), 1U);
    EXPECT_EQ(clean.fields.at("cores"), "4");
    EXPECT_EQ(clean.suppressed_fields, 4U);
}

TEST(Log, ControlCharactersBecomePrintable) {
    LogRecord record;
    record.component = std::string("x") + '\x01';
    record.message = "first\nsecond\tthird";
    record.timestamp_ms = 1;

    const auto clean = sanitise(record);
    EXPECT_EQ(clean.component, "x?");
    EXPECT_EQ(clean.message, "first second third");
}

TEST(Log, InvalidUtf8IsReplacedAndValidUtf8Kept) {
    LogRecord record;
    record.component = "core";
    record.message = "\xC0\xAF";
    record.timestamp_ms = 1;
    EXPECT_EQ(sanitise(record).message, "??");

    record.message = "日本語";
    EXPECT_EQ(sanitise(record).message, "日本語");
}

TEST(Log, TextIsTruncatedOnCodePointBoundaries) {
    LogRecord record;
    record.component = "core";
    record.timestamp_ms = 1;

    record.message = std::string(kMaxLogMessageBytes + 10, 'a');
    EXPECT_EQ(sanitise(record).message.size(), kMaxLogMessageBytes);

    record.message = "field";
    record.fields = {{"text", std::string(kMaxLogFieldValueBytes - 1, 'a') + "€"}};
    const auto clean = sanitise(record);
    ASSERT_EQ(clean.fields.count("text"), 1U);
    EXPECT_EQ(clean.fields.at("text").size(), kMaxLogFieldValueBytes - 1);
}

TEST(Log, UnsafeInstanceIdIsDropped) {
    LogRecord record;
    record.component = "core";
    record.message = "message";
    record.timestamp_ms = 1;
    record.instance_id = "../escape";
    EXPECT_TRUE(sanitise(record).instance_id.empty());

    record.instance_id = "Gaming";
    EXPECT_TRUE(sanitise(record).instance_id.empty());

    record.instance_id = "gaming-2";
    EXPECT_EQ(sanitise(record).instance_id, "gaming-2");
}

TEST(Log, JsonLineIsOneObjectAndFallsBackSafely) {
    LogRecord record;
    record.component = "core";
    record.message = "message";
    record.timestamp_ms = 1;
    record.instance_id = "gaming";
    record.fields = {{"a", "1"}};

    const auto line = to_json_line(record);
    EXPECT_EQ(line.find('\n'), std::string::npos);
    const auto parsed = nlohmann::json::parse(line);
    EXPECT_EQ(parsed["schema"], "veldroid.log.v1");
    EXPECT_EQ(parsed["fields"]["a"], "1");

    LogRecord invalid;
    invalid.component = "core";
    invalid.message = "\xFF";
    const auto fallback = nlohmann::json::parse(to_json_line(invalid));
    EXPECT_EQ(fallback["message"], "record could not be serialised");
}

TEST(Log, RotationKeepsBoundedSiblingFiles) {
    TempDirectory directory;
    const auto path = directory.path() / "logs" / "app.log";
    std::string error;
    LogRotationPolicy policy;
    policy.max_bytes = 100;
    policy.max_files = 2;

    auto sink = RotatingFileSink::open(path, policy, error);
    ASSERT_TRUE(sink != nullptr) << error;

    for (const char digit : {'1', '2', '3', '4'}) {
        ASSERT_TRUE(sink->write(sixty_byte_line(digit))) << sink->last_error();
    }

    EXPECT_EQ(sink->rotations(), 3U);
    EXPECT_EQ(sink->size_bytes(), 61U);
    sink.reset();

    EXPECT_EQ(read_text(path), sixty_byte_line('4') + "\n");
    EXPECT_EQ(read_text(path.string() + ".1"), sixty_byte_line('3') + "\n");
    EXPECT_EQ(read_text(path.string() + ".2"), sixty_byte_line('2') + "\n");
    EXPECT_FALSE(fs::exists(path.string() + ".3"));

    EXPECT_EQ(log_file_paths(path, policy).size(), 3U);

    error.clear();
    EXPECT_EQ(remove_log_files(path, policy, error), 3U) << error;
    EXPECT_TRUE(error.empty());
    EXPECT_FALSE(fs::exists(path));
    EXPECT_FALSE(fs::exists(path.string() + ".1"));
    EXPECT_FALSE(fs::exists(path.string() + ".2"));
    EXPECT_EQ(remove_log_files(path, policy, error), 0U);
}

TEST(Log, ZeroRetainedFilesDiscardsOldData) {
    TempDirectory directory;
    const auto path = directory.path() / "app.log";
    std::string error;
    LogRotationPolicy policy;
    policy.max_bytes = 100;
    policy.max_files = 0;

    auto sink = RotatingFileSink::open(path, policy, error);
    ASSERT_TRUE(sink != nullptr) << error;
    ASSERT_TRUE(sink->write(sixty_byte_line('1')));
    ASSERT_TRUE(sink->write(sixty_byte_line('2')));

    EXPECT_EQ(sink->rotations(), 1U);
    EXPECT_EQ(sink->size_bytes(), 61U);
    sink.reset();
    EXPECT_EQ(read_text(path), sixty_byte_line('2') + "\n");
    EXPECT_FALSE(fs::exists(path.string() + ".1"));
}

TEST(Log, ExistingFileIsCountedBeforeRotation) {
    TempDirectory directory;
    const auto path = directory.path() / "app.log";
    write_text(path, std::string(50, 'a'));

    std::string error;
    LogRotationPolicy policy;
    policy.max_bytes = 100;
    policy.max_files = 1;

    auto sink = RotatingFileSink::open(path, policy, error);
    ASSERT_TRUE(sink != nullptr) << error;
    EXPECT_EQ(sink->size_bytes(), 50U);

    ASSERT_TRUE(sink->write(sixty_byte_line('1'))) << sink->last_error();
    EXPECT_EQ(sink->rotations(), 1U);
    EXPECT_EQ(sink->size_bytes(), 61U);
    sink.reset();
    EXPECT_EQ(read_text(path.string() + ".1"), std::string(50, 'a'));
}

TEST(Log, InvalidPoliciesAndNewlinesAreRefused) {
    TempDirectory directory;
    const auto path = directory.path() / "app.log";
    std::string error;

    EXPECT_EQ(RotatingFileSink::open(path, LogRotationPolicy{0, 3}, error), nullptr);
    EXPECT_FALSE(error.empty());

    error.clear();
    EXPECT_EQ(RotatingFileSink::open(path, LogRotationPolicy{100, -1}, error), nullptr);
    EXPECT_FALSE(error.empty());

    error.clear();
    EXPECT_EQ(RotatingFileSink::open({}, LogRotationPolicy{}, error), nullptr);
    EXPECT_FALSE(error.empty());

    error.clear();
    auto sink = RotatingFileSink::open(path, LogRotationPolicy{100, 1}, error);
    ASSERT_TRUE(sink != nullptr) << error;
    EXPECT_FALSE(sink->write("bad\nline"));
    EXPECT_NE(sink->last_error().find("newline"), std::string::npos);
    EXPECT_EQ(sink->size_bytes(), 0U);
}

} // namespace
