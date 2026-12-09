#include "support/arsc_builder.hpp"
#include "support/axml_builder.hpp"
#include "support/zip_builder.hpp"

#include "veldroid/packages/apk_inspector.hpp"

#include <gtest/gtest.h>

#include <cstdint>
#include <initializer_list>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace packages = veldroid::packages;
using packages::ApkAbi;
using packages::ApkInspection;
using packages::ApkVerdict;
using veldroid::test::ArscEntry;
using veldroid::test::ArscTypeChunk;
using veldroid::test::AxmlElement;
using veldroid::test::TemporaryFile;
using veldroid::test::ZipFixtureEntry;
using veldroid::test::build_arsc;
using veldroid::test::build_axml;
using veldroid::test::build_zip;
using veldroid::test::int_attribute;
using veldroid::test::reference_attribute;
using veldroid::test::string_attribute;

namespace {

constexpr const char* kAndroid = "http://schemas.android.com/apk/res/android";

AxmlElement manifest_element(std::string package_name, int version_code,
                             std::string version_name, int min_sdk, int target_sdk) {
    AxmlElement manifest;
    manifest.name = "manifest";
    manifest.attributes = {
        string_attribute("", "package", std::move(package_name)),
        int_attribute(kAndroid, "versionCode", version_code, packages::kAndroidAttrVersionCode),
        string_attribute(kAndroid, "versionName", std::move(version_name),
                         packages::kAndroidAttrVersionName),
    };

    AxmlElement sdk;
    sdk.name = "uses-sdk";
    sdk.attributes = {
        int_attribute(kAndroid, "minSdkVersion", min_sdk, packages::kAndroidAttrMinSdkVersion),
        int_attribute(kAndroid, "targetSdkVersion", target_sdk,
                      packages::kAndroidAttrTargetSdkVersion),
    };
    manifest.children.push_back(std::move(sdk));
    return manifest;
}

std::vector<std::string> apk_entries(std::initializer_list<std::string> extra = {}) {
    std::vector<std::string> names = {"AndroidManifest.xml", "classes.dex"};
    names.insert(names.end(), extra.begin(), extra.end());
    return names;
}

bool has_warning(const ApkInspection& inspection, std::string_view fragment) {
    for (const auto& warning : inspection.warnings) {
        if (warning.find(fragment) != std::string::npos) {
            return true;
        }
    }
    return false;
}

std::vector<std::uint8_t> resource_table_with_string(std::string value) {
    ArscTypeChunk chunk;
    chunk.default_config = true;
    chunk.entries.push_back(ArscEntry{std::move(value)});
    return build_arsc({chunk});
}

AxmlElement manifest_with_label_reference(std::uint32_t resource_id) {
    AxmlElement manifest = manifest_element("com.example.game", 42, "1.2.3", 24, 35);
    AxmlElement application;
    application.name = "application";
    application.attributes = {
        reference_attribute(kAndroid, "label", resource_id, packages::kAndroidAttrLabel)};
    manifest.children.push_back(std::move(application));
    return manifest;
}

} // namespace

TEST(ApkInspector, PureJavaPackagesAreArchitectureIndependent) {
    const auto inspection = packages::inspect_apk_entries("game.apk", apk_entries());

    ASSERT_TRUE(inspection.ok) << inspection.error;
    EXPECT_EQ(inspection.verdict, ApkVerdict::PureJava);
    EXPECT_FALSE(inspection.has_native_code);
    EXPECT_EQ(inspection.native_library_count, 0U);
    EXPECT_TRUE(inspection.native_abis.empty());
    EXPECT_NE(inspection.explanation.find("architecture independent"), std::string::npos);
}

TEST(ApkInspector, X86_64LibrariesRunNatively) {
    const auto inspection = packages::inspect_apk_entries(
        "game.apk", apk_entries({"lib/x86_64/libgame.so"}));

    ASSERT_TRUE(inspection.ok) << inspection.error;
    EXPECT_EQ(inspection.verdict, ApkVerdict::RunsNatively);
    EXPECT_TRUE(inspection.has_native_code);
    EXPECT_EQ(inspection.native_library_count, 1U);
    ASSERT_EQ(inspection.native_abis.size(), 1U);
    EXPECT_EQ(inspection.native_abis[0], ApkAbi::X86_64);
    EXPECT_NE(inspection.explanation.find("x86_64"), std::string::npos);
}

