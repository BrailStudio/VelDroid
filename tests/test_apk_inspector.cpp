#include "support/zip_builder.hpp"

#include "veldroid/packages/apk_inspector.hpp"

#include <gtest/gtest.h>

#include <cstdint>
#include <initializer_list>
#include <string>
#include <string_view>
#include <vector>

namespace packages = veldroid::packages;
using packages::ApkAbi;
using packages::ApkInspection;
using packages::ApkVerdict;
using veldroid::test::TemporaryFile;
using veldroid::test::ZipFixtureEntry;
using veldroid::test::build_zip;

namespace {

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
