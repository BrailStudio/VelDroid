#include "support/temp_directory.hpp"

#include "veldroid/gaming/keymap_profile.hpp"
#include "veldroid/gaming/keymap_store.hpp"

#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <memory>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

namespace {

namespace fs = std::filesystem;

using veldroid::gaming::ControlType;
using veldroid::gaming::KeymapLoadStatus;
using veldroid::gaming::KeymapProfile;
using veldroid::gaming::KeymapStore;
using veldroid::test::TempDirectory;

bool write_text(const fs::path& path, std::string_view text) {
    std::error_code ec;
    fs::create_directories(path.parent_path(), ec);
    if (ec) {
        return false;
    }
    std::ofstream stream(path, std::ios::binary | std::ios::trunc);
    if (!stream) {
        return false;
    }
    stream.write(text.data(), static_cast<std::streamsize>(text.size()));
    stream.close();
    return stream.good();
}

std::unique_ptr<KeymapStore> open_store(const fs::path& directory) {
    std::string error;
    auto store = KeymapStore::open(directory, error);
    EXPECT_TRUE(store != nullptr) << error;
    return store;
}

KeymapProfile sample_profile() {
    KeymapProfile profile;
    profile.game_id = "com.example.game";
    profile.profile_name = "sniper";

    veldroid::gaming::Control fire;
    fire.id = "fire";
    fire.type = ControlType::Fire;
    fire.position = {0.81, 0.72};
    fire.bindings["primary"] = "MOUSE_LEFT";
    profile.controls.push_back(fire);

    veldroid::gaming::Control move;
    move.id = "move";
    move.type = ControlType::Joystick;
    move.position = {0.15, 0.75};
    move.bindings["primary"] = "W";
    profile.controls.push_back(move);
    return profile;
}

} // namespace

TEST(KeymapStore, OpenCreatesTheDirectory) {
    TempDirectory directory;
    const auto root = directory.path() / "Keymaps";

    const auto store = open_store(root);
    ASSERT_TRUE(store != nullptr);
    EXPECT_EQ(store->directory(), root);
    EXPECT_TRUE(fs::is_directory(root));
    EXPECT_TRUE(fs::exists(root / ".keymaps.lock"));
}

TEST(KeymapStore, SavesAndLoadsAProfile) {
    TempDirectory directory;
    const auto store = open_store(directory.path());
    ASSERT_TRUE(store != nullptr);

    const auto profile = sample_profile();
    std::string error;
    ASSERT_TRUE(store->save(profile, error)) << error;

    const auto loaded = store->load("com.example.game", "sniper");
    ASSERT_EQ(loaded.status, KeymapLoadStatus::Loaded) << loaded.error;
    ASSERT_TRUE(loaded.profile.has_value());
    EXPECT_EQ(loaded.profile->game_id, "com.example.game");
    EXPECT_EQ(loaded.profile->profile_name, "sniper");
    ASSERT_EQ(loaded.profile->controls.size(), 2U);
    EXPECT_EQ(loaded.profile->controls[0].id, "fire");
    EXPECT_EQ(loaded.profile->controls[0].type, ControlType::Fire);
    EXPECT_DOUBLE_EQ(loaded.profile->controls[0].position.x, 0.81);
    ASSERT_TRUE(loaded.profile->controls[0].bindings.count("primary") == 1U);
    EXPECT_EQ(loaded.profile->controls[0].bindings.at("primary"), "MOUSE_LEFT");
}

TEST(KeymapStore, SaveReplacesThePreviousProfile) {
    TempDirectory directory;
    const auto store = open_store(directory.path());
    ASSERT_TRUE(store != nullptr);

    auto profile = sample_profile();
    std::string error;
    ASSERT_TRUE(store->save(profile, error)) << error;

    profile.controls.clear();
    ASSERT_TRUE(store->save(profile, error)) << error;

    const auto loaded = store->load("com.example.game", "sniper");
    ASSERT_EQ(loaded.status, KeymapLoadStatus::Loaded) << loaded.error;
    ASSERT_TRUE(loaded.profile.has_value());
    EXPECT_TRUE(loaded.profile->controls.empty());
}