TEST(ApkInspector, Arm64OnlyPackagesAreReportedAsArmOnly) {
    const auto inspection = packages::inspect_apk_entries(
        "game.apk", apk_entries({"lib/arm64-v8a/libgame.so"}));

    ASSERT_TRUE(inspection.ok) << inspection.error;
    EXPECT_EQ(inspection.verdict, ApkVerdict::ArmOnly);
    ASSERT_EQ(inspection.native_abis.size(), 1U);
    EXPECT_EQ(inspection.native_abis[0], ApkAbi::Arm64V8a);
    EXPECT_NE(inspection.explanation.find("ARM"), std::string::npos);
    EXPECT_NE(inspection.explanation.find("arm64-v8a"), std::string::npos);
    EXPECT_NE(inspection.explanation.find("no ARM translation"), std::string::npos);
}

TEST(ApkInspector, ArmeabiOnlyPackagesAreReportedAsArmOnly) {
    const auto inspection = packages::inspect_apk_entries(
        "game.apk", apk_entries({"lib/armeabi-v7a/libgame.so"}));

    ASSERT_TRUE(inspection.ok) << inspection.error;
    EXPECT_EQ(inspection.verdict, ApkVerdict::ArmOnly);
    EXPECT_NE(inspection.explanation.find("armeabi-v7a"), std::string::npos);
}

TEST(ApkInspector, ThirtyTwoBitX86IsNotAcceptedAsNative) {
    const auto inspection = packages::inspect_apk_entries(
        "game.apk", apk_entries({"lib/x86/libgame.so"}));

    ASSERT_TRUE(inspection.ok) << inspection.error;
    EXPECT_EQ(inspection.verdict, ApkVerdict::UnsupportedAbi);
    EXPECT_NE(inspection.explanation.find("32-bit x86"), std::string::npos);
}

TEST(ApkInspector, PackagesWithSeveralAbisRunWhenX86_64IsPresent) {
    const auto inspection = packages::inspect_apk_entries(
        "game.apk",
        apk_entries({"lib/arm64-v8a/libgame.so", "lib/x86_64/libgame.so"}));

    ASSERT_TRUE(inspection.ok) << inspection.error;
    EXPECT_EQ(inspection.verdict, ApkVerdict::RunsNatively);
    EXPECT_EQ(inspection.native_abis.size(), 2U);
    EXPECT_TRUE(has_warning(inspection, "only the x86_64 ABI"));
    EXPECT_NE(inspection.explanation.find("arm64-v8a"), std::string::npos);
}

TEST(ApkInspector, UnknownAbiDirectoriesAreExplained) {
    const auto inspection = packages::inspect_apk_entries(
        "game.apk", apk_entries({"lib/weird-cpu/libgame.so"}));

    ASSERT_TRUE(inspection.ok) << inspection.error;
    EXPECT_EQ(inspection.verdict, ApkVerdict::UnsupportedAbi);
    EXPECT_NE(inspection.explanation.find("unrecognized"), std::string::npos);
    EXPECT_NE(inspection.explanation.find("weird-cpu"), std::string::npos);
}

TEST(ApkInspector, UnknownDirectoriesAreWarningsWhenX86_64AlsoExists) {
    const auto inspection = packages::inspect_apk_entries(
        "game.apk",
        apk_entries({"lib/weird-cpu/libgame.so", "lib/x86_64/libgame.so"}));

    ASSERT_TRUE(inspection.ok) << inspection.error;
    EXPECT_EQ(inspection.verdict, ApkVerdict::RunsNatively);
    EXPECT_TRUE(has_warning(inspection, "unrecognized ABI directories"));
    EXPECT_TRUE(has_warning(inspection, "weird-cpu"));
}

TEST(ApkInspector, NestedLibraryPathsAreCounted) {
    const auto inspection = packages::inspect_apk_entries(
        "game.apk", apk_entries({"lib/x86_64/vendor/lib/libgame.so"}));

    ASSERT_TRUE(inspection.ok) << inspection.error;
    EXPECT_EQ(inspection.verdict, ApkVerdict::RunsNatively);
    EXPECT_EQ(inspection.native_library_count, 1U);
}

TEST(ApkInspector, NonLibraryFilesUnderLibAreIgnored) {
    const auto inspection = packages::inspect_apk_entries(
        "game.apk", apk_entries({"lib/x86_64/README.txt"}));

    ASSERT_TRUE(inspection.ok) << inspection.error;
    EXPECT_EQ(inspection.verdict, ApkVerdict::PureJava);
    EXPECT_FALSE(inspection.has_native_code);
}

TEST(ApkInspector, MissingManifestIsRejected) {
    const auto inspection =
        packages::inspect_apk_entries("game.apk", {"classes.dex", "lib/x86_64/libgame.so"});

    EXPECT_FALSE(inspection.ok);
    EXPECT_NE(inspection.error.find("AndroidManifest.xml"), std::string::npos);
}

