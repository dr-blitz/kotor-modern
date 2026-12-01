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

#include "reone/resource/modsettings.h"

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

