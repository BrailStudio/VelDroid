#include "veldroid/core/diagnostics.hpp"

#include "veldroid/core/instance_config.hpp"
#include "veldroid/core/log.hpp"
#include "veldroid/core/version.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <ctime>
#include <fstream>
#include <iterator>
#include <sstream>
#include <string_view>
#include <system_error>
#include <utility>

namespace veldroid::core {
namespace {

namespace fs = std::filesystem;

std::string text_or_unknown(const std::string& value) {
    return value.empty() ? std::string(kNotMeasured) : value;
}

std::string count_or_unknown(std::uint32_t value) {
    return value == 0 ? std::string(kNotMeasured) : std::to_string(value);
}

std::string bytes_or_unknown(std::uint64_t value) {
    if (value == 0) {
        return kNotMeasured;
    }
    return format_bytes(static_cast<std::uintmax_t>(value));
}

std::string boolean_word(bool value, const char* yes, const char* no) {
    return value ? yes : no;
}

/// Length of a well-formed UTF-8 sequence, or zero for an invalid or truncated
/// one. The diagnostics writer must never emit bytes that a JSON serialiser
/// would reject.
std::size_t utf8_length_at(std::string_view text, std::size_t index) {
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

/// Keeps one line of text printable and bounded. Control characters become
/// spaces, invalid UTF-8 becomes `?`, and truncation stops on a code-point
/// boundary.
std::string plain_text(std::string_view input, std::size_t max_bytes) {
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
        const auto length = utf8_length_at(input, index);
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

std::string iso_utc(std::int64_t timestamp_ms) {
    if (timestamp_ms <= 0) {
        return kNotMeasured;
    }
    const auto seconds = static_cast<std::time_t>(timestamp_ms / 1000);
    std::tm broken_down{};
#ifdef _WIN32
    if (gmtime_s(&broken_down, &seconds) != 0) {
        return "invalid timestamp";
    }
#else
    if (gmtime_r(&seconds, &broken_down) == nullptr) {
        return "invalid timestamp";
    }
#endif
    char buffer[32];
    if (std::strftime(buffer, sizeof(buffer), "%Y-%m-%dT%H:%M:%SZ", &broken_down) == 0) {
        return "invalid timestamp";
    }
    return buffer;
}

bool safe_bundle_name(std::string_view name) {
    if (name.empty() || name.size() > 96) {
        return false;
    }
    if (name.front() == '.' || name.front() == '-' || name.front() == '_') {
        return false;
    }
    for (const char character : name) {
        const auto byte = static_cast<unsigned char>(character);
        if (std::isalnum(byte) == 0 && character != '.' && character != '_' &&
            character != '-') {
            return false;
        }
    }
    return true;
}

bool write_file(const fs::path& file, std::string_view content, std::string& error) {
    std::ofstream stream(file, std::ios::binary | std::ios::trunc);
    if (!stream) {
        error = "could not create " + file.string();
        return false;
    }
    stream.write(content.data(), static_cast<std::streamsize>(content.size()));
    stream.close();
    if (!stream) {
        error = "could not write " + file.string();
        return false;
    }
    return true;
}

} // namespace

std::string format_bytes(std::uintmax_t bytes) {
    if (bytes == 0) {
        return "0 bytes";
    }
    static constexpr const char* kUnits[] = {"bytes", "KiB", "MiB", "GiB", "TiB"};
    double value = static_cast<double>(bytes);
    std::size_t unit = 0;
    while (value >= 1024.0 && unit + 1 < std::size(kUnits)) {
        value /= 1024.0;
        ++unit;
    }
    char buffer[48];
    if (unit == 0) {
        std::snprintf(buffer, sizeof(buffer), "%llu bytes",
                      static_cast<unsigned long long>(bytes));
    } else {
        std::snprintf(buffer, sizeof(buffer), "%.1f %s", value, kUnits[unit]);
    }
    return buffer;
}

DiagnosticsReport collect_diagnostics(const IHardwareProbe& probe,
                                      std::string instance_id,
                                      std::int64_t generated_at_ms) {
    DiagnosticsReport report;
    report.product_name = kProductName;
    report.product_version = kVersionString;
    report.generated_at_ms = generated_at_ms > 0 ? generated_at_ms : system_clock_ms();
    report.hardware = probe.probe();
    report.hardware_backend = probe.backend_name();

    if (!instance_id.empty()) {
        if (is_safe_instance_id(instance_id)) {
            report.instance_id = std::move(instance_id);
        } else {
            report.facts.push_back(
                DiagnosticFact{"instance_id", "not included: not a safe instance id"});
        }
    }

    return report;
}

std::string diagnostics_to_text(const DiagnosticsReport& report) {
    const auto& hardware = report.hardware;
    std::ostringstream out;

    out << text_or_unknown(report.product_name) << " "
        << text_or_unknown(report.product_version) << " diagnostics\n";
    out << "Generated: " << iso_utc(report.generated_at_ms) << " ("
        << report.generated_at_ms << " ms since Unix epoch)\n";
    out << "Instance: "
        << (report.instance_id.empty() ? std::string(kNotMeasured)
                                       : plain_text(report.instance_id, 48))
        << "\n";
    out << "Hardware probe: " << text_or_unknown(report.hardware_backend) << "\n";

    out << "\nCPU: " << text_or_unknown(hardware.cpu.model) << "\n";
    out << "  Vendor: " << text_or_unknown(hardware.cpu.vendor) << "\n";
    out << "  Cores: ";
    if (hardware.cpu.physical_cores == 0 && hardware.cpu.logical_cores == 0) {
        out << kNotMeasured;
    } else {
        out << (hardware.cpu.physical_cores == 0
                    ? std::string(kNotMeasured)
                    : std::to_string(hardware.cpu.physical_cores))
            << " physical / " << count_or_unknown(hardware.cpu.logical_cores)
            << " logical";
    }
    out << "\n";
    out << "  Firmware virtualization: "
        << boolean_word(hardware.cpu.virtualization_firmware_enabled, "detected",
                        "not detected")
        << "\n";
    out << "  Nested paging: "
        << boolean_word(hardware.cpu.nested_paging_supported, "supported",
                        "not confirmed")
        << "\n";

    out << "\nMemory: " << bytes_or_unknown(hardware.memory.total_bytes) << " total, "
        << bytes_or_unknown(hardware.memory.available_bytes) << " available\n";

    out << "\nGPU: " << text_or_unknown(hardware.gpu.name) << " ("
        << to_string(hardware.gpu.vendor) << ")\n";
    out << "  Driver: " << text_or_unknown(hardware.gpu.driver_version) << "\n";
    out << "  D3D11: " << boolean_word(hardware.gpu.d3d11_supported, "confirmed",
                                      "not confirmed")
        << "\n";
    out << "  Vulkan: " << boolean_word(hardware.gpu.vulkan_supported, "confirmed",
                                       "not confirmed")
        << "\n";

    out << "\nOS: " << text_or_unknown(hardware.os.name) << "\n";
    out << "  Build: " << count_or_unknown(hardware.os.build_number) << "\n";
    out << "  64-bit: " << boolean_word(hardware.os.is_64_bit, "yes", "no") << "\n";

    out << "\nStorage: " << bytes_or_unknown(hardware.storage.free_bytes) << " free\n";
    out << "  Media: ";
    if (!hardware.storage.solid_state_known) {
        out << kNotMeasured;
    } else {
        out << boolean_word(hardware.storage.solid_state, "solid state", "rotational");
    }
    out << "\n";

    out << "\nVirtualization:\n";
    out << "  CPU: " << boolean_word(hardware.virtualization.cpu_supported, "detected",
                                    "not detected")
        << "\n";
    out << "  WHPX: " << boolean_word(hardware.virtualization.whpx_available, "available",
                                      "not available")
        << "\n";
    out << "  Hypervisor present: "
        << boolean_word(hardware.virtualization.hypervisor_present, "yes", "no") << "\n";
    out << "  Detail: " << text_or_unknown(hardware.virtualization.detail) << "\n";

    if (!report.facts.empty()) {
        out << "\nFacts:\n";
        for (const auto& fact : report.facts) {
            out << "  "
                << (fact.name.empty() ? std::string(kNotMeasured)
                                      : plain_text(fact.name, 64))
                << ": "
                << (fact.value.empty() ? std::string(kNotMeasured)
                                       : plain_text(fact.value, 512))
                << "\n";
        }
    }

    return out.str();
}

std::string diagnostics_to_json(const DiagnosticsReport& report) {
    try {
        const auto& hardware = report.hardware;

        nlohmann::json cpu;
        cpu["vendor"] = plain_text(hardware.cpu.vendor, 128);
        cpu["model"] = plain_text(hardware.cpu.model, 256);
        cpu["physical_cores"] = hardware.cpu.physical_cores;
        cpu["logical_cores"] = hardware.cpu.logical_cores;
        cpu["virtualization_firmware_enabled"] =
            hardware.cpu.virtualization_firmware_enabled;
        cpu["nested_paging_supported"] = hardware.cpu.nested_paging_supported;

        nlohmann::json memory;
        memory["total_bytes"] = hardware.memory.total_bytes;
        memory["available_bytes"] = hardware.memory.available_bytes;

        nlohmann::json gpu;
        gpu["vendor"] = to_string(hardware.gpu.vendor);
        gpu["name"] = plain_text(hardware.gpu.name, 256);
        gpu["driver_version"] = plain_text(hardware.gpu.driver_version, 128);
        gpu["d3d11_supported"] = hardware.gpu.d3d11_supported;
        gpu["vulkan_supported"] = hardware.gpu.vulkan_supported;

        nlohmann::json os;
        os["name"] = plain_text(hardware.os.name, 128);
        os["major_version"] = hardware.os.major_version;
        os["build_number"] = hardware.os.build_number;
        os["is_64_bit"] = hardware.os.is_64_bit;

        nlohmann::json storage;
        storage["free_bytes"] = hardware.storage.free_bytes;
        storage["solid_state_known"] = hardware.storage.solid_state_known;
        storage["solid_state"] = hardware.storage.solid_state;

        nlohmann::json virtualization;
        virtualization["cpu_supported"] = hardware.virtualization.cpu_supported;
        virtualization["whpx_available"] = hardware.virtualization.whpx_available;
        virtualization["hypervisor_present"] =
            hardware.virtualization.hypervisor_present;
        virtualization["detail"] = plain_text(hardware.virtualization.detail, 512);

        nlohmann::json facts = nlohmann::json::object();
        for (const auto& fact : report.facts) {
            const auto name = plain_text(fact.name, 64);
            if (!name.empty()) {
                facts[name] = plain_text(fact.value, 512);
            }
        }

        std::vector<std::string> unmeasured;
        if (hardware.cpu.vendor.empty()) {
            unmeasured.push_back("cpu.vendor");
        }
        if (hardware.cpu.model.empty()) {
            unmeasured.push_back("cpu.model");
        }
        if (hardware.cpu.physical_cores == 0) {
            unmeasured.push_back("cpu.physical_cores");
        }
        if (hardware.cpu.logical_cores == 0) {
            unmeasured.push_back("cpu.logical_cores");
        }
        if (hardware.memory.total_bytes == 0) {
            unmeasured.push_back("memory.total_bytes");
        }
        if (hardware.memory.available_bytes == 0) {
            unmeasured.push_back("memory.available_bytes");
        }
        if (hardware.gpu.name.empty()) {
            unmeasured.push_back("gpu.name");
        }
        if (hardware.gpu.driver_version.empty()) {
            unmeasured.push_back("gpu.driver_version");
        }
        if (hardware.os.name.empty()) {
            unmeasured.push_back("os.name");
        }
        if (hardware.os.build_number == 0) {
            unmeasured.push_back("os.build_number");
        }
        if (hardware.storage.free_bytes == 0) {
            unmeasured.push_back("storage.free_bytes");
        }
        if (hardware.virtualization.detail.empty()) {
            unmeasured.push_back("virtualization.detail");
        }

        nlohmann::json root;
        root["schema"] = "veldroid.diagnostics.v1";
        root["product"] = plain_text(report.product_name, 64);
        root["version"] = plain_text(report.product_version, 32);
        root["generated_at_ms"] = report.generated_at_ms;
        root["instance_id"] = plain_text(report.instance_id, 48);
        root["hardware_backend"] = plain_text(report.hardware_backend, 64);
        root["unmeasured_fields"] = unmeasured;
        root["hardware"] = {{"cpu", cpu},
                            {"memory", memory},
                            {"gpu", gpu},
                            {"os", os},
                            {"storage", storage},
                            {"virtualization", virtualization}};
        root["facts"] = facts;
        return root.dump();
    } catch (const nlohmann::json::exception&) {
        return R"({"schema":"veldroid.diagnostics.v1","error":"report could not be serialised"})";
    }
}

SupportBundlePlan plan_support_bundle(const DiagnosticsReport& report,
                                      std::filesystem::path destination,
                                      std::vector<SupportBundleFile> files,
                                      SupportBundlePolicy policy,
                                      std::string& error) {
    error.clear();
    SupportBundlePlan plan;
    plan.report = report;
    plan.policy = policy;

    if (destination.empty()) {
        error = "a support bundle destination directory is required";
        return plan;
    }
    if (policy.max_total_bytes == 0) {
        error = "support bundle size cap must be greater than zero";
        return plan;
    }
    if (files.size() > policy.max_files) {
        error = "too many files for a support bundle: " + std::to_string(files.size()) +
                " (limit " + std::to_string(policy.max_files) + ")";
        return plan;
    }

    std::uintmax_t total = 0;
    std::vector<std::string> names;
    for (const auto& file : files) {
        if (file.source.empty()) {
            error = "a support bundle file has no source path";
            return plan;
        }
        if (!safe_bundle_name(file.name)) {
            error = "unsafe support bundle file name: '" + file.name + "'";
            return plan;
        }
        std::string lowered = file.name;
        std::transform(lowered.begin(), lowered.end(), lowered.begin(),
                       [](unsigned char character) {
                           return static_cast<char>(std::tolower(character));
                       });
        if (lowered == "diagnostics.txt" || lowered == "diagnostics.json") {
            error = "support bundle file name is reserved: '" + file.name + "'";
            return plan;
        }
        if (std::find(names.begin(), names.end(), file.name) != names.end()) {
            error = "duplicate support bundle file name: '" + file.name + "'";
            return plan;
        }
        names.push_back(file.name);

        std::error_code ec;
        if (!fs::is_regular_file(file.source, ec) || ec) {
            error = "support bundle source is not a regular file: " +
                    file.source.string();
            return plan;
        }
        const auto size = fs::file_size(file.source, ec);
        if (ec) {
            error = "could not read the size of " + file.source.string() + ": " +
                    ec.message();
            return plan;
        }
        if (size > policy.max_total_bytes - total) {
            error = "support bundle exceeds its size cap of " +
                    format_bytes(policy.max_total_bytes);
            return plan;
        }
        total += size;
    }

    plan.destination = std::move(destination);
    plan.files = std::move(files);
    plan.total_bytes = total;
    return plan;
}

std::string describe_support_bundle(const SupportBundlePlan& plan) {
    std::ostringstream out;
    out << "VelDroid support bundle preview\n\n";
    out << "Destination: "
        << (plan.destination.empty() ? std::string(kNotMeasured)
                                     : plan.destination.string())
        << "\n";
    out << "Total copied bytes: " << format_bytes(plan.total_bytes) << "\n\n";

    out << "Files written:\n";
    out << "  diagnostics.txt\n";
    out << "  diagnostics.json\n";

    out << "\nFiles copied (" << plan.files.size() << "):\n";
    if (plan.files.empty()) {
        out << "  none\n";
    } else {
        for (const auto& file : plan.files) {
            out << "  " << file.name << "  <-  " << file.source.string() << "\n";
        }
    }

    out << "\nNever included:\n";
    out << "  - guest Android storage, applications or application data\n";
    out << "  - shared-folder contents, clipboard contents, keystrokes or arbitrary "
           "file contents\n";
    out << "  - credentials, tokens, account identifiers or network captures\n";
    out << "  - any file that is not listed above\n";

    out << "\nThe destination must be empty. Show this list to the user and obtain "
           "explicit consent before exporting.\n";
    return out.str();
}

bool export_support_bundle(const SupportBundlePlan& plan,
                           bool paths_acknowledged,
                           std::string& error) {
    if (!paths_acknowledged) {
        error = "support.consent_required: the user has not acknowledged the list of "
                "included paths";
        return false;
    }

    // Re-validate because a plan is plain data and source files can change
    // between planning and writing.
    std::string validation_error;
    const auto checked = plan_support_bundle(plan.report, plan.destination, plan.files,
                                             plan.policy, validation_error);
    if (!validation_error.empty()) {
        error = validation_error;
        return false;
    }

    std::error_code ec;
    const bool existed = fs::exists(checked.destination, ec);
    if (ec) {
        error = "could not inspect the destination: " + ec.message();
        return false;
    }

    bool created = false;
    if (existed) {
        if (!fs::is_directory(checked.destination, ec) || ec) {
            error = "the support bundle destination is not a directory: " +
                    checked.destination.string();
            return false;
        }
        if (!fs::is_empty(checked.destination, ec) || ec) {
            error = "the support bundle destination is not empty: " +
                    checked.destination.string();
            return false;
        }
    } else {
        if (!fs::create_directories(checked.destination, ec) || ec) {
            error = "could not create the support bundle directory: " + ec.message();
            return false;
        }
        created = true;
    }

    std::vector<fs::path> written;
    auto cleanup = [&]() {
        std::error_code ignored;
        for (const auto& file : written) {
            fs::remove(file, ignored);
        }
        if (created) {
            fs::remove(checked.destination, ignored);
        }
    };

    const auto text_path = checked.destination / "diagnostics.txt";
    if (!write_file(text_path, diagnostics_to_text(checked.report), error)) {
        cleanup();
        return false;
    }
    written.push_back(text_path);

    const auto json_path = checked.destination / "diagnostics.json";
    if (!write_file(json_path, diagnostics_to_json(checked.report), error)) {
        cleanup();
        return false;
    }
    written.push_back(json_path);

    for (const auto& file : checked.files) {
        const auto target = checked.destination / file.name;
        fs::copy_file(file.source, target, fs::copy_options::none, ec);
        if (ec) {
            error = "could not copy " + file.source.string() + ": " + ec.message();
            cleanup();
            return false;
        }
        written.push_back(target);
    }

    return true;
}

} // namespace veldroid::core
