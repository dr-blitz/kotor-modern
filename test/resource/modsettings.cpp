/*
 * Copyright (c) 2026 The reone project contributors
 * Copyright (c) 2026 dr-blitz
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */

#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <map>
#include <stdexcept>

#include "reone/graphics/materialoverrides.h"
#include "reone/graphics/options.h"
#include "reone/resource/director.h"
#include "reone/resource/modsettings.h"
#include "reone/resource/resources.h"

#include "../fixtures/resource.h"

using namespace reone::graphics;
using namespace reone::resource;

namespace {

namespace fs = std::filesystem;

/// A scratch directory that cleans itself up.
class TempDir {
public:
    TempDir() {
        static int counter = 0;
        _path = fs::temp_directory_path() /
                ("reone-modsettings-" + std::to_string(++counter) + "-" +
                 std::to_string(reinterpret_cast<std::uintptr_t>(this)));
        fs::create_directories(_path);
    }
    ~TempDir() {
        std::error_code error;
        fs::remove_all(_path, error);
    }

    const fs::path &path() const { return _path; }

private:
    fs::path _path;
};

void writeFile(const fs::path &path, const std::string &text = "x") {
    fs::create_directories(path.parent_path());
    std::ofstream out(path, std::ios::binary);
    out << text;
}

ModSettings settings(std::vector<ModEntry> mods) {
    ModSettings result;
    result.mods = std::move(mods);
    return result;
}

const IResourceDirector::ModStatus *findModStatus(
    const std::vector<IResourceDirector::ModStatus> &mods,
    const std::string &name) {
    for (const auto &mod : mods) {
        if (mod.name == name) {
            return &mod;
        }
    }
    return nullptr;
}

} // namespace

TEST(ModSettings, lowerAsciiLeavesOtherBytesAlone) {
    EXPECT_EQ(lowerAscii("AbC/DeF.Uti"), "abc/def.uti");
}

TEST(ModSettings, scanModFolderIsRecursiveLowercaseAndSorted) {
    TempDir dir;
    writeFile(dir.path() / "B.uti");
    writeFile(dir.path() / "a" / "c.2da");
    writeFile(dir.path() / "a" / "b.txt");

    EXPECT_EQ(scanModFolder(dir.path()),
              (std::vector<std::string> {"a/b.txt", "a/c.2da", "b.uti"}));
}

TEST(ModSettings, scanModFolderOfMissingFolderIsEmpty) {
    TempDir dir;
    EXPECT_TRUE(scanModFolder(dir.path() / "nope").empty());
}
TEST(ModSettings, reconcileDropsMissingKeepsKnownAndAddsDisabled) {
    ModSettings s = settings({{"Gone", true, 9}, {"Kept", true, 5}});

    reconcileModSettings(s, {"Kept", "NewB", "NewA"});

    ASSERT_EQ(s.mods.size(), 3u);
    // Kept keeps its priority by staying in front of the added ones.
    EXPECT_EQ(s.mods[0].name, "Kept");
    EXPECT_TRUE(s.mods[0].enabled);
    EXPECT_EQ(s.mods[1].name, "NewA");
    EXPECT_FALSE(s.mods[1].enabled);
    EXPECT_EQ(s.mods[2].name, "NewB");
    EXPECT_FALSE(s.mods[2].enabled);
    EXPECT_EQ(s.mods[0].priority, 2);
    EXPECT_EQ(s.mods[2].priority, 0);
}

TEST(ModSettings, reconcileCollapsesDuplicates) {
    ModSettings s = settings({{"A", true, 1}, {"A", false, 0}});
    reconcileModSettings(s, {"A"});
    ASSERT_EQ(s.mods.size(), 1u);
    EXPECT_TRUE(s.mods[0].enabled);
}

TEST(ModSettings, moveModSwapsAndRenumbers) {
    ModSettings s = settings({{"High", true, 2}, {"Middle", false, 1}, {"Low", true, 0}});

    moveMod(s, 2, +1);
    EXPECT_EQ(s.mods[0].name, "High");
    EXPECT_EQ(s.mods[1].name, "Low");
    EXPECT_EQ(s.mods[2].name, "Middle");
    EXPECT_EQ(s.mods[0].priority, 2);
    EXPECT_EQ(s.mods[2].priority, 0);

    moveMod(s, 1, +1);
    EXPECT_EQ(s.mods[0].name, "Low");
    EXPECT_EQ(s.mods[1].name, "High");
    EXPECT_EQ(s.mods[0].priority, 2);
    EXPECT_EQ(s.mods[2].priority, 0);

    // An end entry asked to leave the list stays put.
    moveMod(s, 0, +1);
    EXPECT_EQ(s.mods[0].name, "Low");
    moveMod(s, 2, -1);
    EXPECT_EQ(s.mods[2].name, "Middle");
}