TEST(KeymapStore, TakesAnOmittedIdentityFromThePath) {
    TempDirectory directory;
    const auto store = open_store(directory.path());
    ASSERT_TRUE(store != nullptr);

    const auto path = store->path_for("com.example.game", "default");
    ASSERT_FALSE(path.empty());
    ASSERT_TRUE(write_text(path, R"({"schema_version":1,"controls":[]})"));

    const auto loaded = store->load("com.example.game", "default");
    ASSERT_EQ(loaded.status, KeymapLoadStatus::Loaded) << loaded.error;
    ASSERT_TRUE(loaded.profile.has_value());
    EXPECT_EQ(loaded.profile->game_id, "com.example.game");
    EXPECT_EQ(loaded.profile->profile_name, "default");
}

TEST(KeymapStore, RejectsAProfileThatNamesAnotherGame) {
    TempDirectory directory;
    const auto store = open_store(directory.path());
    ASSERT_TRUE(store != nullptr);

    auto profile = sample_profile();
    profile.profile_name = "default";
    profile.game_id = "com.example.other";
    const auto path = store->path_for("com.example.game", "default");
    ASSERT_TRUE(write_text(path, veldroid::gaming::to_json_string(profile)));

    const auto loaded = store->load("com.example.game", "default");
    EXPECT_EQ(loaded.status, KeymapLoadStatus::Invalid);
    EXPECT_NE(loaded.error.find("does not match the directory"), std::string::npos);
    EXPECT_FALSE(loaded.profile.has_value());
}

TEST(KeymapStore, RejectsAProfileThatNamesAnotherFile) {
    TempDirectory directory;
    const auto store = open_store(directory.path());
    ASSERT_TRUE(store != nullptr);

    auto profile = sample_profile();
    profile.game_id = "com.example.game";
    profile.profile_name = "other";
    const auto path = store->path_for("com.example.game", "sniper");
    ASSERT_TRUE(write_text(path, veldroid::gaming::to_json_string(profile)));

    const auto loaded = store->load("com.example.game", "sniper");
    EXPECT_EQ(loaded.status, KeymapLoadStatus::Invalid);
    EXPECT_NE(loaded.error.find("does not match the file name"), std::string::npos);
}

TEST(KeymapStore, MissingProfileIsNotFound) {
    TempDirectory directory;
    const auto store = open_store(directory.path());
    ASSERT_TRUE(store != nullptr);

    const auto loaded = store->load("com.example.game", "sniper");
    EXPECT_EQ(loaded.status, KeymapLoadStatus::NotFound);
    EXPECT_TRUE(loaded.error.empty());
    EXPECT_FALSE(loaded.profile.has_value());
}

TEST(KeymapStore, CorruptProfileIsInvalid) {
    TempDirectory directory;
    const auto store = open_store(directory.path());
    ASSERT_TRUE(store != nullptr);

    const auto path = store->path_for("com.example.game", "sniper");
    ASSERT_TRUE(write_text(path, "{not json"));

    const auto loaded = store->load("com.example.game", "sniper");
    EXPECT_EQ(loaded.status, KeymapLoadStatus::Invalid);
    EXPECT_FALSE(loaded.error.empty());
}

TEST(KeymapStore, NewerSchemaIsReportedAsSuch) {
    TempDirectory directory;
    const auto store = open_store(directory.path());
    ASSERT_TRUE(store != nullptr);

    const auto path = store->path_for("com.example.game", "sniper");
    ASSERT_TRUE(write_text(path, R"({"schema_version":2,"controls":[]})"));

    const auto loaded = store->load("com.example.game", "sniper");
    EXPECT_EQ(loaded.status, KeymapLoadStatus::NewerSchema);
    EXPECT_NE(loaded.error.find("newer VelDroid version"), std::string::npos);
}

