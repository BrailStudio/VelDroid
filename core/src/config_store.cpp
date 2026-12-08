#include "veldroid/core/config_store.hpp"

#include "veldroid/core/atomic_file.hpp"
#include "veldroid/core/file_lock.hpp"

#include <cstddef>
#include <exception>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>

namespace veldroid::core {
namespace {

/// A configuration file is a few kilobytes. Refusing anything larger keeps a
/// corrupt or hostile file from being read into memory without a bound.
constexpr std::size_t kMaxConfigBytes = 1024U * 1024U;

} // namespace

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

    auto lock = FileLock::try_acquire(directory / ".writer.lock", error);
    if (!lock) {
        return nullptr;
    }

    return std::unique_ptr<InstanceConfigStore>(
        new InstanceConfigStore(std::move(directory), std::move(lock)));
}

InstanceConfigStore::InstanceConfigStore(std::filesystem::path directory,
                                         std::unique_ptr<FileLock> lock)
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
    if (!read_small_file(path, kMaxConfigBytes, text, error)) {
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

    std::string write_error;
    if (!write_file_atomically(destination, body, write_error)) {
        error = "could not write configuration: " + write_error;
        return false;
    }
    return true;
}

} // namespace veldroid::core