TEST(ModSettings, mountOrderIsLowestPriorityFirstAndEnabledOnly) {
    ModSettings s = settings({{"High", true, 2}, {"Off", false, 1}, {"Low", true, 0}});

    const auto ordered = modsInMountOrder(s);
    ASSERT_EQ(ordered.size(), 2u);
    EXPECT_EQ(ordered[0]->name, "Low");
    EXPECT_EQ(ordered[1]->name, "High");

    s.mods[0].enabled = false;
    const auto onlyLow = modsInMountOrder(s);
    ASSERT_EQ(onlyLow.size(), 1u);
    EXPECT_EQ(onlyLow[0]->name, "Low");
}

TEST(ModSettings, savesAndLoadsTheOrder) {
    TempDir dir;
    const fs::path file = dir.path() / "nested" / "mods.json";
    ModSettings s = settings({{"A", true, 1}, {"B", false, 0}});

    ASSERT_TRUE(saveModSettings(file, s));
    ASSERT_TRUE(fs::exists(file));

    ModSettings loaded;
    ASSERT_TRUE(loadModSettings(file, loaded));
    ASSERT_EQ(loaded.mods.size(), 2u);
    EXPECT_EQ(loaded.mods[0].name, "A");
    EXPECT_TRUE(loaded.mods[0].enabled);
    EXPECT_EQ(loaded.mods[1].name, "B");
    EXPECT_FALSE(loaded.mods[1].enabled);
}

TEST(ModSettings, loadsTheKotorModernSchemaWithUnknownKeys) {
    TempDir dir;
    const fs::path file = dir.path() / "mods.json";
    writeFile(file, R"({"mods":[{"name":"A","enabled":true,"priority":3}],"deployed":{"a.uti":"A"}})");

    ModSettings s;
    ASSERT_TRUE(loadModSettings(file, s));
    ASSERT_EQ(s.mods.size(), 1u);
    EXPECT_EQ(s.mods[0].name, "A");
    EXPECT_TRUE(s.mods[0].enabled);
    EXPECT_EQ(s.mods[0].priority, 0); // renumbered: one entry is priority 0
}

TEST(ModSettings, loadOfMissingOrMalformedFileIsEmpty) {
    TempDir dir;
    ModSettings s = settings({{"Stale", true, 0}});

    EXPECT_FALSE(loadModSettings(dir.path() / "missing.json", s));
    EXPECT_TRUE(s.mods.empty());

    const fs::path bad = dir.path() / "bad.json";
    writeFile(bad, "{not json");
    EXPECT_FALSE(loadModSettings(bad, s));
    EXPECT_TRUE(s.mods.empty());
}

TEST(ModSettings, rejectsFilesLargerThanTheSettingsLimit) {
    TempDir dir;
    const fs::path file = dir.path() / "large.json";
    std::ofstream out(file, std::ios::binary);
    out.seekp(16 * 1024 * 1024);
    out.put('x');
    ASSERT_TRUE(out.good());
    out.close();
    ASSERT_GT(fs::file_size(file), 16u * 1024u * 1024u);

    ModSettings s = settings({{"Stale", true, 0}});
    EXPECT_FALSE(loadModSettings(file, s));
    EXPECT_TRUE(s.mods.empty());
}

TEST(ModSettings, loadSkipsEntriesThatArentPlainFolderNames) {
    TempDir dir;
    const fs::path file = dir.path() / "mods.json";
    writeFile(file, R"({"mods":[{"name":"../escape"},{"name":"."},{"name":"ok"}]})");

    ModSettings s;
    ASSERT_TRUE(loadModSettings(file, s));
    ASSERT_EQ(s.mods.size(), 1u);
    EXPECT_EQ(s.mods[0].name, "ok");
}

TEST(ModSettings, collisionsListTheWinnerFirstAndIgnoreDisabledMods) {
    ModSettings s = settings({{"Winner", true, 2}, {"Loser", true, 1}, {"Off", false, 0}});
    const std::map<std::string, std::vector<std::string>> files {
        {"Winner", {"same.2da", "only-winner.uti"}},
        {"Loser", {"same.2da"}},
        {"Off", {"same.2da"}}};

    const auto collisions = findCollisions(s, files);
    ASSERT_EQ(collisions.size(), 1u);
    EXPECT_EQ(collisions[0].file, "same.2da");
    EXPECT_EQ(collisions[0].mods, (std::vector<std::string> {"Winner", "Loser"}));
}

