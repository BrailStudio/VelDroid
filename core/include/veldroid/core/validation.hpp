#pragma once

#include <string>
#include <utility>
#include <vector>

namespace veldroid::core {

enum class Severity {
    Info,
    Warning,
    Error,
};

struct ValidationIssue {
    Severity severity = Severity::Error;
    std::string code;
    std::string message;
};

/// Collects structured validation findings. `ok()` is false when at least one
/// issue has Severity::Error. Warnings are advisory and must be surfaced to the
/// user rather than silently dropped.
class ValidationReport {
public:
    void add(Severity severity, std::string code, std::string message) {
        issues_.push_back(ValidationIssue{severity, std::move(code), std::move(message)});
    }

    void error(std::string code, std::string message) {
        add(Severity::Error, std::move(code), std::move(message));
    }

    void warning(std::string code, std::string message) {
        add(Severity::Warning, std::move(code), std::move(message));
    }

    void info(std::string code, std::string message) {
        add(Severity::Info, std::move(code), std::move(message));
    }

    [[nodiscard]] bool ok() const {
        for (const auto& issue : issues_) {
            if (issue.severity == Severity::Error) {
                return false;
            }
        }
        return true;
    }

    [[nodiscard]] bool has_warnings() const {
        for (const auto& issue : issues_) {
            if (issue.severity == Severity::Warning) {
                return true;
            }
        }
        return false;
    }

    [[nodiscard]] const std::vector<ValidationIssue>& issues() const { return issues_; }

    [[nodiscard]] std::size_t error_count() const {
        std::size_t count = 0;
        for (const auto& issue : issues_) {
            if (issue.severity == Severity::Error) {
                ++count;
            }
        }
        return count;
    }

private:
    std::vector<ValidationIssue> issues_;
};

} // namespace veldroid::core
