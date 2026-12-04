/*
 * Copyright (c) 2020-2023 The reone project contributors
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

#include "reone/resource/container/folder.h"

#include <algorithm>
#include <limits>
#include <system_error>
#include <vector>

#include "reone/resource/modsettings.h"
#include "reone/resource/typeutil.h"
#include "reone/system/logutil.h"
#include "reone/system/stream/fileinput.h"

namespace reone {

namespace resource {

namespace {

struct Candidate {
    ResourceId resId;
    std::filesystem::path absPath;
    std::string relPath;
    std::size_t depth {0};
};

void collectCandidates(const std::filesystem::path &dir,
                       const std::string &relPrefix,
                       std::vector<Candidate> &candidates) {
    std::error_code ec;
    std::filesystem::directory_iterator it(dir, std::filesystem::directory_options::skip_permission_denied, ec);
    if (ec) {
        warn("Failed to open folder " + dir.string() + ": " + ec.message(), LogChannel::Resources);
        return;
    }

    const std::filesystem::directory_iterator end;
    while (!ec && it != end) {
        const auto &entry = *it;
        std::error_code entryEc;
        if (entry.is_symlink(entryEc) || entryEc) {
            it.increment(ec);
            continue;
        }
        bool isDir = entry.is_directory(entryEc);
        if (entryEc) {
            it.increment(ec);
            continue;
        }
        if (isDir) {
            auto name = lowerAscii(entry.path().filename().generic_string());
            auto subRel = relPrefix.empty() ? name : relPrefix + "/" + name;
            collectCandidates(entry.path(), subRel, candidates);
            it.increment(ec);
            continue;
        }
        bool isFile = entry.is_regular_file(entryEc);
        if (entryEc || !isFile) {
            it.increment(ec);
            continue;
        }

        const auto &entryPath = entry.path();
        if (entryPath.has_extension()) {
            auto extStr = entryPath.extension().string();
            auto ext = extStr.size() > 1 ? lowerAscii(extStr.substr(1)) : std::string();
            auto resType = getResTypeByExt(ext, false);
            if (resType != ResType::Invalid) {
                auto resRef = lowerAscii(entryPath.filename().replace_extension("").string());
                if (!resRef.empty()) {
                    auto resId = ResourceId(resRef, resType);
                    auto name = lowerAscii(entryPath.filename().generic_string());
                    auto relPath = relPrefix.empty() ? name : relPrefix + "/" + name;
                    auto depth = static_cast<std::size_t>(std::count(relPath.begin(), relPath.end(), '/'));
                    candidates.push_back(Candidate {std::move(resId), entryPath, std::move(relPath), depth});
                }
            }
        }
        it.increment(ec);
    }
    if (ec) {
        warn("Failed to enumerate folder " + dir.string() + ": " + ec.message(), LogChannel::Resources);
    }
}

} // namespace

void FolderResourceContainer::init() {
    loadDirectory(_path);
}

void FolderResourceContainer::loadDirectory(const std::filesystem::path &path) {
    _resourceIds.clear();
    _idToResource.clear();

    std::vector<Candidate> candidates;
    collectCandidates(path, "", candidates);

    std::sort(candidates.begin(), candidates.end(), [](const Candidate &lhs, const Candidate &rhs) {
        if (lhs.resId != rhs.resId) {
            return lhs.resId < rhs.resId;
        }
        if (lhs.depth != rhs.depth) {
            return lhs.depth < rhs.depth;
        }
        if (lhs.relPath != rhs.relPath) {
            return lhs.relPath < rhs.relPath;
        }
        return lhs.absPath.generic_string() < rhs.absPath.generic_string();
    });

    for (auto &candidate : candidates) {
        auto existing = _idToResource.find(candidate.resId);
        if (existing != _idToResource.end()) {
            warn("Folder " + path.string() + ": duplicate resource " + candidate.resId.string() +
                 " at '" + candidate.relPath + "' shadowed by '" + existing->second.relPath.generic_string() + "'",
                 LogChannel::Resources);
            continue;
        }
        _resourceIds.insert(candidate.resId);
        Resource res;
        res.path = std::move(candidate.absPath);
        res.relPath = std::filesystem::path(candidate.relPath);
        res.type = candidate.resId.type;
        _idToResource.emplace(candidate.resId, std::move(res));
    }
}

std::optional<std::filesystem::path> FolderResourceContainer::locatePath(const ResourceId &id) const {
    auto it = _idToResource.find(id);
    if (it == _idToResource.end()) {
        return std::nullopt;
    }
    return it->second.relPath;
}

std::optional<ByteBuffer> FolderResourceContainer::findResourceData(const ResourceId &id) {
    auto it = _idToResource.find(id);
    if (it == _idToResource.end()) {
        return std::nullopt;
    }
    const auto &resource = it->second;

    std::error_code ec;
    bool isFile = std::filesystem::is_regular_file(resource.path, ec);
    if (ec || !isFile) {
        warn("Resource file unavailable for " + id.string() + " at " + resource.path.string() +
             (ec ? ": " + ec.message() : ""),
             LogChannel::Resources);
        return std::nullopt;
    }

    try {
        auto stream = FileInputStream(resource.path);
        auto len = stream.length();
        if (len == static_cast<size_t>(-1) || len > static_cast<size_t>(std::numeric_limits<int>::max())) {
            warn("Failed to open resource file for " + id.string() + " at " + resource.path.string(),
                 LogChannel::Resources);
            return std::nullopt;
        }
        if (len == 0) {
            return ByteBuffer();
        }

        ByteBuffer buf;
        buf.resize(len);
        auto readBytes = stream.read(&buf[0], static_cast<int>(buf.size()));
        if (readBytes < 0 || static_cast<size_t>(readBytes) != buf.size()) {
            warn("Failed to read resource file for " + id.string() + " at " + resource.path.string(),
                 LogChannel::Resources);
            return std::nullopt;
        }

        return buf;
    } catch (const std::exception &ex) {
        warn("Error reading resource file for " + id.string() + " at " + resource.path.string() + ": " + ex.what(),
             LogChannel::Resources);
        return std::nullopt;
    }
}

} // namespace resource

} // namespace reone
