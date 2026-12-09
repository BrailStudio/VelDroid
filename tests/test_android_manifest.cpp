#include "support/axml_builder.hpp"

#include "veldroid/packages/android_manifest.hpp"

#include <gtest/gtest.h>

#include <cstdint>
#include <span>
#include <string>
#include <vector>

namespace packages = veldroid::packages;
using packages::ManifestParseResult;
using veldroid::test::AxmlElement;
using veldroid::test::AxmlOptions;
using veldroid::test::build_axml;
using veldroid::test::int_attribute;
using veldroid::test::reference_attribute;
using veldroid::test::string_attribute;

namespace {

constexpr const char* kAndroid = "http://schemas.android.com/apk/res/android";

ManifestParseResult parse(const std::vector<std::uint8_t>& bytes) {
    return packages::parse_android_manifest(std::span<const std::uint8_t>(bytes));
}

AxmlElement uses_sdk(int min_sdk, int target_sdk) {
    AxmlElement element;
    element.name = "uses-sdk";
    element.attributes = {
        int_attribute(kAndroid, "minSdkVersion", min_sdk, packages::kAndroidAttrMinSdkVersion),
        int_attribute(kAndroid, "targetSdkVersion", target_sdk,
                      packages::kAndroidAttrTargetSdkVersion),
    };
    return element;
}

AxmlElement basic_manifest() {
    AxmlElement manifest;
    manifest.name = "manifest";
    manifest.attributes = {
        string_attribute("", "package", "com.example.game"),
        int_attribute(kAndroid, "versionCode", 42, packages::kAndroidAttrVersionCode),
        string_attribute(kAndroid, "versionName", "1.2.3",
                         packages::kAndroidAttrVersionName),
    };
    manifest.children.push_back(uses_sdk(24, 35));
    return manifest;
}

bool has_warning(const ManifestParseResult& result, const std::string& fragment) {
    for (const auto& warning : result.warnings) {
        if (warning.find(fragment) != std::string::npos) {
            return true;
        }
    }
    return false;
}

} // namespace

TEST(AndroidManifest, ParsesPackageVersionAndSdkLevels) {
    const auto result = parse(build_axml(basic_manifest()));

    ASSERT_TRUE(result.ok) << result.error;
    EXPECT_EQ(result.manifest.package_name, "com.example.game");
    ASSERT_TRUE(result.manifest.version_code.has_value());
    EXPECT_EQ(*result.manifest.version_code, 42);
    EXPECT_EQ(result.manifest.version_name, "1.2.3");
    ASSERT_TRUE(result.manifest.min_sdk.api_level.has_value());
    EXPECT_EQ(*result.manifest.min_sdk.api_level, 24);
    ASSERT_TRUE(result.manifest.target_sdk.api_level.has_value());
    EXPECT_EQ(*result.manifest.target_sdk.api_level, 35);
    EXPECT_TRUE(result.manifest.min_sdk.codename.empty());
    EXPECT_TRUE(result.manifest.split.empty());
    EXPECT_TRUE(result.warnings.empty());
}

TEST(AndroidManifest, ParsesSplitName) {
    AxmlElement manifest = basic_manifest();
    manifest.attributes.push_back(string_attribute("", "split", "config.arm64_v8a"));
    const auto result = parse(build_axml(manifest));

    ASSERT_TRUE(result.ok) << result.error;
    EXPECT_EQ(result.manifest.split, "config.arm64_v8a");
}

TEST(AndroidManifest, WithoutUsesSdkLeavesSdkLevelsEmpty) {
    AxmlElement manifest = basic_manifest();
    manifest.children.clear();
    const auto result = parse(build_axml(manifest));

    ASSERT_TRUE(result.ok) << result.error;
    EXPECT_TRUE(result.manifest.min_sdk.empty());
    EXPECT_TRUE(result.manifest.target_sdk.empty());
}