TEST(KeymapStore, RejectsUnsafeNames) {
    TempDirectory directory;
    const auto store = open_store(directory.path());
    ASSERT_TRUE(store != nullptr);

    EXPECT_TRUE(store->path_for("../escape", "default").empty());
    EXPECT_TRUE(store->path_for("no-dot", "default").empty());
    EXPECT_TRUE(store->path_for("com.example.game", "").empty());
    EXPECT_TRUE(store->path_for("com.example.game", "two words").empty());
    EXPECT_TRUE(store->path_for("com.example.game", "CON").empty());
    EXPECT_TRUE(store->path_for("com.example.game", "com1").empty());
    EXPECT_TRUE(store->path_for("com.example.game", std::string(49, 'a')).empty());
    EXPECT_FALSE(store->path_for("com.example.game", "aim-1_x").empty());
}

TEST(KeymapStore, SaveRefusesANonPackageGameId) {
    TempDirectory directory;
    const auto store = open_store(directory.path());
    ASSERT_TRUE(store != nullptr);

    auto profile = sample_profile();
    profile.game_id = "../escape";
    std::string error;
    EXPECT_FALSE(store->save(profile, error));
    EXPECT_FALSE(error.empty());
}

TEST(KeymapStore, SaveRefusesAnInvalidProfile) {
    TempDirectory directory;
    const auto store = open_store(directory.path());
    ASSERT_TRUE(store != nullptr);

    auto profile = sample_profile();
    profile.profile_name.clear();
    std::string error;
    EXPECT_FALSE(store->save(profile, error));
    EXPECT_NE(error.find("keymap profile name"), std::string::npos);
}

TEST(KeymapStore, ListsProfilesSortedAndIgnoresForeignFiles) {
    TempDirectory directory;
    const auto store = open_store(directory.path());
    ASSERT_TRUE(store != nullptr);

    for (const char* name : {"sniper", "default", "aim"}) {
        auto profile = sample_profile();
        profile.profile_name = name;
        std::string error;
        ASSERT_TRUE(store->save(profile, error)) << error;
    }

    const auto game_directory = store->directory() / "com.example.game";
    ASSERT_TRUE(write_text(game_directory / "notes.txt", "not a keymap"));
    ASSERT_TRUE(write_text(game_directory / ".hidden.json", "{}"));
    ASSERT_TRUE(write_text(game_directory / "two words.json", "{}"));

    std::vector<std::string> names;
    std::string error;
    ASSERT_TRUE(store->list_profiles("com.example.game", names, error)) << error;
    EXPECT_EQ(names, (std::vector<std::string>{"aim", "default", "sniper"}));
}

TEST(KeymapStore, ListingAGameWithoutProfilesIsEmpty) {
    TempDirectory directory;
    const auto store = open_store(directory.path());
    ASSERT_TRUE(store != nullptr);

    std::vector<std::string> names{"leftover"};
    std::string error;
    ASSERT_TRUE(store->list_profiles("com.example.game", names, error)) << error;
    EXPECT_TRUE(names.empty());
    EXPECT_TRUE(error.empty());
}

TEST(KeymapStore, RemoveDeletesTheProfileAndItsDirectory) {
    TempDirectory directory;
    const auto store = open_store(directory.path());
    ASSERT_TRUE(store != nullptr);

    std::string save_error;
    ASSERT_TRUE(store->save(sample_profile(), save_error)) << save_error;
    const auto game_directory = store->directory() / "com.example.game";
    ASSERT_TRUE(fs::exists(game_directory));

    std::string error;
    ASSERT_TRUE(store->remove("com.example.game", "sniper", error)) << error;
    EXPECT_EQ(store->load("com.example.game", "sniper").status, KeymapLoadStatus::NotFound);
    EXPECT_FALSE(fs::exists(game_directory));
}

TEST(KeymapStore, RemoveAcceptsAMissingProfile) {
    TempDirectory directory;
    const auto store = open_store(directory.path());
    ASSERT_TRUE(store != nullptr);

    std::string error;
    EXPECT_TRUE(store->remove("com.example.game", "sniper", error)) << error;
}
