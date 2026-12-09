#pragma once

#include "veldroid/packages/android_manifest.hpp"

#include <cstddef>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace veldroid::packages {

/// Android ABI directory names that can appear under `lib/` in an APK.
enum class ApkAbi {
    ArmeabiV7a,
    Arm64V8a,
    X86,
    X86_64,
    Mips,
    Mips64,
    RiscV64,
};

[[nodiscard]] std::string to_string(ApkAbi abi);
[[nodiscard]] std::optional<ApkAbi> apk_abi_from_directory(std::string_view directory);

enum class ApkVerdict {
    /// The inspection itself failed; `error` explains why.
    Invalid,
    /// No native libraries. Architecture independent.
    PureJava,
    /// Contains x86_64 libraries, matching the x86_64 guest.
    RunsNatively,
    /// Only ARM libraries. VelDroid ships no ARM translation.
    ArmOnly,
    /// Native libraries are present but none are usable on x86_64.
    UnsupportedAbi,
};

struct ApkInspection {
    bool ok = false;
    /// Set when `ok` is false. Always user-facing and actionable.
    std::string error;
    std::string file_name;
    std::string format = "apk";
    std::vector<ApkAbi> native_abis;
    std::size_t native_library_count = 0;
    bool has_native_code = false;
    bool is_split = false;
    ApkVerdict verdict = ApkVerdict::Invalid;
    /// One or two sentences for the install dialog. Never claims compatibility.
    std::string explanation;
    /// Metadata from `AndroidManifest.xml`. Only `inspect_apk_file()` can fill
    /// it, because entry lists carry no payload. Absent when the manifest could
    /// not be decompressed or parsed; `warnings` then explains why.
    std::optional<ManifestInfo> manifest;
    std::vector<std::string> warnings;
};

/// Inspects an APK from its stored entry names. The caller still owns archive
/// reading, so this stays testable without touching the filesystem.
///
/// `AndroidManifest.xml` must be present at the archive root. ARM-only native
/// libraries are reported as such; they are never described as runnable.
[[nodiscard]] ApkInspection inspect_apk_entries(std::string_view file_name,
                                                const std::vector<std::string>& entry_names);

/// Reads the central directory and inspects it. `.apk` only; Android bundlesets
/// (`.apks`) and XAPKs are rejected with an explanation because they need the
/// documented split flow rather than a single-file install. When
/// `AndroidManifest.xml` can be decompressed and parsed, its metadata is
/// attached to `manifest`, and label/`versionName` references are resolved from
/// `resources.arsc` when that table is present and usable. Otherwise the ABI
/// verdict still stands and `warnings` explains the gap.
[[nodiscard]] ApkInspection inspect_apk_file(const std::filesystem::path& path);

/// Combines the entry lists of a base APK and its split parts. Native ABIs are
/// unioned, so a base APK without libraries still reports the ABI of a split
/// that carries them. `is_split` is set when more than one part is supplied.
[[nodiscard]] ApkInspection inspect_apk_bundle(std::string_view file_name,
                                               const std::vector<std::vector<std::string>>& parts);

} // namespace veldroid::packages
