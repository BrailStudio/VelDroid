#pragma once

#include "veldroid/core/hardware_info.hpp"
#include "veldroid/core/hardware_probe.hpp"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace veldroid::core {

/// Written wherever a value was not measured. Reports never substitute zero,
/// false or a guessed value for an absent measurement.
inline constexpr const char* kNotMeasured = "Not measured";

/// Human-readable byte count using binary units. Zero is `0 bytes`; callers
/// decide when zero means "not measured".
[[nodiscard]] std::string format_bytes(std::uintmax_t bytes);

/// An extra named fact that is not part of `HardwareInfo`, for example the
/// active renderer or the QEMU accelerator. Callers provide the value; the
/// report does not invent one.
struct DiagnosticFact {
    std::string name;
    std::string value;
};

struct DiagnosticsReport {
    std::string product_name;
    std::string product_version;
    /// Unix epoch milliseconds. Zero is replaced by the system clock.
    std::int64_t generated_at_ms = 0;
    /// Empty when the report is not tied to an instance. An unsafe id is
    /// dropped rather than written into a support bundle.
    std::string instance_id;
    /// Name of the probe that produced `hardware`, for example
    /// `windows-win32` or `static`.
    std::string hardware_backend;
    HardwareInfo hardware;
    std::vector<DiagnosticFact> facts;
};

/// Probes the host once and stamps the report. `generated_at_ms <= 0` uses the
/// system clock. Does not read guest data, files or configuration.
[[nodiscard]] DiagnosticsReport collect_diagnostics(const IHardwareProbe& probe,
                                                    std::string instance_id = {},
                                                    std::int64_t generated_at_ms = 0);

/// Human-readable report. Unmeasured values are printed as `Not measured`.
[[nodiscard]] std::string diagnostics_to_text(const DiagnosticsReport& report);

/// One JSON object, schema `veldroid.diagnostics.v1`. Includes an
/// `unmeasured_fields` array so a consumer cannot mistake a default for data.
[[nodiscard]] std::string diagnostics_to_json(const DiagnosticsReport& report);

/// A file that will be copied into a support bundle. `name` is the flat name in
/// the bundle, never a path, so a bundle cannot recreate a directory tree.
struct SupportBundleFile {
    std::filesystem::path source;
    std::string name;
};

struct SupportBundlePolicy {
    /// Hard cap on copied log bytes. Diagnostics files are always small and are
    /// not counted against this cap.
    std::uintmax_t max_total_bytes = 32U * 1024U * 1024U;
    std::size_t max_files = 16;
};

/// A validated, not yet written bundle. `destination` must be an empty or
/// non-existent directory. Building a plan touches file metadata only.
struct SupportBundlePlan {
    std::filesystem::path destination;
    DiagnosticsReport report;
    std::vector<SupportBundleFile> files;
    std::uintmax_t total_bytes = 0;
    SupportBundlePolicy policy;
};

/// Builds and validates a plan. On failure returns a plan with an empty
/// destination and fills `error`. The destination is not created here.
[[nodiscard]] SupportBundlePlan plan_support_bundle(const DiagnosticsReport& report,
                                                    std::filesystem::path destination,
                                                    std::vector<SupportBundleFile> files,
                                                    SupportBundlePolicy policy,
                                                    std::string& error);

/// Lists the destination, every file to be copied and every category that is
/// never collected. Show this to the user before export; it is the consent
/// prompt's source of truth.
[[nodiscard]] std::string describe_support_bundle(const SupportBundlePlan& plan);

/// Writes `diagnostics.txt`, `diagnostics.json` and the planned log files into
/// the destination directory. Refuses unless `paths_acknowledged` is true, which
/// the caller may only set after showing `describe_support_bundle` to the user.
/// Refuses a non-empty destination and never overwrites a file.
[[nodiscard]] bool export_support_bundle(const SupportBundlePlan& plan,
                                         bool paths_acknowledged,
                                         std::string& error);

} // namespace veldroid::core
