#include "veldroid/packages/apk_inspector.hpp"

#include "veldroid/packages/resource_table.hpp"
#include "veldroid/packages/zip_archive.hpp"

#include <algorithm>
#include <cctype>
#include <set>
#include <string>
#include <string_view>
#include <utility>

namespace veldroid::packages {
namespace {

constexpr std::string_view kManifestEntry = "AndroidManifest.xml";
constexpr std::string_view kResourceTableEntry = "resources.arsc";
/// Real manifests are far smaller. The cap keeps a hostile compressed entry
/// from forcing a large allocation before parsing starts.
constexpr std::size_t kMaxManifestBytes = 8U * 1024U * 1024U;
/// Resource tables are usually much larger than manifests but still bounded, so
/// a hostile archive cannot force an unbounded allocation here.
constexpr std::size_t kMaxResourceTableBytes = 64U * 1024U * 1024U;

struct AbiEntry {
    std::string_view directory;
    ApkAbi abi;
};

constexpr AbiEntry kAbiTable[] = {
    {"armeabi-v7a", ApkAbi::ArmeabiV7a},
    {"arm64-v8a", ApkAbi::Arm64V8a},
    {"x86", ApkAbi::X86},
    {"x86_64", ApkAbi::X86_64},
    {"mips", ApkAbi::Mips},
    {"mips64", ApkAbi::Mips64},
    {"riscv64", ApkAbi::RiscV64},
};

struct NativeScan {
    std::set<ApkAbi> abis;
    std::set<std::string> unknown_directories;
    std::size_t library_count = 0;
};

bool contains_manifest(const std::vector<std::string>& names) {
    return std::find(names.begin(), names.end(), std::string(kManifestEntry)) != names.end();
}

void scan_entry(std::string_view name, NativeScan& scan) {
    if (name.rfind("lib/", 0) != 0) {
        return;
    }
    const auto abi_end = name.find('/', 4);
    if (abi_end == std::string_view::npos) {
        return;
    }
    const std::string_view directory = name.substr(4, abi_end - 4);
    const std::string_view remainder = name.substr(abi_end + 1);
    if (directory.empty() || remainder.empty() || !remainder.ends_with(".so")) {
        return;
    }

    ++scan.library_count;
    const auto abi = apk_abi_from_directory(directory);
    if (abi.has_value()) {
        scan.abis.insert(*abi);
    } else {
        scan.unknown_directories.insert(std::string(directory));
    }
}

std::string join_abis(const std::set<ApkAbi>& abis) {
    std::string text;
    for (const auto abi : abis) {
        if (!text.empty()) {
            text += ", ";
        }
        text += to_string(abi);
    }
    return text;
}

std::string join_other_abis(const std::set<ApkAbi>& abis, ApkAbi skip) {
    std::string text;
    for (const auto abi : abis) {
        if (abi == skip) {
            continue;
        }
        if (!text.empty()) {
            text += ", ";
        }
        text += to_string(abi);
    }
    return text;
}

std::string join_strings(const std::set<std::string>& values) {
    std::string text;
    for (const auto& value : values) {
        if (!text.empty()) {
            text += ", ";
        }
        text += value;
    }
    return text;
}

bool is_arm(ApkAbi abi) {
    return abi == ApkAbi::ArmeabiV7a || abi == ApkAbi::Arm64V8a;
}

void finalize(ApkInspection& inspection, const NativeScan& scan, std::size_t part_count) {
    inspection.has_native_code = scan.library_count > 0;
    inspection.native_library_count = scan.library_count;
    inspection.native_abis.assign(scan.abis.begin(), scan.abis.end());
    inspection.is_split = part_count > 1;

    const bool has_arm = std::any_of(scan.abis.begin(), scan.abis.end(), is_arm);
    const bool has_x86 = scan.abis.count(ApkAbi::X86) > 0;
    const bool has_x86_64 = scan.abis.count(ApkAbi::X86_64) > 0;

    std::string explanation;
    if (scan.library_count == 0) {
        inspection.verdict = ApkVerdict::PureJava;
        explanation = "No native libraries were found. The app is architecture independent and "
                      "can be installed.";
    } else if (has_x86_64) {
        inspection.verdict = ApkVerdict::RunsNatively;
        explanation = "Contains x86_64 native libraries";
        const std::string others = join_other_abis(scan.abis, ApkAbi::X86_64);
        if (!others.empty()) {
            explanation += " (also " + others + ")";
        }
        explanation += ". These match the x86_64 Android guest.";
    } else if (scan.abis.empty()) {
        inspection.verdict = ApkVerdict::UnsupportedAbi;
        explanation = "Native libraries use unrecognized ABI directories (" +
                      join_strings(scan.unknown_directories) +
                      "). VelDroid cannot confirm they run on the x86_64 guest.";
    } else if (std::all_of(scan.abis.begin(), scan.abis.end(), is_arm)) {
        inspection.verdict = ApkVerdict::ArmOnly;
        explanation = "Contains only ARM native libraries (" + join_abis(scan.abis) +
                      "). VelDroid runs an x86_64 Android guest and ships no ARM translation, "
                      "so this app cannot run as-is.";
    } else if (has_x86) {
        inspection.verdict = ApkVerdict::UnsupportedAbi;
        explanation = "Contains native libraries for " + join_abis(scan.abis) +
                      " but not x86_64. The guest is x86_64 only, so 32-bit x86 libraries are "
                      "not supported.";
    } else {
        inspection.verdict = ApkVerdict::UnsupportedAbi;
        explanation = "Contains native libraries for " + join_abis(scan.abis) +
                      " but none for x86_64. This package cannot run on the x86_64 guest.";
    }

    if (!scan.unknown_directories.empty() && !scan.abis.empty()) {
        inspection.warnings.push_back(
            "Some native libraries use unrecognized ABI directories (" +
            join_strings(scan.unknown_directories) + ") and are ignored.");
    }
    if (has_x86_64 && has_arm) {
        inspection.warnings.push_back(
            "This package also contains ARM libraries; only the x86_64 ABI is used.");
    }

    if (inspection.is_split) {
        explanation = "Split install with " + std::to_string(part_count) + " parts. " + explanation;
    }
    inspection.explanation = std::move(explanation);
}

ApkInspection invalid(std::string error) {
    ApkInspection inspection;
    inspection.ok = false;
    inspection.error = std::move(error);
    return inspection;
}

std::string lowercase_extension(const std::filesystem::path& path) {
    std::string extension = path.extension().string();
    std::transform(extension.begin(), extension.end(), extension.begin(), [](unsigned char value) {
        return static_cast<char>(std::tolower(static_cast<int>(value)));
    });
    return extension;
}

std::string unresolved_reference_warning(std::string_view field,
                                         const ResourceStringLookup& lookup) {
    std::string warning = "The " + std::string(field) +
                          " is a resource reference that could not be resolved";
    if (!lookup.error.empty()) {
        warning += ": " + lookup.error;
    } else {
        warning += " (the resource has no string value).";
    }
    return warning;
}

/// Resolves manifest `@string/...` references from `resources.arsc` when the
/// archive carries one. Unresolved references stay empty and are warned about;
/// this never invents a label or version name.
void resolve_manifest_references(ApkInspection& inspection,
                                 const std::filesystem::path& path,
                                 ManifestInfo& manifest) {
    const bool wants_label = manifest.label_resource_id.has_value();
    const bool wants_version_name = manifest.version_name_resource_id.has_value();
    if (!wants_label && !wants_version_name) {
        return;
    }

    const ZipEntryData entry =
        read_zip_entry(path, kResourceTableEntry, kMaxResourceTableBytes);
    if (!entry.ok) {
        if (wants_label) {
            inspection.warnings.push_back(
                "The application label is a resource reference, but resources.arsc was not "
                "read: " + entry.error);
        }
        if (wants_version_name) {
            inspection.warnings.push_back(
                "versionName is a resource reference, but resources.arsc was not read: " +
                entry.error);
        }
        return;
    }

    if (wants_label) {
        const ResourceStringLookup lookup =
            resolve_string_resource(entry.bytes, *manifest.label_resource_id);
        if (lookup.resolved) {
            manifest.label = lookup.value;
        } else {
            inspection.warnings.push_back(
                unresolved_reference_warning("application label", lookup));
        }
    }
    if (wants_version_name) {
        const ResourceStringLookup lookup =
            resolve_string_resource(entry.bytes, *manifest.version_name_resource_id);
        if (lookup.resolved) {
            manifest.version_name = lookup.value;
        } else {
            inspection.warnings.push_back(
                unresolved_reference_warning("versionName", lookup));
        }
    }
}

/// Fills `inspection.manifest` from the archive when possible. A manifest that
/// cannot be read or parsed is reported as a warning instead of failing the
/// whole inspection, because the ABI verdict stays valid without it.
void read_manifest(ApkInspection& inspection, const std::filesystem::path& path) {
    const ZipEntryData entry = read_zip_entry(path, kManifestEntry, kMaxManifestBytes);
    if (!entry.ok) {
        inspection.warnings.push_back("AndroidManifest.xml was not read: " + entry.error);
        return;
    }

    ManifestParseResult parsed = parse_android_manifest(entry.bytes);
    for (const auto& warning : parsed.warnings) {
        inspection.warnings.push_back("AndroidManifest.xml: " + warning);
    }
    if (!parsed.ok) {
        inspection.warnings.push_back("AndroidManifest.xml was not parsed: " + parsed.error);
        return;
    }

    if (!parsed.manifest.split.empty()) {
        inspection.warnings.push_back(
            "This APK is split part '" + parsed.manifest.split +
            "'. It needs its base APK and sibling split parts to be installed.");
    }
    ManifestInfo manifest = std::move(parsed.manifest);
    resolve_manifest_references(inspection, path, manifest);
    inspection.manifest = std::move(manifest);
}

} // namespace

std::string to_string(ApkAbi abi) {
    switch (abi) {
    case ApkAbi::ArmeabiV7a:
        return "armeabi-v7a";
    case ApkAbi::Arm64V8a:
        return "arm64-v8a";
    case ApkAbi::X86:
        return "x86";
    case ApkAbi::X86_64:
        return "x86_64";
    case ApkAbi::Mips:
        return "mips";
    case ApkAbi::Mips64:
        return "mips64";
    case ApkAbi::RiscV64:
        return "riscv64";
    }
    return "unknown";
}

std::optional<ApkAbi> apk_abi_from_directory(std::string_view directory) {
    for (const auto& entry : kAbiTable) {
        if (entry.directory == directory) {
            return entry.abi;
        }
    }
    return std::nullopt;
}

ApkInspection inspect_apk_entries(std::string_view file_name,
                                   const std::vector<std::string>& entry_names) {
    if (entry_names.empty()) {
        return invalid("The archive contains no entries.");
    }
    if (!contains_manifest(entry_names)) {
        return invalid("The archive is not an APK: AndroidManifest.xml is missing.");
    }

    NativeScan scan;
    for (const auto& name : entry_names) {
        scan_entry(name, scan);
    }

    ApkInspection inspection;
    inspection.ok = true;
    inspection.file_name = std::string(file_name);
    finalize(inspection, scan, 1);
    return inspection;
}

ApkInspection inspect_apk_file(const std::filesystem::path& path) {
    const std::string extension = lowercase_extension(path);
    if (extension == ".apks" || extension == ".xapk") {
        return invalid("Android bundlesets (.apks) and XAPKs are not installed as a single file. "
                       "Use the split install flow with the base APK and its split parts.");
    }
    if (extension != ".apk") {
        return invalid("Only .apk files are supported; '" + path.filename().string() +
                       "' cannot be installed.");
    }

    const ZipDirectory directory = read_zip_directory(path);
    if (!directory.ok) {
        return invalid("Cannot read '" + path.filename().string() + "' as an APK: " +
                       directory.error);
    }

    std::vector<std::string> names;
    names.reserve(directory.entries.size());
    for (const auto& entry : directory.entries) {
        names.push_back(entry.name);
    }

    ApkInspection inspection = inspect_apk_entries(path.filename().string(), names);
    if (inspection.ok) {
        read_manifest(inspection, path);
    }
    return inspection;
}

ApkInspection inspect_apk_bundle(std::string_view file_name,
                                  const std::vector<std::vector<std::string>>& parts) {
    if (parts.empty()) {
        return invalid("A split install needs at least the base APK.");
    }

    NativeScan scan;
    for (std::size_t index = 0; index < parts.size(); ++index) {
        const auto& entries = parts[index];
        if (entries.empty()) {
            return invalid("Split part " + std::to_string(index + 1) + " contains no entries.");
        }
        if (!contains_manifest(entries)) {
            return invalid("Split part " + std::to_string(index + 1) +
                           " is not an APK: AndroidManifest.xml is missing.");
        }
        for (const auto& name : entries) {
            scan_entry(name, scan);
        }
    }

    ApkInspection inspection;
    inspection.ok = true;
    inspection.file_name = std::string(file_name);
    inspection.format = parts.size() > 1 ? "apk+split" : "apk";
    finalize(inspection, scan, parts.size());
    return inspection;
}

} // namespace veldroid::packages
