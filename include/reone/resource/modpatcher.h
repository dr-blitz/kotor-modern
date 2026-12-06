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

#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace reone {

namespace resource {

struct ModPatchRequest {
    std::filesystem::path patcherExe;
    std::filesystem::path modSourceDir;
    std::filesystem::path gameDir;
    std::filesystem::path modsRoot;
    std::string targetModName;
    int timeoutMs {120000};
};

struct ModPatchResult {
    bool ok {false};
    int exitCode {-1};
    std::size_t extractedFiles {0};
    bool extractedRequiresTierALayering {false};
    std::filesystem::path outputModDir;
    std::string outputLog;
    std::string error;
};

struct PatchProcessResult {
    bool launched {false};
    bool timedOut {false};
    int exitCode {-1};
    std::string output;
    std::string error;
};

/// Returns true if name is safe as a mod folder name under modsRoot on all platforms.
bool isValidModFolderName(std::string_view name);

/// Detects a TSLPatchData folder containing changes.ini (case-insensitive, skipping symlinks).
std::optional<std::filesystem::path> detectTslPatchData(const std::filesystem::path &sourceDir);

/// Builds the CLI argument list for unattended HoloPatcher execution against stagingGameDir.
std::vector<std::string> buildHoloPatcherArgs(const std::filesystem::path &stagingGameDir,
                                              const std::filesystem::path &tslPatchDataDir);

/// Stages a read-only baseline copy of minimal game seed files into stagingGameDir.
bool stageBaselineForPatcher(const std::filesystem::path &gameDir,
                             const std::filesystem::path &stagingGameDir,
                             std::unordered_map<std::string, uint64_t> &outBaselineHashes,
                             std::string &outError);

/// Collects newly written override files and modified dialog.tlk / modules into targetModDir.
std::size_t collectPatchedOverlay(const std::filesystem::path &stagingGameDir,
                                  const std::unordered_map<std::string, uint64_t> &baselineHashes,
                                  const std::filesystem::path &targetModDir,
                                  std::string &outError,
                                  bool *outRequiresTierALayering = nullptr);

/// Executes an external patcher executable directly via OS APIs (no shell) and captures output.
PatchProcessResult runPatcherProcess(const std::filesystem::path &exe,
                                     const std::vector<std::string> &args,
                                     int timeoutMs);

/// Runs the isolated staging + HoloPatcher + overlay extraction pipeline end-to-end.
ModPatchResult runModPatcher(const ModPatchRequest &request);

} // namespace resource

} // namespace reone