TEST(ApkInspector, EmptyEntryListIsRejected) {
    const auto inspection = packages::inspect_apk_entries("game.apk", {});

    EXPECT_FALSE(inspection.ok);
    EXPECT_NE(inspection.error.find("no entries"), std::string::npos);
}

TEST(ApkInspector, SplitBundleCombinesNativeAbis) {
    const std::vector<std::vector<std::string>> parts = {
        apk_entries(),
        apk_entries({"lib/arm64-v8a/libgame.so"}),
    };
    const auto inspection = packages::inspect_apk_bundle("game.apks", parts);

    ASSERT_TRUE(inspection.ok) << inspection.error;
    EXPECT_TRUE(inspection.is_split);
    EXPECT_EQ(inspection.verdict, ApkVerdict::ArmOnly);
    EXPECT_NE(inspection.explanation.find("2 parts"), std::string::npos);
    EXPECT_EQ(inspection.native_library_count, 1U);
}

TEST(ApkInspector, SplitBundleWithX86_64PartRunsNatively) {
    const std::vector<std::vector<std::string>> parts = {
        apk_entries(),
        apk_entries({"lib/x86_64/libgame.so"}),
    };
    const auto inspection = packages::inspect_apk_bundle("game.apks", parts);

    ASSERT_TRUE(inspection.ok) << inspection.error;
    EXPECT_EQ(inspection.verdict, ApkVerdict::RunsNatively);
}

TEST(ApkInspector, EverySplitPartMustContainAManifest) {
    const std::vector<std::vector<std::string>> parts = {
        apk_entries(),
        {"classes.dex", "lib/x86_64/libgame.so"},
    };
    const auto inspection = packages::inspect_apk_bundle("game.apks", parts);

    EXPECT_FALSE(inspection.ok);
    EXPECT_NE(inspection.error.find("AndroidManifest.xml"), std::string::npos);
}

TEST(ApkInspector, EmptyBundleIsRejected) {
    const auto inspection = packages::inspect_apk_bundle("game.apks", {});

    EXPECT_FALSE(inspection.ok);
    EXPECT_NE(inspection.error.find("base APK"), std::string::npos);
}

TEST(ApkInspector, ReadsARealApkArchive) {
    const TemporaryFile file(
        "veldroid_game_ok.apk",
        build_zip({{"AndroidManifest.xml", 512}, {"lib/x86_64/libgame.so", 2048}}));
    const auto inspection = packages::inspect_apk_file(file.path());

    ASSERT_TRUE(inspection.ok) << inspection.error;
    EXPECT_EQ(inspection.file_name, "veldroid_game_ok.apk");
    EXPECT_EQ(inspection.verdict, ApkVerdict::RunsNatively);
    EXPECT_EQ(inspection.native_library_count, 1U);
}

TEST(ApkInspector, ExplainsMissingManifestInAnArchive) {
    const TemporaryFile file("veldroid_game_nomanifest.apk",
                             build_zip({{"classes.dex", 128}}));
    const auto inspection = packages::inspect_apk_file(file.path());

    EXPECT_FALSE(inspection.ok);
    EXPECT_NE(inspection.error.find("AndroidManifest.xml"), std::string::npos);
}

TEST(ApkInspector, RejectsCorruptApkArchives) {
    const TemporaryFile file("veldroid_game_corrupt.apk", std::vector<std::uint8_t>(32, 0x11U));
    const auto inspection = packages::inspect_apk_file(file.path());

    EXPECT_FALSE(inspection.ok);
    EXPECT_NE(inspection.error.find("Cannot read"), std::string::npos);
}

TEST(ApkInspector, RejectsBundlesetsAndXapks) {
    const TemporaryFile apks("veldroid_game.apks", build_zip({}));
    const auto apks_inspection = packages::inspect_apk_file(apks.path());
    EXPECT_FALSE(apks_inspection.ok);
    EXPECT_NE(apks_inspection.error.find("split install flow"), std::string::npos);

    const TemporaryFile xapk("veldroid_game.xapk", build_zip({}));
    const auto xapk_inspection = packages::inspect_apk_file(xapk.path());
    EXPECT_FALSE(xapk_inspection.ok);
    EXPECT_NE(xapk_inspection.error.find("split install flow"), std::string::npos);
}

TEST(ApkInspector, RejectsNonApkExtensions) {
    const TemporaryFile file("veldroid_game.zip", build_zip({}));
    const auto inspection = packages::inspect_apk_file(file.path());

    EXPECT_FALSE(inspection.ok);
    EXPECT_NE(inspection.error.find("Only .apk files"), std::string::npos);
}