TEST(AndroidManifest, ReadsALiteralApplicationLabel) {
    AxmlElement manifest = basic_manifest();
    AxmlElement application;
    application.name = "application";
    application.attributes = {
        string_attribute(kAndroid, "label", "Example Game", packages::kAndroidAttrLabel)};
    manifest.children.push_back(application);

    const auto result = parse(build_axml(manifest));

    ASSERT_TRUE(result.ok) << result.error;
    EXPECT_EQ(result.manifest.label, "Example Game");
    EXPECT_TRUE(result.warnings.empty());
}

TEST(AndroidManifest, RecordsAnApplicationLabelReference) {
    AxmlElement manifest = basic_manifest();
    AxmlElement application;
    application.name = "application";
    application.attributes = {
        reference_attribute(kAndroid, "label", 0x7F0E0000U, packages::kAndroidAttrLabel)};
    manifest.children.push_back(application);

    const auto result = parse(build_axml(manifest));

    ASSERT_TRUE(result.ok) << result.error;
    EXPECT_TRUE(result.manifest.label.empty());
    ASSERT_TRUE(result.manifest.label_resource_id.has_value());
    EXPECT_EQ(*result.manifest.label_resource_id, 0x7F0E0000U);
    EXPECT_TRUE(result.warnings.empty());
}

TEST(AndroidManifest, RecordsAVersionNameReference) {
    AxmlElement manifest;
    manifest.name = "manifest";
    manifest.attributes = {
        string_attribute("", "package", "com.example.game"),
        reference_attribute(kAndroid, "versionName", 0x7F0F0000U,
                            packages::kAndroidAttrVersionName),
    };
    manifest.children.push_back(uses_sdk(24, 35));

    const auto result = parse(build_axml(manifest));

    ASSERT_TRUE(result.ok) << result.error;
    EXPECT_TRUE(result.manifest.version_name.empty());
    ASSERT_TRUE(result.manifest.version_name_resource_id.has_value());
    EXPECT_EQ(*result.manifest.version_name_resource_id, 0x7F0F0000U);
    EXPECT_TRUE(result.warnings.empty());
}

TEST(AndroidManifest, IgnoresALabelInTheWrongNamespace) {
    AxmlElement manifest = basic_manifest();
    AxmlElement application;
    application.name = "application";
    application.attributes = {string_attribute("", "label", "Not Android")};
    manifest.children.push_back(application);

    const auto result = parse(build_axml(manifest));

    ASSERT_TRUE(result.ok) << result.error;
    EXPECT_TRUE(result.manifest.label.empty());
}

TEST(AndroidManifest, KeepsSdkCodenameWhenTheValueIsAString) {
    AxmlElement manifest = basic_manifest();
    manifest.children.clear();
    AxmlElement sdk;
    sdk.name = "uses-sdk";
    sdk.attributes = {string_attribute(kAndroid, "minSdkVersion", "VanillaIceCream",
                                       packages::kAndroidAttrMinSdkVersion)};
    manifest.children.push_back(sdk);

    const auto result = parse(build_axml(manifest));

    ASSERT_TRUE(result.ok) << result.error;
    EXPECT_FALSE(result.manifest.min_sdk.api_level.has_value());
    EXPECT_EQ(result.manifest.min_sdk.codename, "VanillaIceCream");
}

TEST(AndroidManifest, HandlesUtf16StringPools) {
    AxmlOptions options;
    options.utf8_pool = false;
    const auto result = parse(build_axml(basic_manifest(), options));

    ASSERT_TRUE(result.ok) << result.error;
    EXPECT_EQ(result.manifest.package_name, "com.example.game");
    EXPECT_EQ(result.manifest.version_name, "1.2.3");
    ASSERT_TRUE(result.manifest.version_code.has_value());
    EXPECT_EQ(*result.manifest.version_code, 42);
}

TEST(AndroidManifest, DecodesNonAsciiText) {
    AxmlElement manifest = basic_manifest();
    manifest.attributes[2] =
        string_attribute(kAndroid, "versionName", "Caf\xC3\xA9",
                         packages::kAndroidAttrVersionName);

    AxmlOptions options;
    options.utf8_pool = false;
    const auto result = parse(build_axml(manifest, options));

    ASSERT_TRUE(result.ok) << result.error;
    EXPECT_EQ(result.manifest.version_name, "Caf\xC3\xA9");
}

