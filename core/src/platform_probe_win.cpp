#include "veldroid/core/hardware_probe.hpp"

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <initializer_list>
#include <string>
#include <utility>
#include <vector>

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

namespace veldroid::core {

namespace {

std::string narrow(const wchar_t* text) {
    if (text == nullptr || *text == L'\0') {
        return {};
    }
    const int size = WideCharToMultiByte(CP_UTF8, 0, text, -1, nullptr, 0, nullptr, nullptr);
    if (size <= 1) {
        return {};
    }
    std::string out(static_cast<std::size_t>(size - 1), '\0');
    WideCharToMultiByte(CP_UTF8, 0, text, -1, out.data(), size, nullptr, nullptr);
    return out;
}

std::string read_registry_string(HKEY root, const wchar_t* subkey, const wchar_t* value) {
    HKEY key = nullptr;
    if (RegOpenKeyExW(root, subkey, 0, KEY_READ | KEY_WOW64_64KEY, &key) != ERROR_SUCCESS) {
        return {};
    }

    std::string result;
    DWORD type = 0;
    DWORD bytes = 0;
    if (RegQueryValueExW(key, value, nullptr, &type, nullptr, &bytes) == ERROR_SUCCESS &&
        type == REG_SZ && bytes > 0) {
        std::wstring buffer(bytes / sizeof(wchar_t) + 1, L'\0');
        if (RegQueryValueExW(key, value, nullptr, &type, reinterpret_cast<LPBYTE>(buffer.data()), &bytes) ==
            ERROR_SUCCESS) {
            buffer.resize(bytes / sizeof(wchar_t));
            while (!buffer.empty() && buffer.back() == L'\0') {
                buffer.pop_back();
            }
            result = narrow(buffer.c_str());
        }
    }

    RegCloseKey(key);
    return result;
}

std::uint32_t read_registry_dword(HKEY root, const wchar_t* subkey, const wchar_t* value) {
    HKEY key = nullptr;
    if (RegOpenKeyExW(root, subkey, 0, KEY_READ | KEY_WOW64_64KEY, &key) != ERROR_SUCCESS) {
        return 0;
    }
    DWORD type = 0;
    DWORD data = 0;
    DWORD bytes = sizeof(data);
    const bool ok = RegQueryValueExW(key, value, nullptr, &type, reinterpret_cast<LPBYTE>(&data), &bytes) ==
                        ERROR_SUCCESS &&
                    type == REG_DWORD;
    RegCloseKey(key);
    return ok ? data : 0;
}

std::string lowercase(std::string value) {
    std::transform(value.begin(), value.end(), value.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return value;
}

bool contains_any(const std::string& haystack, std::initializer_list<const char*> needles) {
    for (const char* needle : needles) {
        if (haystack.find(needle) != std::string::npos) {
            return true;
        }
    }
    return false;
}

GpuVendor detect_vendor(const std::string& name) {
    const std::string lower = lowercase(name);
    if (contains_any(lower, {"nvidia", "geforce", "quadro", "rtx"})) {
        return GpuVendor::Nvidia;
    }
    if (contains_any(lower, {"amd", "radeon", "firepro"})) {
        return GpuVendor::Amd;
    }
    if (contains_any(lower, {"intel", "arc", "iris", "uhd graphics", "hd graphics"})) {
        return GpuVendor::Intel;
    }
    if (contains_any(lower, {"qualcomm", "adreno"})) {
        return GpuVendor::Qualcomm;
    }
    if (contains_any(lower, {"microsoft", "basic render"})) {
        return GpuVendor::Microsoft;
    }
    return name.empty() ? GpuVendor::Unknown : GpuVendor::Other;
}

void fill_cpu(CpuInfo& cpu) {
    constexpr const wchar_t* kCpuKey = L"HARDWARE\\DESCRIPTION\\System\\CentralProcessor\\0";
    cpu.model = read_registry_string(HKEY_LOCAL_MACHINE, kCpuKey, L"ProcessorNameString");
    cpu.vendor = read_registry_string(HKEY_LOCAL_MACHINE, kCpuKey, L"VendorIdentifier");

    SYSTEM_INFO system_info{};
    GetNativeSystemInfo(&system_info);
    cpu.logical_cores = system_info.dwNumberOfProcessors;

    DWORD length = 0;
    GetLogicalProcessorInformationEx(RelationProcessorCore, nullptr, &length);
    if (length > 0) {
        std::vector<BYTE> buffer(length);
        if (GetLogicalProcessorInformationEx(
                RelationProcessorCore,
                reinterpret_cast<PSYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX>(buffer.data()), &length)) {
            std::uint32_t cores = 0;
            DWORD offset = 0;
            while (offset < length) {
                const auto* entry =
                    reinterpret_cast<const SYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX*>(buffer.data() + offset);
                if (entry->Size == 0) {
                    break;
                }
                ++cores;
                offset += entry->Size;
            }
            cpu.physical_cores = cores;
        }
    }
    if (cpu.physical_cores == 0) {
        cpu.physical_cores = cpu.logical_cores;
    }

    cpu.virtualization_firmware_enabled = IsProcessorFeaturePresent(PF_VIRT_FIRMWARE_ENABLED) != FALSE;
#ifdef PF_SECOND_LEVEL_ADDRESS_TRANSLATION
    cpu.nested_paging_supported =
        IsProcessorFeaturePresent(PF_SECOND_LEVEL_ADDRESS_TRANSLATION) != FALSE;
#endif
}

void fill_memory(MemoryInfo& memory) {
    MEMORYSTATUSEX status{};
    status.dwLength = sizeof(status);
    if (GlobalMemoryStatusEx(&status)) {
        memory.total_bytes = status.ullTotalPhys;
        memory.available_bytes = status.ullAvailPhys;
    }
}

void fill_gpu(GpuInfo& gpu) {
    DISPLAY_DEVICEW device{};
    device.cb = sizeof(device);

    for (DWORD index = 0; EnumDisplayDevicesW(nullptr, index, &device, 0); ++index) {
        const bool attached = (device.StateFlags & DISPLAY_DEVICE_ATTACHED_TO_DESKTOP) != 0;
        if (attached) {
            const std::string name = narrow(device.DeviceString);
            if (!name.empty()) {
                gpu.name = name;
                gpu.vendor = detect_vendor(name);
                break;
            }
        }
        device = DISPLAY_DEVICEW{};
        device.cb = sizeof(device);
    }

    if (gpu.vendor == GpuVendor::Unknown) {
        gpu.vendor = detect_vendor(gpu.name);
    }
    // d3d11_supported and vulkan_supported stay false until a real capability
    // probe exists. Reporting a guessed GPU capability would violate the
    // product's honesty requirement.
}

void fill_os(OsInfo& os) {
    constexpr const wchar_t* kVersionKey = L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion";
    os.name = read_registry_string(HKEY_LOCAL_MACHINE, kVersionKey, L"ProductName");

    const std::string build = read_registry_string(HKEY_LOCAL_MACHINE, kVersionKey, L"CurrentBuildNumber");
    if (!build.empty()) {
        try {
            os.build_number = static_cast<std::uint32_t>(std::stoul(build));
        } catch (...) {
            os.build_number = 0;
        }
    }
    if (os.build_number >= 22000) {
        os.major_version = 11;
    } else if (os.build_number >= 10240) {
        os.major_version = 10;
    }

    SYSTEM_INFO system_info{};
    GetNativeSystemInfo(&system_info);
    os.is_64_bit = system_info.wProcessorArchitecture == PROCESSOR_ARCHITECTURE_AMD64 ||
                   system_info.wProcessorArchitecture == PROCESSOR_ARCHITECTURE_ARM64;
}

void fill_storage(StorageInfo& storage) {
    ULARGE_INTEGER free_to_caller{};
    ULARGE_INTEGER total{};
    ULARGE_INTEGER total_free{};
    if (GetDiskFreeSpaceExW(L"C:\\", &free_to_caller, &total, &total_free)) {
        storage.free_bytes = free_to_caller.QuadPart;
    }
    storage.solid_state_known = false;
    storage.solid_state = false;
}

bool detect_whpx() {
    HMODULE module = LoadLibraryExW(L"WinHvPlatform.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (module == nullptr) {
        return false;
    }

    using WHvGetCapabilityFn = HRESULT(WINAPI*)(UINT32, void*, UINT32, UINT32*);
    const auto get_capability =
        reinterpret_cast<WHvGetCapabilityFn>(GetProcAddress(module, "WHvGetCapability"));

    bool available = false;
    if (get_capability != nullptr) {
        struct HypervisorPresentCapability {
            BOOL present;
        };
        HypervisorPresentCapability capability{};
        UINT32 written = 0;
        // WHvCapabilityCodeHypervisorPresent == 0
        const HRESULT result =
            get_capability(0, &capability, sizeof(capability), &written);
        available = SUCCEEDED(result) && capability.present != FALSE;
    }

    FreeLibrary(module);
    return available;
}

class WindowsHardwareProbe final : public IHardwareProbe {
public:
    HardwareInfo probe() const override {
        HardwareInfo info;
        fill_cpu(info.cpu);
        fill_memory(info.memory);
        fill_gpu(info.gpu);
        fill_os(info.os);
        fill_storage(info.storage);

        info.virtualization.cpu_supported = info.cpu.virtualization_firmware_enabled;
        info.virtualization.whpx_available = detect_whpx();
        info.virtualization.hypervisor_present = info.virtualization.whpx_available;

        std::string detail;
        if (!info.cpu.virtualization_firmware_enabled) {
            detail = "CPU virtualization is disabled in firmware (BIOS/UEFI) or unsupported. "
                     "Enable Intel VT-x / AMD-V in firmware settings.";
        } else if (!info.virtualization.whpx_available) {
            detail = "Windows Hypervisor Platform is not enabled or not usable. VelDroid will not "
                     "change Windows security settings automatically; enable the optional Windows "
                     "feature manually if you want hardware acceleration.";
        } else {
            detail = "WHPX is available for CPU acceleration. Graphics acceleration is independent "
                     "of WHPX and is reported separately.";
        }
        if (info.os.build_number != 0 && info.os.build_number < 19041) {
            detail += " This Windows build predates the supported 2004 baseline (build 19041).";
        }
        info.virtualization.detail = std::move(detail);

        return info;
    }

    std::string backend_name() const override {
        return "windows-win32";
    }
};

} // namespace

std::unique_ptr<IHardwareProbe> make_platform_hardware_probe() {
    return std::make_unique<WindowsHardwareProbe>();
}

} // namespace veldroid::core