TEST(ApkInspector, AbiNamesRoundTrip) {
    const std::vector<ApkAbi> abis = {
        ApkAbi::ArmeabiV7a, ApkAbi::Arm64V8a, ApkAbi::X86,   ApkAbi::X86_64,
        ApkAbi::Mips,       ApkAbi::Mips64,    ApkAbi::RiscV64,
    };
    for (const auto abi : abis) {
        const auto parsed = packages::apk_abi_from_directory(packages::to_string(abi));
        ASSERT_TRUE(parsed.has_value());
        EXPECT_EQ(*parsed, abi);
    }
    EXPECT_FALSE(packages::apk_abi_from_directory("arm64").has_value());
    EXPECT_FALSE(packages::apk_abi_from_directory("").has_value());
}

TEST(ApkInspector, EntryListInspectionHasNoManifestPayload) {
    const auto inspection = packages::inspect_apk_entries("game.apk", apk_entries());

    ASSERT_TRUE(inspection.ok) << inspection.error;
    EXPECT_FALSE(inspection.manifest.has_value());
    EXPECT_TRUE(inspection.warnings.empty());
}

TEST(ApkInspector, ReadsManifestMetadataFromADeflatedEntry) {
    const TemporaryFile file(
        "veldroid_manifest_deflated.apk",
        build_zip({{"AndroidManifest.xml", 0,
                    build_axml(manifest_element("com.example.game", 42, "1.2.3", 24, 35)), true},
                   {"classes.dex", 0, {0x64, 0x65, 0x78}, true}}));
    const auto inspection = packages::inspect_apk_file(file.path());

    ASSERT_TRUE(inspection.ok) << inspection.error;
    ASSERT_TRUE(inspection.manifest.has_value());
    EXPECT_EQ(inspection.manifest->package_name, "com.example.game");
    ASSERT_TRUE(inspection.manifest->version_code.has_value());
    EXPECT_EQ(*inspection.manifest->version_code, 42);
    EXPECT_EQ(inspection.manifest->version_name, "1.2.3");
    ASSERT_TRUE(inspection.manifest->min_sdk.api_level.has_value());
    EXPECT_EQ(*inspection.manifest->min_sdk.api_level, 24);
    ASSERT_TRUE(inspection.manifest->target_sdk.api_level.has_value());
    EXPECT_EQ(*inspection.manifest->target_sdk.api_level, 35);
    EXPECT_TRUE(inspection.manifest->split.empty());
    EXPECT_EQ(inspection.verdict, ApkVerdict::PureJava);
    EXPECT_TRUE(inspection.warnings.empty());
}

TEST(ApkInspector, ReadsManifestMetadataFromAStoredEntry) {
    const TemporaryFile file(
        "veldroid_manifest_stored.apk",
        build_zip({{"AndroidManifest.xml", 0,
                    build_axml(manifest_element("com.example.stored", 7, "0.7", 26, 34))},
                   {"lib/x86_64/libgame.so", 0, {0x7F, 0x45, 0x4C, 0x46}}}));
    const auto inspection = packages::inspect_apk_file(file.path());

    ASSERT_TRUE(inspection.ok) << inspection.error;
    ASSERT_TRUE(inspection.manifest.has_value());
    EXPECT_EQ(inspection.manifest->package_name, "com.example.stored");
    ASSERT_TRUE(inspection.manifest->version_code.has_value());
    EXPECT_EQ(*inspection.manifest->version_code, 7);
    EXPECT_EQ(inspection.verdict, ApkVerdict::RunsNatively);
    EXPECT_TRUE(inspection.warnings.empty());
}

TEST(ApkInspector, WarnsWhenTheManifestIsNotBinaryXml) {
    const std::vector<std::uint8_t> plain_text = {'<', 'm', 'a', 'n', 'i', 'f', 'e', 's',
                                                  't', '/', '>', '\n'};
    const TemporaryFile file(
        "veldroid_manifest_text.apk",
        build_zip({{"AndroidManifest.xml", 0, plain_text},
                   {"lib/x86_64/libgame.so", 0, {0x7F, 0x45, 0x4C, 0x46}}}));
    const auto inspection = packages::inspect_apk_file(file.path());

    ASSERT_TRUE(inspection.ok) << inspection.error;
    EXPECT_FALSE(inspection.manifest.has_value());
    EXPECT_EQ(inspection.verdict, ApkVerdict::RunsNatively);
    EXPECT_TRUE(has_warning(inspection, "AndroidManifest.xml was not parsed"));
}