TEST(AndroidManifest, FallsBackToResourceIdsWhenAttributeNamesAreEmpty) {
    AxmlElement manifest = basic_manifest();
    manifest.attributes[1] =
        int_attribute(kAndroid, "", 77, packages::kAndroidAttrVersionCode);
    const auto result = parse(build_axml(manifest));

    ASSERT_TRUE(result.ok) << result.error;
    ASSERT_TRUE(result.manifest.version_code.has_value());
    EXPECT_EQ(*result.manifest.version_code, 77);
}

TEST(AndroidManifest, IgnoresAndroidNamesInTheWrongNamespace) {
    AxmlElement manifest = basic_manifest();
    manifest.attributes[1] = int_attribute("http://example.com/other", "versionCode", 9);
    const auto result = parse(build_axml(manifest));

    ASSERT_TRUE(result.ok) << result.error;
    EXPECT_FALSE(result.manifest.version_code.has_value());
}

TEST(AndroidManifest, RejectsAMissingPackageName) {
    AxmlElement manifest;
    manifest.name = "manifest";
    manifest.attributes = {
        int_attribute(kAndroid, "versionCode", 1, packages::kAndroidAttrVersionCode)};
    const auto result = parse(build_axml(manifest));

    EXPECT_FALSE(result.ok);
    EXPECT_NE(result.error.find("package name"), std::string::npos);
}

TEST(AndroidManifest, RejectsInvalidPackageCharacters) {
    AxmlElement manifest = basic_manifest();
    manifest.attributes[0] = string_attribute("", "package", "bad name");
    const auto result = parse(build_axml(manifest));

    EXPECT_FALSE(result.ok);
    EXPECT_NE(result.error.find("unsupported characters"), std::string::npos);
}

TEST(AndroidManifest, RejectsANonManifestRoot) {
    AxmlElement root;
    root.name = "application";
    root.attributes = {string_attribute("", "package", "com.example.game")};
    const auto result = parse(build_axml(root));

    EXPECT_FALSE(result.ok);
    EXPECT_NE(result.error.find("root element"), std::string::npos);
}

TEST(AndroidManifest, RejectsNonBinaryXml) {
    const std::vector<std::uint8_t> bytes = {0x34U, 0x12U, 0x08U, 0x00U,
                                             0x08U, 0x00U, 0x00U, 0x00U};
    const auto result = parse(bytes);

    EXPECT_FALSE(result.ok);
    EXPECT_NE(result.error.find("not Android binary XML"), std::string::npos);
}

TEST(AndroidManifest, WarnsAboutRepeatedUsesSdkElements) {
    AxmlElement manifest = basic_manifest();
    manifest.children.push_back(uses_sdk(26, 35));
    const auto result = parse(build_axml(manifest));

    ASSERT_TRUE(result.ok) << result.error;
    EXPECT_TRUE(has_warning(result, "More than one uses-sdk"));
    ASSERT_TRUE(result.manifest.min_sdk.api_level.has_value());
    EXPECT_EQ(*result.manifest.min_sdk.api_level, 26);
}

TEST(AndroidManifest, RejectsTruncatedDocuments) {
    auto bytes = build_axml(basic_manifest());
    bytes.resize(bytes.size() / 2);
    const auto result = parse(bytes);

    EXPECT_FALSE(result.ok);
}

TEST(AndroidManifest, RejectsOutOfRangeStringIndices) {
    AxmlElement manifest = basic_manifest();
    auto attribute = string_attribute("", "split", "unused");
    attribute.explicit_string_index = true;
    attribute.string_index = 9999;
    manifest.attributes.push_back(attribute);

    const auto result = parse(build_axml(manifest));

    EXPECT_FALSE(result.ok);
    EXPECT_NE(result.error.find("string index"), std::string::npos);
}
