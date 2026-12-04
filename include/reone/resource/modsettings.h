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
#include <filesystem>
#include <map>
#include <string>
#include <vector>

namespace reone {

namespace resource {

/**
 * One mod the manager knows, named by its folder below the mods root.
 *
 * Anything below the folder belongs to the mod: the manager mounts the folder
 * as a loose source and never copies a file out of it, so the game directory
 * and its Override stay exactly as the user left them.
 *
 * Priority is the load order. A higher priority mounts later, and within the
 * loose bucket the later mount wins, so the highest priority answers a
 * colliding resref. Entries are kept highest priority first.
 */
struct ModEntry {
    std::string name;
    bool enabled {false};
    int priority {0};
};

/**
 * The load order, persisted as mods.json.
 *
 * The schema is the one the 32-bit kotor-modern manager already writes -
 * `{"mods":[{"name","enabled","priority"}], ...}` - so a file from there can be
 * dropped in. Keys this layer does not read (kotor-modern's `deployed` map)
 * survive a load/save only as far as they are still meaningful here; the file
 * is rewritten with this manager's fields.
 */
struct ModSettings {
    std::vector<ModEntry> mods;
};

/// A resref more than one enabled mod ships, and who ships it.
struct ModCollision {
    /// Canonical resource name "<resref>.<ext>", matched by ResourceId across subfolders.
    std::string file;
    /// Mods shipping the file, highest priority first: the first one wins.
    std::vector<std::string> mods;
};

/// ASCII-only lowercase, so matching does not depend on the locale.
std::string lowerAscii(std::string text);

/// Every regular file below root, relative, lowercase and sorted. Unreadable
/// directories are skipped rather than fatal: a mod that cannot be walked
/// mounts with the files that could be listed.
std::vector<std::string> scanModFolder(const std::filesystem::path &root);

/**
 * Make the settings describe the folders that exist.
 *
 * Mods whose folder vanished are dropped, folders not yet known are added
 * disabled at the lowest priority, duplicates collapse and priorities are
 * renumbered. Sorting is stable, so an existing order survives a rescan.
 */
void reconcileModSettings(ModSettings &settings, const std::vector<std::string> &folders);

/// Move a mod one step towards the front (direction > 0) or the back
/// (direction < 0) and renumber. An end entry stays where it is.
void moveMod(ModSettings &settings, std::size_t index, int direction);

/// Enabled mods in the order they have to be mounted: lowest priority first,
/// so the highest priority is mounted last and wins.
std::vector<const ModEntry *> modsInMountOrder(const ModSettings &settings);

/// Every file more than one enabled mod ships, in mod order.
std::vector<ModCollision> findCollisions(
    const ModSettings &settings,
    const std::map<std::string, std::vector<std::string>> &filesByMod);

/// Reads a load order. A missing or malformed file leaves the settings empty.
bool loadModSettings(const std::filesystem::path &file, ModSettings &settings);

/// Writes the load order through a temporary file, so a crash cannot leave a
/// half-written configuration behind.
bool saveModSettings(const std::filesystem::path &file, const ModSettings &settings);

} // namespace resource

} // namespace reone