TEST(ModSettings, collisionsAreOrderedByFile) {
    ModSettings s = settings({{"A", true, 1}, {"B", true, 0}});
    const std::map<std::string, std::vector<std::string>> files {
        {"A", {"b.txt", "a.txt"}},
        {"B", {"b.txt", "a.txt"}}};

    const auto collisions = findCollisions(s, files);
    ASSERT_EQ(collisions.size(), 2u);
    EXPECT_EQ(collisions[0].file, "a.txt");
    EXPECT_EQ(collisions[1].file, "b.txt");
}

TEST(ModSettings, collisionsMatchCanonicalResourceIdAcrossSubfolders) {
    ModSettings s = settings({{"ModA", true, 1}, {"ModB", true, 0}});
    const std::map<std::string, std::vector<std::string>> files {
        {"ModA", {"Textures/HERO.TGA"}},
        {"ModB", {"override/hero.tga"}}};

    const auto collisions = findCollisions(s, files);
    ASSERT_EQ(collisions.size(), 1u);
    EXPECT_EQ(collisions[0].file, "hero.tga");
    EXPECT_EQ(collisions[0].mods, (std::vector<std::string> {"ModA", "ModB"}));
}

TEST(ModSettings, collisionsIgnoreNonResourceAndEngineConfigFiles) {
    ModSettings s = settings({{"ModA", true, 1}, {"ModB", true, 0}});
    const std::map<std::string, std::vector<std::string>> files {
        {"ModA", {"README.md", "notes", "materials.json", "emptyext.", ".hidden"}},
        {"ModB", {"docs/README.md", "notes", "materials.json", "emptyext.", ".hidden"}}};

    EXPECT_TRUE(findCollisions(s, files).empty());
}

TEST(ModSettings, collisionsDeduplicateIntraModDuplicatesAndPreventSelfCollision) {
    ModSettings single = settings({{"ModA", true, 0}});
    const std::map<std::string, std::vector<std::string>> singleFiles {
        {"ModA", {"a/hero.tga", "b/hero.tga"}}};
    EXPECT_TRUE(findCollisions(single, singleFiles).empty());

    ModSettings two = settings({{"ModA", true, 1}, {"ModB", true, 0}});
    const std::map<std::string, std::vector<std::string>> twoFiles {
        {"ModA", {"a/hero.tga", "b/hero.tga"}},
        {"ModB", {"c/hero.tga"}}};
    const auto collisions = findCollisions(two, twoFiles);
    ASSERT_EQ(collisions.size(), 1u);
    EXPECT_EQ(collisions[0].file, "hero.tga");
    EXPECT_EQ(collisions[0].mods, (std::vector<std::string> {"ModA", "ModB"}));
}