TEST(ApkInspector, WarnsAboutSplitApkParts) {
    AxmlElement manifest = manifest_element("com.example.game", 42, "1.2.3", 24, 35);
    manifest.attributes.push_back(string_attribute("", "split", "config.x86_64"));
    const TemporaryFile file("veldroid_manifest_split.apk",
                             build_zip({{"AndroidManifest.xml", 0, build_axml(manifest), true},
                                        {"lib/x86_64/libgame.so", 0, {0x7F, 0x45, 0x4C, 0x46}}}));
    const auto inspection = packages::inspect_apk_file(file.path());

    ASSERT_TRUE(inspection.ok) << inspection.error;
    ASSERT_TRUE(inspection.manifest.has_value());
    EXPECT_EQ(inspection.manifest->split, "config.x86_64");
    EXPECT_TRUE(has_warning(inspection, "split part 'config.x86_64'"));
}

TEST(ApkInspector, ResolvesAnApplicationLabelReference) {
    const TemporaryFile file(
        "veldroid_manifest_label_ref.apk",
        build_zip({{"AndroidManifest.xml", 0,
                    build_axml(manifest_with_label_reference(0x7F010000U))},
                   {"resources.arsc", 0, resource_table_with_string("Resolved Game")},
                   {"classes.dex", 0, {0x64, 0x65, 0x78}}}));
    const auto inspection = packages::inspect_apk_file(file.path());

    ASSERT_TRUE(inspection.ok) << inspection.error;
    ASSERT_TRUE(inspection.manifest.has_value());
    EXPECT_EQ(inspection.manifest->label, "Resolved Game");
    ASSERT_TRUE(inspection.manifest->label_resource_id.has_value());
    EXPECT_EQ(*inspection.manifest->label_resource_id, 0x7F010000U);
    EXPECT_TRUE(inspection.warnings.empty());
}

TEST(ApkInspector, ResolvesAVersionNameReference) {
    AxmlElement manifest = manifest_element("com.example.game", 42, "@string/version", 24, 35);
    manifest.attributes.pop_back();
    manifest.attributes.push_back(reference_attribute(
        kAndroid, "versionName", 0x7F010000U, packages::kAndroidAttrVersionName));

    const TemporaryFile file(
        "veldroid_manifest_version_ref.apk",
        build_zip({{"AndroidManifest.xml", 0, build_axml(manifest)},
                   {"resources.arsc", 0, resource_table_with_string("2.0.1")},
                   {"classes.dex", 0, {0x64, 0x65, 0x78}}}));
    const auto inspection = packages::inspect_apk_file(file.path());

    ASSERT_TRUE(inspection.ok) << inspection.error;
    ASSERT_TRUE(inspection.manifest.has_value());
    EXPECT_EQ(inspection.manifest->version_name, "2.0.1");
    ASSERT_TRUE(inspection.manifest->version_name_resource_id.has_value());
    EXPECT_EQ(*inspection.manifest->version_name_resource_id, 0x7F010000U);
    EXPECT_TRUE(inspection.warnings.empty());
}

TEST(ApkInspector, WarnsWhenALabelReferenceIsNotInTheResourceTable) {
    const TemporaryFile file(
        "veldroid_manifest_label_missing.apk",
        build_zip({{"AndroidManifest.xml", 0,
                    build_axml(manifest_with_label_reference(0x7F010009U))},
                   {"resources.arsc", 0, resource_table_with_string("Other")},
                   {"classes.dex", 0, {0x64, 0x65, 0x78}}}));
    const auto inspection = packages::inspect_apk_file(file.path());

    ASSERT_TRUE(inspection.ok) << inspection.error;
    ASSERT_TRUE(inspection.manifest.has_value());
    EXPECT_TRUE(inspection.manifest->label.empty());
    EXPECT_TRUE(has_warning(inspection, "application label"));
    EXPECT_TRUE(has_warning(inspection, "could not be resolved"));
}

TEST(ApkInspector, WarnsWhenAReferenceHasNoResourceTable) {
    const TemporaryFile file(
        "veldroid_manifest_label_no_table.apk",
        build_zip({{"AndroidManifest.xml", 0,
                    build_axml(manifest_with_label_reference(0x7F010000U))},
                   {"classes.dex", 0, {0x64, 0x65, 0x78}}}));
    const auto inspection = packages::inspect_apk_file(file.path());

    ASSERT_TRUE(inspection.ok) << inspection.error;
    ASSERT_TRUE(inspection.manifest.has_value());
    EXPECT_TRUE(inspection.manifest->label.empty());
    EXPECT_TRUE(has_warning(inspection, "resources.arsc was not read"));
}
