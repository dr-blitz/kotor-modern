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

#include "reone/resource/modsettings.h"

#include <algorithm>
#include <cstdint>
#include <fstream>
#include <optional>
#include <set>
#include <system_error>

#include <boost/json.hpp>

#include "reone/resource/id.h"
#include "reone/resource/typeutil.h"

namespace reone {

namespace resource {

namespace {

namespace fs = std::filesystem;
constexpr std::uintmax_t kMaxModSettingsSize = 16u * 1024u * 1024u;

/// Highest priority is one less than the number of entries; the array itself
/// stays highest first, which is also the order the panel shows.
void renumber(ModSettings &settings) {
    const int top = static_cast<int>(settings.mods.size()) - 1;
    for (std::size_t i = 0; i < settings.mods.size(); ++i) {
        settings.mods[i].priority = top - static_cast<int>(i);
    }
}

bool isPlainFolderName(const std::string &name) {
    return !name.empty() && name != "." && name != ".." &&
           name.find_first_of("/\\") == std::string::npos;
}

/// Returns canonical "<lowercase_resref>.<canonical_ext>" matching FolderResourceContainer's
/// ResourceId indexing, or nullopt for non-resource / engine-config files.
std::optional<std::string> canonicalResourceKey(const std::string &relPath) {
    const auto slash = relPath.find_last_of("/\\");
    const std::string filename = lowerAscii(slash == std::string::npos ? relPath : relPath.substr(slash + 1));
    if (filename.empty() || filename == "materials.json") {
        return std::nullopt;
    }
    const auto dot = filename.find_last_of('.');
    if (dot == std::string::npos || dot == 0 || dot + 1 >= filename.size()) {
        return std::nullopt;
    }
    const std::string stem = filename.substr(0, dot);
    const std::string ext = filename.substr(dot + 1);
    const ResType type = getResTypeByExt(ext, false);
    if (type == ResType::Invalid) {
        return std::nullopt;
    }
    return ResourceId(stem, type).string();
}

} // namespace

std::string lowerAscii(std::string text) {
    for (char &c : text) {
        if (c >= 'A' && c <= 'Z') {
            c = static_cast<char>(c - 'A' + 'a');
        }
    }
    return text;
}

std::vector<std::string> scanModFolder(const fs::path &root) {
    std::vector<std::string> files;
    std::error_code error;
    if (!fs::is_directory(root, error)) {
        return files;
    }
    fs::recursive_directory_iterator it(root, fs::directory_options::skip_permission_denied, error);
    const fs::recursive_directory_iterator end;
    while (!error && it != end) {
        const fs::directory_entry &entry = *it;
        std::error_code entryError;
        if (entry.is_regular_file(entryError)) {
            files.push_back(lowerAscii(entry.path().lexically_relative(root).generic_string()));
        }
        it.increment(error);
    }
    std::sort(files.begin(), files.end());
    files.erase(std::unique(files.begin(), files.end()), files.end());
    return files;
}

void reconcileModSettings(ModSettings &settings, const std::vector<std::string> &folders) {
    const std::set<std::string> present(folders.begin(), folders.end());
    std::set<std::string> known;
    std::vector<ModEntry> kept;
    for (ModEntry &entry : settings.mods) {
        if (present.count(entry.name) != 0 && known.insert(entry.name).second) {
            kept.push_back(entry);
        }
    }

    std::vector<std::string> added;
    for (const std::string &folder : folders) {
        if (!isPlainFolderName(folder)) {
            continue;
        }
        if (present.count(folder) != 0 && known.insert(folder).second) {
            added.push_back(folder);
        }
    }
    std::sort(added.begin(), added.end());
    for (const std::string &name : added) {
        kept.push_back(ModEntry {name, false, 0});
    }

    // A stable sort keeps the order of equal priorities a loaded file came in:
    // the file is the only place an order can come from that the folders do not
    // imply.
    std::stable_sort(kept.begin(), kept.end(), [](const ModEntry &a, const ModEntry &b) {
        if (a.priority != b.priority) {
            return a.priority > b.priority;
        }
        return a.name < b.name;
    });
    settings.mods = std::move(kept);
    renumber(settings);
}

void moveMod(ModSettings &settings, std::size_t index, int direction) {
    if (index >= settings.mods.size() || direction == 0) {
        return;
    }
    const std::size_t target = direction > 0 ? index - 1 : index + 1;
    if (target >= settings.mods.size()) {
        return;
    }
    std::swap(settings.mods[index], settings.mods[target]);
    renumber(settings);
}

std::vector<const ModEntry *> modsInMountOrder(const ModSettings &settings) {
    std::vector<const ModEntry *> ordered;
    for (auto it = settings.mods.rbegin(); it != settings.mods.rend(); ++it) {
        if (it->enabled) {
            ordered.push_back(&*it);
        }
    }
    return ordered;
}

std::vector<ModCollision> findCollisions(
    const ModSettings &settings,
    const std::map<std::string, std::vector<std::string>> &filesByMod) {

    // Mod order is the resolution order: the first enabled mod that ships a
    // resource is the one whose copy wins.
    std::map<std::string, std::vector<std::string>> modsByFile;
    for (const ModEntry &entry : settings.mods) {
        if (!entry.enabled) {
            continue;
        }
        auto found = filesByMod.find(entry.name);
        if (found == filesByMod.end()) {
            continue;
        }
        std::set<std::string> modKeys;
        for (const std::string &file : found->second) {
            if (auto key = canonicalResourceKey(file)) {
                modKeys.insert(std::move(*key));
            }
        }
        for (const std::string &key : modKeys) {
            auto &owners = modsByFile[key];
            if (std::find(owners.begin(), owners.end(), entry.name) == owners.end()) {
                owners.push_back(entry.name);
            }
        }
    }

    std::vector<ModCollision> collisions;
    for (auto &[file, mods] : modsByFile) {
        if (mods.size() > 1) {
            collisions.push_back(ModCollision {file, std::move(mods)});
        }
    }
    return collisions;
}

bool loadModSettings(const fs::path &file, ModSettings &settings) {
    settings.mods.clear();
    std::error_code error;
    const auto size = fs::file_size(file, error);
    if (error || size > kMaxModSettingsSize) {
        return false;
    }
    std::ifstream in(file, std::ios::binary);
    if (!in) {
        return false;
    }
    std::string text(static_cast<std::size_t>(size), '\0');
    in.read(text.data(), static_cast<std::streamsize>(text.size()));
    if (!in) {
        return false;
    }

    boost::json::value document;
    try {
        document = boost::json::parse(text);
    } catch (const boost::system::system_error &) {
        return false;
    }
    if (!document.is_object()) {
        return false;
    }
    const boost::json::value *mods = document.get_object().if_contains("mods");
    if (!mods || !mods->is_array()) {
        return false;
    }
    for (const boost::json::value &item : mods->get_array()) {
        if (!item.is_object()) {
            continue;
        }
        const boost::json::object &entry = item.get_object();
        const boost::json::value *name = entry.if_contains("name");
        if (!name || !name->is_string()) {
            continue;
        }
        ModEntry mod;
        mod.name = std::string(name->get_string());
        if (!isPlainFolderName(mod.name)) {
            continue;
        }
        if (const boost::json::value *enabled = entry.if_contains("enabled"); enabled && enabled->is_bool()) {
            mod.enabled = enabled->get_bool();
        }
        if (const boost::json::value *priority = entry.if_contains("priority");
            priority && priority->is_int64()) {
            mod.priority = static_cast<int>(priority->get_int64());
        }
        settings.mods.push_back(std::move(mod));
    }
    std::stable_sort(settings.mods.begin(), settings.mods.end(), [](const ModEntry &a, const ModEntry &b) {
        if (a.priority != b.priority) {
            return a.priority > b.priority;
        }
        return a.name < b.name;
    });
    renumber(settings);
    return true;
}

bool saveModSettings(const fs::path &file, const ModSettings &settings) {
    boost::json::array mods;
    for (const ModEntry &entry : settings.mods) {
        boost::json::object item;
        item["name"] = entry.name;
        item["enabled"] = entry.enabled;
        item["priority"] = entry.priority;
        mods.push_back(std::move(item));
    }
    boost::json::object document;
    document["mods"] = std::move(mods);

    std::error_code error;
    const fs::path parent = file.parent_path();
    if (!parent.empty()) {
        fs::create_directories(parent, error);
        error.clear();
    }
    // The temporary is renamed over the target, so a crash leaves either the
    // old file or the new one, never a partial one.
    const fs::path temporary = file.string() + ".tmp";
    {
        std::ofstream out(temporary, std::ios::binary | std::ios::trunc);
        if (!out) {
            return false;
        }
        out << boost::json::serialize(document) << '\n';
        if (!out) {
            return false;
        }
    }
    fs::rename(temporary, file, error);
    if (error) {
        // Windows refuses a rename onto an existing file.
        fs::remove(file, error);
        error.clear();
        fs::rename(temporary, file, error);
    }
    return !error;
}

} // namespace resource

} // namespace reone