TEST(ModSettings, resourceDirectorIsolatesMissingAndFailingMods) {
    TempDir tmp;
    const fs::path gameDir = tmp.path() / "game";
    const fs::path modsRoot = tmp.path() / "mods";
    const fs::path modsFile = tmp.path() / "mods.json";
    fs::create_directories(gameDir);
    writeFile(modsRoot / "MissingMod" / "missing.txt", "from-missing");
    writeFile(modsRoot / "HealthyMod" / "healthy.txt", "from-healthy");

    GraphicsOptions graphicsOpt;
    Resources resources;
    Resources auxResources;
    testing::NiceMock<MockTwoDAs> twoDas;
    MaterialOverrides overrides;

    ResourceDirector director(
        GameID::TSL,
        gameDir,
        graphicsOpt,
        resources,
        auxResources,
        twoDas,
        modsRoot,
        modsFile,
        {},
        &overrides);

    director.reloadMods();
    ASSERT_TRUE(director.setModEnabled("MissingMod", true));
    ASSERT_TRUE(director.setModEnabled("HealthyMod", true));

    // Delete MissingMod folder after discovery, then remount to trigger missing-folder isolation.
    fs::remove_all(modsRoot / "MissingMod");
    director.remountMods();

    auto statuses = director.mods();
    const auto *missingStatus = findModStatus(statuses, "MissingMod");
    const auto *healthyStatus = findModStatus(statuses, "HealthyMod");
    ASSERT_NE(missingStatus, nullptr);
    ASSERT_NE(healthyStatus, nullptr);
    EXPECT_FALSE(missingStatus->mountError.empty());
    EXPECT_TRUE(healthyStatus->mountError.empty());

    auto healthyRes = resources.find(ResourceId("healthy", ResType::Txt));
    ASSERT_TRUE(healthyRes.has_value());
    EXPECT_EQ(std::string(healthyRes->data.begin(), healthyRes->data.end()), "from-healthy");

    // Disabling the broken mod clears its mountError; re-enabling while missing reports it again.
    ASSERT_TRUE(director.setModEnabled("MissingMod", false));
    statuses = director.mods();
    missingStatus = findModStatus(statuses, "MissingMod");
    ASSERT_NE(missingStatus, nullptr);
    EXPECT_TRUE(missingStatus->mountError.empty());

    ASSERT_TRUE(director.setModEnabled("MissingMod", true));
    statuses = director.mods();
    missingStatus = findModStatus(statuses, "MissingMod");
    ASSERT_NE(missingStatus, nullptr);
    EXPECT_FALSE(missingStatus->mountError.empty());

    // Restoring the folder and remounting clears the error and serves its resources.
    writeFile(modsRoot / "MissingMod" / "missing.txt", "from-missing");
    director.remountMods();
    statuses = director.mods();
    missingStatus = findModStatus(statuses, "MissingMod");
    ASSERT_NE(missingStatus, nullptr);
    EXPECT_TRUE(missingStatus->mountError.empty());
    auto missingRes = resources.find(ResourceId("missing", ResType::Txt));
    ASSERT_TRUE(missingRes.has_value());
    EXPECT_EQ(std::string(missingRes->data.begin(), missingRes->data.end()), "from-missing");

    // Also verify an exception thrown by IResources::addFolder is isolated per mod.
    const fs::path mockModsRoot = tmp.path() / "mock_mods";
    const fs::path mockModsFile = tmp.path() / "mock_mods.json";
    writeFile(mockModsRoot / "BrokenMod" / "broken.txt", "x");
    writeFile(mockModsRoot / "BrokenMod" / "materials.json", R"({"materials":{"broken_mat":{"roughness":0.1}}})");
    writeFile(mockModsRoot / "EmptyErrorMod" / "empty.txt", "e");
    writeFile(mockModsRoot / "GoodMod" / "good.txt", "y");
    writeFile(mockModsRoot / "GoodMod" / "materials.json", R"({"materials":{"good_mat":{"roughness":0.2}}})");

    testing::NiceMock<MockResources> mockResources;
    testing::NiceMock<MockResources> mockAuxResources;
    MaterialOverrides mockOverrides;
    int goodMounts = 0;
    ON_CALL(mockResources, addFolder(testing::_, testing::_, testing::_))
        .WillByDefault([&](const fs::path &path, ResourceOwner, std::optional<ResourceSourceBucket>) {
            if (path.filename() == "BrokenMod") {
                throw std::runtime_error("disk read failed");
            }
            if (path.filename() == "EmptyErrorMod") {
                throw std::runtime_error("");
            }
            if (path.filename() == "GoodMod") {
                ++goodMounts;
            }
        });

    ResourceDirector isolatedDirector(
        GameID::TSL,
        gameDir,
        graphicsOpt,
        mockResources,
        mockAuxResources,
        twoDas,
        mockModsRoot,
        mockModsFile,
        {},
        &mockOverrides);

    isolatedDirector.reloadMods();
    ASSERT_TRUE(isolatedDirector.setModEnabled("BrokenMod", true));
    ASSERT_TRUE(isolatedDirector.setModEnabled("EmptyErrorMod", true));
    ASSERT_TRUE(isolatedDirector.setModEnabled("GoodMod", true));

    EXPECT_GT(goodMounts, 0);
    const auto mockStatuses = isolatedDirector.mods();
    const auto *brokenStatus = findModStatus(mockStatuses, "BrokenMod");
    const auto *emptyErrorStatus = findModStatus(mockStatuses, "EmptyErrorMod");
    const auto *goodStatus = findModStatus(mockStatuses, "GoodMod");
    ASSERT_NE(brokenStatus, nullptr);
    ASSERT_NE(emptyErrorStatus, nullptr);
    ASSERT_NE(goodStatus, nullptr);
    EXPECT_EQ(brokenStatus->mountError, "disk read failed");
    EXPECT_EQ(emptyErrorStatus->mountError, "Unknown mount error");
    EXPECT_TRUE(goodStatus->mountError.empty());
    EXPECT_EQ(mockOverrides.resolveUniform("broken_mat"), glm::vec4(-1.0f, -1.0f, -1.0f, 0.0f));
    EXPECT_EQ(mockOverrides.resolveUniform("good_mat"), glm::vec4(0.2f, -1.0f, -1.0f, 0.0f));
}
