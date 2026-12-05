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

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <set>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

#include "reone/resource/modpatcher.h"
#include "reone/resource/modsettings.h"

using namespace reone::resource;

namespace {

namespace fs = std::filesystem;

class TempDir {
public:
    TempDir() {
        static int counter = 0;
        _path = fs::temp_directory_path() /
                ("reone-modpatcher-" + std::to_string(++counter) + "-" +
                 std::to_string(reinterpret_cast<std::uintptr_t>(this)));
        fs::create_directories(_path);
    }

    ~TempDir() {
        std::error_code ec;
        fs::permissions(_path,
                        fs::perms::owner_write | fs::perms::group_write,
                        fs::perm_options::add | fs::perm_options::nofollow,
                        ec);
        std::error_code itEc;
        for (fs::recursive_directory_iterator it(_path, fs::directory_options::skip_permission_denied, itEc), end;
             !itEc && it != end;
             it.increment(itEc)) {
            std::error_code permEc;
            fs::permissions(it->path(),
                            fs::perms::owner_write | fs::perms::group_write,
                            fs::perm_options::add | fs::perm_options::nofollow,
                            permEc);
        }
        fs::remove_all(_path, ec);
    }

    const fs::path &path() const { return _path; }

private:
    fs::path _path;
};

void writeFile(const fs::path &path, const std::string &content = "x") {
    fs::create_directories(path.parent_path());
    std::ofstream out(path, std::ios::binary);
    out.write(content.data(), static_cast<std::streamsize>(content.size()));
}

std::string readFile(const fs::path &path) {
    std::ifstream in(path, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

#ifdef _WIN32
fs::path systemExe(const char *name) {
    wchar_t buf[MAX_PATH] {};
    const UINT len = GetSystemDirectoryW(buf, MAX_PATH);
    if (len > 0 && len < MAX_PATH) {
        return fs::path(std::wstring_view(buf, len)) / name;
    }
    return fs::path("C:\\Windows\\System32") / name;
}
#endif

} // namespace

TEST(ModPatcher, isValidModFolderNameChecksReservedAndUnsafeNames) {
    EXPECT_TRUE(isValidModFolderName("K1CP"));
    EXPECT_TRUE(isValidModFolderName("My Mod v1.2"));
    EXPECT_TRUE(isValidModFolderName("com10"));
    EXPECT_TRUE(isValidModFolderName("conman"));

    EXPECT_FALSE(isValidModFolderName(""));
    EXPECT_FALSE(isValidModFolderName("."));
    EXPECT_FALSE(isValidModFolderName(".."));
    EXPECT_FALSE(isValidModFolderName("a/b"));
    EXPECT_FALSE(isValidModFolderName("a\\b"));
    EXPECT_FALSE(isValidModFolderName("c:d"));
    EXPECT_FALSE(isValidModFolderName("a*b"));
    EXPECT_FALSE(isValidModFolderName("a?b"));
    EXPECT_FALSE(isValidModFolderName("a\"b"));
    EXPECT_FALSE(isValidModFolderName("a<b"));
    EXPECT_FALSE(isValidModFolderName("a>b"));
    EXPECT_FALSE(isValidModFolderName("a|b"));
    EXPECT_FALSE(isValidModFolderName(std::string("ctrl\x01name", 9)));
    EXPECT_FALSE(isValidModFolderName("bad."));
    EXPECT_FALSE(isValidModFolderName("bad "));

    EXPECT_FALSE(isValidModFolderName("CON"));
    EXPECT_FALSE(isValidModFolderName("con"));
    EXPECT_FALSE(isValidModFolderName("Prn"));
    EXPECT_FALSE(isValidModFolderName("AUX"));
    EXPECT_FALSE(isValidModFolderName("nul"));
    EXPECT_FALSE(isValidModFolderName("COM1"));
    EXPECT_FALSE(isValidModFolderName("com9"));
    EXPECT_FALSE(isValidModFolderName("LPT1"));
    EXPECT_FALSE(isValidModFolderName("lpt9"));
    EXPECT_FALSE(isValidModFolderName("CON.txt"));
}

TEST(ModPatcher, detectTslPatchDataHandlesNestedDirectAndMissing) {
    TempDir tmp;

    const fs::path nestedRoot = tmp.path() / "mod_nested";
    writeFile(nestedRoot / "TSLPatchData" / "CHANGES.INI", "[Settings]\n");
    const auto nestedDetected = detectTslPatchData(nestedRoot);
    ASSERT_TRUE(nestedDetected.has_value());
    EXPECT_EQ(lowerAscii(nestedDetected->filename().string()), "tslpatchdata");
    EXPECT_EQ(*nestedDetected, nestedRoot / "TSLPatchData");

    const fs::path directTslDir = tmp.path() / "mod_direct" / "tslpatchdata";
    writeFile(directTslDir / "changes.ini", "[Settings]\n");
    const auto directDetected = detectTslPatchData(directTslDir);
    ASSERT_TRUE(directDetected.has_value());
    EXPECT_EQ(*directDetected, directTslDir);

    const fs::path strayDir = tmp.path() / "stray";
    writeFile(strayDir / "changes.ini", "[Settings]\n");
    EXPECT_FALSE(detectTslPatchData(strayDir).has_value());

    const fs::path emptyDir = tmp.path() / "empty";
    fs::create_directories(emptyDir);
    EXPECT_FALSE(detectTslPatchData(emptyDir).has_value());
    EXPECT_FALSE(detectTslPatchData(tmp.path() / "nonexistent").has_value());
}

TEST(ModPatcher, buildHoloPatcherArgsProducesExactFlags) {
    const fs::path staging = fs::path("tmp") / "stage";
    const fs::path patchData = fs::u8path("mods/\xC3\xA9_src/tslpatchdata");

    const std::vector<std::string> expected {
        "--game-dir",
        staging.u8string(),
        "--tslpatchdata",
        patchData.u8string(),
        "--install"
    };
    EXPECT_EQ(buildHoloPatcherArgs(staging, patchData), expected);
}

TEST(ModPatcher, stageBaselineAndCollectOverlayKeepRetailUntouchedAndSkipUnchangedTlk) {
    TempDir tmp;
    const fs::path gameDir = tmp.path() / "retail_k1";
    const fs::path stagingDir = tmp.path() / "staging";
    const fs::path modDirUnchanged = tmp.path() / "mods" / "TestMod1";
    const fs::path modDirModified = tmp.path() / "mods" / "TestMod2";

    writeFile(gameDir / "CHITIN.KEY", "key-data");
    writeFile(gameDir / "Dialog.tlk", "original-tlk");
    writeFile(gameDir / "patch.erf", "patch-erf-data");
    fs::create_directories(gameDir / "StreamWaves");

    std::unordered_map<std::string, uint64_t> baselineHashes;
    std::string error;
    ASSERT_TRUE(stageBaselineForPatcher(gameDir, stagingDir, baselineHashes, error)) << error;
    EXPECT_TRUE(error.empty());
    EXPECT_TRUE(fs::is_directory(stagingDir / "override"));
    EXPECT_TRUE(fs::is_directory(stagingDir / "modules"));
    EXPECT_TRUE(fs::is_directory(stagingDir / "streamwaves"));
    EXPECT_FALSE(fs::exists(stagingDir / "streamvoice"));
    EXPECT_TRUE(fs::is_regular_file(stagingDir / "chitin.key"));
    EXPECT_TRUE(fs::is_regular_file(stagingDir / "dialog.tlk"));
    EXPECT_TRUE(fs::is_regular_file(stagingDir / "patch.erf"));
    EXPECT_NE(baselineHashes.count("chitin.key"), 0u);
    EXPECT_NE(baselineHashes.count("dialog.tlk"), 0u);
    EXPECT_NE(baselineHashes.count("patch.erf"), 0u);

    // Simulate patcher output without touching dialog.tlk.
    writeFile(stagingDir / "override" / "custom.tga", "tga-bytes");
    writeFile(stagingDir / "override" / "sub" / "item.uti", "uti-bytes");

    bool requiresTierA = true;
    const std::size_t copiedUnchanged =
        collectPatchedOverlay(stagingDir, baselineHashes, modDirUnchanged, error, &requiresTierA);
    EXPECT_TRUE(error.empty()) << error;
    EXPECT_EQ(copiedUnchanged, 2u);
    EXPECT_FALSE(requiresTierA);
    EXPECT_TRUE(fs::is_regular_file(modDirUnchanged / "custom.tga"));
    EXPECT_EQ(readFile(modDirUnchanged / "sub" / "item.uti"), "uti-bytes");
    EXPECT_FALSE(fs::exists(modDirUnchanged / "dialog.tlk"));

    // Modify dialog.tlk in staging and add a patched module file.
    writeFile(stagingDir / "dialog.tlk", "patched-tlk-contents");
    writeFile(stagingDir / "modules" / "danm13.mod", "mod-archive");

    bool requiresTierAModified = false;
    const std::size_t copiedModified =
        collectPatchedOverlay(stagingDir, baselineHashes, modDirModified, error, &requiresTierAModified);
    EXPECT_TRUE(error.empty()) << error;
    EXPECT_EQ(copiedModified, 4u);
    EXPECT_TRUE(requiresTierAModified);
    EXPECT_EQ(readFile(modDirModified / "custom.tga"), "tga-bytes");
    EXPECT_EQ(readFile(modDirModified / "sub" / "item.uti"), "uti-bytes");
    EXPECT_EQ(readFile(modDirModified / "dialog.tlk"), "patched-tlk-contents");
    EXPECT_EQ(readFile(modDirModified / "modules" / "danm13.mod"), "mod-archive");

    // Verify retail gameDir was never modified.
    EXPECT_EQ(readFile(gameDir / "Dialog.tlk"), "original-tlk");
    EXPECT_FALSE(fs::exists(gameDir / "override"));
    EXPECT_FALSE(fs::exists(gameDir / "modules"));
}

TEST(ModPatcher, stageBaselineDetectsK2StreamVoiceAndRequiresChitinKey) {
    TempDir tmp;
    std::unordered_map<std::string, uint64_t> hashes;
    std::string error;

    const fs::path emptyGame = tmp.path() / "bad_game";
    fs::create_directories(emptyGame);
    EXPECT_FALSE(stageBaselineForPatcher(emptyGame, tmp.path() / "stage_bad", hashes, error));
    EXPECT_FALSE(error.empty());

    const fs::path k2Game = tmp.path() / "retail_k2";
    const fs::path k2Stage = tmp.path() / "stage_k2";
    writeFile(k2Game / "chitin.key", "k2-key");
    fs::create_directories(k2Game / "streamvoice");
    ASSERT_TRUE(stageBaselineForPatcher(k2Game, k2Stage, hashes, error)) << error;
    EXPECT_TRUE(fs::is_directory(k2Stage / "streamvoice"));
    EXPECT_FALSE(fs::exists(k2Stage / "streamwaves"));
}

TEST(ModPatcher, runPatcherProcessCapturesOutputAndHandlesErrorsAndTimeouts) {
    TempDir tmp;
    const auto missing = runPatcherProcess(tmp.path() / "no_such_patcher.exe", {}, 1000);
    EXPECT_FALSE(missing.launched);
    EXPECT_FALSE(missing.timedOut);
    EXPECT_FALSE(missing.error.empty());

#ifdef _WIN32
    const fs::path whereExe = systemExe("where.exe");
    ASSERT_TRUE(fs::is_regular_file(whereExe));
    const auto okRes = runPatcherProcess(whereExe, {"where.exe"}, 5000);
    EXPECT_TRUE(okRes.launched);
    EXPECT_FALSE(okRes.timedOut);
    EXPECT_EQ(okRes.exitCode, 0);
    EXPECT_NE(lowerAscii(okRes.output).find("where.exe"), std::string::npos);

    const fs::path pingExe = systemExe("ping.exe");
    if (fs::is_regular_file(pingExe)) {
        const auto timeoutRes = runPatcherProcess(pingExe, {"127.0.0.1", "-n", "10"}, 50);
        EXPECT_TRUE(timeoutRes.launched);
        EXPECT_TRUE(timeoutRes.timedOut);
        EXPECT_FALSE(timeoutRes.error.empty());
    }
#else
    const fs::path trueExe = fs::is_regular_file("/bin/true") ? fs::path("/bin/true") : fs::path("/usr/bin/true");
    if (fs::is_regular_file(trueExe)) {
        const auto okRes = runPatcherProcess(trueExe, {}, 5000);
        EXPECT_TRUE(okRes.launched);
        EXPECT_FALSE(okRes.timedOut);
        EXPECT_EQ(okRes.exitCode, 0);
    }
    const fs::path sleepExe = fs::is_regular_file("/bin/sleep") ? fs::path("/bin/sleep") : fs::path("/usr/bin/sleep");
    if (fs::is_regular_file(sleepExe)) {
        const auto timeoutRes = runPatcherProcess(sleepExe, {"5"}, 50);
        EXPECT_TRUE(timeoutRes.launched);
        EXPECT_TRUE(timeoutRes.timedOut);
        EXPECT_FALSE(timeoutRes.error.empty());
    }
#endif
}

TEST(ModPatcher, runModPatcherRejectsInvalidInputsAndExistingTarget) {
    TempDir tmp;
    const fs::path gameDir = tmp.path() / "game";
    const fs::path modsRoot = tmp.path() / "mods";
    const fs::path modSrc = tmp.path() / "mod_src";
    writeFile(gameDir / "chitin.key", "key");
    writeFile(modSrc / "tslpatchdata" / "changes.ini", "[Settings]\n");

#ifdef _WIN32
    const fs::path validExe = systemExe("where.exe");
#else
    const fs::path validExe = fs::is_regular_file("/bin/true") ? fs::path("/bin/true") : fs::path("/usr/bin/true");
#endif

    // Invalid target name.
    {
        ModPatchRequest req;
        req.patcherExe = validExe;
        req.modSourceDir = modSrc;
        req.gameDir = gameDir;
        req.modsRoot = modsRoot;
        req.targetModName = "CON";
        const ModPatchResult res = runModPatcher(req);
        EXPECT_FALSE(res.ok);
        EXPECT_FALSE(res.error.empty());
    }

    // Existing target folder must not be overwritten.
    {
        writeFile(modsRoot / "ExistingMod" / "keep.txt", "keep");
        ModPatchRequest req;
        req.patcherExe = validExe;
        req.modSourceDir = modSrc;
        req.gameDir = gameDir;
        req.modsRoot = modsRoot;
        req.targetModName = "ExistingMod";
        const ModPatchResult res = runModPatcher(req);
        EXPECT_FALSE(res.ok);
        EXPECT_FALSE(res.error.empty());
        EXPECT_EQ(readFile(modsRoot / "ExistingMod" / "keep.txt"), "keep");
    }

    // Missing tslpatchdata.
    {
        const fs::path badSrc = tmp.path() / "no_tsl_src";
        fs::create_directories(badSrc);
        ModPatchRequest req;
        req.patcherExe = validExe;
        req.modSourceDir = badSrc;
        req.gameDir = gameDir;
        req.modsRoot = modsRoot;
        req.targetModName = "NewMod";
        const ModPatchResult res = runModPatcher(req);
        EXPECT_FALSE(res.ok);
        EXPECT_FALSE(res.error.empty());
        EXPECT_FALSE(fs::exists(modsRoot / "NewMod"));
    }

    // Missing patcher executable.
    {
        ModPatchRequest req;
        req.patcherExe = tmp.path() / "missing_patcher.exe";
        req.modSourceDir = modSrc;
        req.gameDir = gameDir;
        req.modsRoot = modsRoot;
        req.targetModName = "NewMod";
        const ModPatchResult res = runModPatcher(req);
        EXPECT_FALSE(res.ok);
        EXPECT_FALSE(res.error.empty());
    }
}

TEST(ModPatcher, runModPatcherCleansUpTargetOnPostLaunchFailure) {
    TempDir tmp;
    const fs::path gameDir = tmp.path() / "game";
    const fs::path modsRoot = tmp.path() / "mods";
    const fs::path modSrc = tmp.path() / "mod_src";
    writeFile(gameDir / "CHITIN.KEY", "key-data");
    writeFile(gameDir / "Dialog.tlk", "tlk-data");
    writeFile(modSrc / "tslpatchdata" / "changes.ini", "[Settings]\n");

#ifdef _WIN32
    const fs::path validExe = systemExe("where.exe");
#else
    const fs::path validExe = fs::is_regular_file("/bin/true") ? fs::path("/bin/true") : fs::path("/usr/bin/true");
#endif
    ASSERT_TRUE(fs::is_regular_file(validExe));

    ModPatchRequest req;
    req.patcherExe = validExe;
    req.modSourceDir = modSrc;
    req.gameDir = gameDir;
    req.modsRoot = modsRoot;
    req.targetModName = "FailedMod";
    req.timeoutMs = 5000;

    const ModPatchResult res = runModPatcher(req);
    EXPECT_FALSE(res.ok);
    EXPECT_FALSE(res.error.empty());
    EXPECT_EQ(res.extractedFiles, 0u);
    EXPECT_EQ(res.outputModDir, modsRoot / "FailedMod");
    EXPECT_FALSE(fs::exists(modsRoot / "FailedMod"));

    // Verify source gameDir was never modified.
    EXPECT_EQ(readFile(gameDir / "CHITIN.KEY"), "key-data");
    EXPECT_EQ(readFile(gameDir / "Dialog.tlk"), "tlk-data");
    EXPECT_FALSE(fs::exists(gameDir / "override"));
    EXPECT_FALSE(fs::exists(gameDir / "modules"));
}

TEST(ModPatcher, readOnlySeedFilesAreStagedWritableAndCleanedUp) {
    TempDir tmp;
    const fs::path gameDir = tmp.path() / "retail_ro";
    const fs::path stagingDir = tmp.path() / "staging_ro";
    const fs::path modsRoot = tmp.path() / "mods";
    const fs::path modSrc = tmp.path() / "mod_src";

    const fs::path chitinPath = gameDir / "CHITIN.KEY";
    const fs::path tlkPath = gameDir / "Dialog.tlk";
    const fs::path patchErfPath = gameDir / "patch.erf";
    writeFile(chitinPath, "ro-key");
    writeFile(tlkPath, "ro-tlk");
    writeFile(patchErfPath, "ro-patch");
    writeFile(modSrc / "tslpatchdata" / "changes.ini", "[Settings]\n");

    const fs::perms writeBits = fs::perms::owner_write | fs::perms::group_write | fs::perms::others_write;
    fs::permissions(chitinPath, writeBits, fs::perm_options::remove);
    fs::permissions(tlkPath, writeBits, fs::perm_options::remove);
    fs::permissions(patchErfPath, writeBits, fs::perm_options::remove);

    std::unordered_map<std::string, uint64_t> baselineHashes;
    std::string error;
    ASSERT_TRUE(stageBaselineForPatcher(gameDir, stagingDir, baselineHashes, error)) << error;

    const fs::path stagedTlk = stagingDir / "dialog.tlk";
    ASSERT_TRUE(fs::is_regular_file(stagedTlk));
    EXPECT_NE(fs::status(stagedTlk).permissions() & fs::perms::owner_write, fs::perms::none);
    {
        std::ofstream out(stagedTlk, std::ios::binary | std::ios::trunc);
        ASSERT_TRUE(out.is_open());
        out << "patched-ro-tlk";
    }
    EXPECT_EQ(readFile(stagedTlk), "patched-ro-tlk");

    auto listPatcherTempDirs = []() {
        std::set<fs::path> dirs;
        std::error_code ec;
        const fs::path tempRoot = fs::temp_directory_path(ec);
        if (ec) {
            return dirs;
        }
        for (fs::directory_iterator it(tempRoot, fs::directory_options::skip_permission_denied, ec), end;
             !ec && it != end;
             it.increment(ec)) {
            const std::string name = it->path().filename().u8string();
            if (name.rfind("kotor-modern-patcher-", 0) == 0) {
                dirs.insert(it->path());
            }
        }
        return dirs;
    };

    const std::set<fs::path> beforeTempDirs = listPatcherTempDirs();

#ifdef _WIN32
    const fs::path validExe = systemExe("where.exe");
#else
    const fs::path validExe = fs::is_regular_file("/bin/true") ? fs::path("/bin/true") : fs::path("/usr/bin/true");
#endif
    ASSERT_TRUE(fs::is_regular_file(validExe));

    ModPatchRequest req;
    req.patcherExe = validExe;
    req.modSourceDir = modSrc;
    req.gameDir = gameDir;
    req.modsRoot = modsRoot;
    req.targetModName = "ReadOnlySeedMod";
    req.timeoutMs = 5000;

    const ModPatchResult res = runModPatcher(req);
    EXPECT_FALSE(res.ok);
    EXPECT_FALSE(fs::exists(modsRoot / "ReadOnlySeedMod"));

    const std::set<fs::path> afterTempDirs = listPatcherTempDirs();
    EXPECT_EQ(afterTempDirs, beforeTempDirs);
    EXPECT_EQ(readFile(tlkPath), "ro-tlk");
}
