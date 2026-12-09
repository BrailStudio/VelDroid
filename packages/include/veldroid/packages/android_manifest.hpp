#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace veldroid::packages {

inline constexpr std::string_view kAndroidNamespace =
    "http://schemas.android.com/apk/res/android";

// android.R.attr resource IDs. Some obfuscated manifests leave attribute names
// empty, so the parser also resolves attributes by these IDs.
inline constexpr std::uint32_t kAndroidAttrVersionCode = 0x0101021BU;
inline constexpr std::uint32_t kAndroidAttrVersionName = 0x0101021CU;
inline constexpr std::uint32_t kAndroidAttrMinSdkVersion = 0x0101020CU;
inline constexpr std::uint32_t kAndroidAttrTargetSdkVersion = 0x01010270U;
/// `android:label` on `<application>`. A literal string is recorded in
/// `ManifestInfo::label`; a `@string/...` reference is recorded as an id that
/// `resolve_string_resource()` can look up in `resources.arsc`.
inline constexpr std::uint32_t kAndroidAttrLabel = 0x01010001U;

/// A numeric API level or a preview codename. Exactly one is normally set.
struct SdkVersion {
    std::optional<std::int32_t> api_level;
    std::string codename;

    [[nodiscard]] bool empty() const {
        return !api_level.has_value() && codename.empty();
    }
};

/// Metadata read from AndroidManifest.xml. Free text is kept as declared;
/// resource references are recorded as resource IDs for a later lookup.
struct ManifestInfo {
    std::string package_name;
    std::optional<std::int32_t> version_code;
    std::string version_name;
    /// Literal `<application android:label>`. Empty when the label is absent or
    /// is a resource reference.
    std::string label;
    /// Set when the label is a resource reference such as `@string/app_name`.
    std::optional<std::uint32_t> label_resource_id;
    /// Set when `android:versionName` is a resource reference.
    std::optional<std::uint32_t> version_name_resource_id;
    SdkVersion min_sdk;
    SdkVersion target_sdk;
    /// Empty for a base APK; the split name for a split APK.
    std::string split;
};

struct ManifestParseResult {
    bool ok = false;
    std::string error;
    ManifestInfo manifest;
    std::vector<std::string> warnings;
};

/// Parses an Android binary XML document, keeping only the manifest metadata
/// VelDroid needs. The input is treated as untrusted: chunk sizes, string
/// indices and counts are bounds checked, and malformed input is rejected
/// rather than partially trusted.
///
/// Requires the root element to be `<manifest>` and a non-empty `package`.
/// `minSdkVersion` / `targetSdkVersion` come from `<uses-sdk>`, and a literal
/// `<application android:label>` is kept as the display label. Resource
/// references (for example `@string/versionName`) are recorded as resource IDs
/// in `ManifestInfo`; the caller can resolve them from `resources.arsc` with
/// `resolve_string_resource()`.
[[nodiscard]] ManifestParseResult
parse_android_manifest(std::span<const std::uint8_t> bytes);

} // namespace veldroid::packages
