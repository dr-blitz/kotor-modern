/*
 * Copyright (c) 2026 The reone project contributors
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
#include <string>

#include "reone/resource/container/folder.h"
#include "reone/resource/resources.h"

using namespace reone;
using namespace reone::resource;

namespace {

namespace fs = std::filesystem;

class TempDir {
public:
    TempDir() {
        static int counter = 0;
        _path = fs::temp_directory_path() /
                ("reone-foldercontainer-" + std::to_string(++counter) + "-" +
                 std::to_string(reinterpret_cast<std::uintptr_t>(this)));
        fs::remove_all(_path);
        fs::create_directories(_path);
    }

    ~TempDir() {
        std::error_code ec;
        fs::remove_all(_path, ec);
    }

    const fs::path &path() const { return _path; }

private:
    fs::path _path;
};

void writeFile(const fs::path &path, const std::string &contents) {
    fs::create_directories(path.parent_path());
    std::ofstream out(path, std::ios::binary);
    out.write(contents.data(), static_cast<std::streamsize>(contents.size()));
}

std::string bytesToString(const std::optional<ByteBuffer> &buf) {
    if (!buf) {
        return {};
    }
    return std::string(buf->begin(), buf->end());
}

} // namespace

TEST(FolderContainer, RootWinsOverNestedRegardlessOfDepth) {
    TempDir dir;
    writeFile(dir.path() / "sub" / "foo.tga", "nested");
    writeFile(dir.path() / "foo.tga", "root");
    writeFile(dir.path() / "deep" / "sub" / "bar.tga", "deep");
    writeFile(dir.path() / "sub" / "bar.tga", "mid");

    FolderResourceContainer container(dir.path());
    container.init();

    const ResourceId fooId("foo", ResType::Tga);
    const ResourceId barId("bar", ResType::Tga);

    EXPECT_EQ(bytesToString(container.findResourceData(fooId)), "root");
    ASSERT_TRUE(container.locatePath(fooId).has_value());
    EXPECT_EQ(container.locatePath(fooId)->generic_string(), "foo.tga");

    EXPECT_EQ(bytesToString(container.findResourceData(barId)), "mid");
    ASSERT_TRUE(container.locatePath(barId).has_value());
    EXPECT_EQ(container.locatePath(barId)->generic_string(), "sub/bar.tga");
}

TEST(FolderContainer, EqualDepthTieBreaksLexicographicallyRegardlessOfCreationOrder) {
    TempDir dir;
    writeFile(dir.path() / "z" / "foo.tga", "from-z");
    writeFile(dir.path() / "a" / "foo.tga", "from-a");
    writeFile(dir.path() / "A" / "Bar.TGA", "bar-a");
    writeFile(dir.path() / "Z" / "bar.tga", "bar-z");

    FolderResourceContainer container(dir.path());
    container.init();

    const ResourceId fooId("foo", ResType::Tga);
    const ResourceId barId("bar", ResType::Tga);

    EXPECT_EQ(bytesToString(container.findResourceData(fooId)), "from-a");
    ASSERT_TRUE(container.locatePath(fooId).has_value());
    EXPECT_EQ(container.locatePath(fooId)->generic_string(), "a/foo.tga");

    EXPECT_EQ(bytesToString(container.findResourceData(barId)), "bar-a");
    ASSERT_TRUE(container.locatePath(barId).has_value());
    EXPECT_EQ(container.locatePath(barId)->generic_string(), "a/bar.tga");
}

TEST(FolderContainer, NonResourceFilesAreIgnoredCleanly) {
    TempDir dir;
    writeFile(dir.path() / "README.md", "readme");
    writeFile(dir.path() / "materials.json", "{}");
    writeFile(dir.path() / "extensionless", "raw");
    writeFile(dir.path() / "emptyext.", "emptyext");
    writeFile(dir.path() / "sub" / "valid.txt", "hello");

    FolderResourceContainer container(dir.path());
    container.init();

    EXPECT_EQ(container.resourceIds().size(), 1u);
    const ResourceId validId("valid", ResType::Txt);
    EXPECT_TRUE(container.resourceIds().count(validId) == 1u);
    EXPECT_EQ(bytesToString(container.findResourceData(validId)), "hello");
    EXPECT_FALSE(container.locatePath(ResourceId("readme", ResType::Invalid)).has_value());
    EXPECT_FALSE(container.locatePath(ResourceId("missing", ResType::Txt)).has_value());
}

TEST(FolderContainer, MissingOrNonDirectoryRootDoesNotThrowAndStaysEmpty) {
    TempDir dir;
    const fs::path missing = dir.path() / "does-not-exist";
    const fs::path regularFile = dir.path() / "not-a-dir.txt";
    writeFile(regularFile, "file");

    FolderResourceContainer missingContainer(missing);
    EXPECT_NO_THROW(missingContainer.init());
    EXPECT_TRUE(missingContainer.resourceIds().empty());
    EXPECT_FALSE(missingContainer.locatePath(ResourceId("foo", ResType::Txt)).has_value());
    EXPECT_FALSE(missingContainer.findResourceData(ResourceId("foo", ResType::Txt)).has_value());

    FolderResourceContainer fileContainer(regularFile);
    EXPECT_NO_THROW(fileContainer.init());
    EXPECT_TRUE(fileContainer.resourceIds().empty());
}

TEST(FolderContainer, VanishedFileReturnsNulloptAndFindExcludingOwnersFallsBack) {
    TempDir dir;
    const fs::path baseDir = dir.path() / "base";
    const fs::path modDir = dir.path() / "mod";
    const fs::path excludedDir = dir.path() / "excluded";
    writeFile(baseDir / "shared.txt", "base-bytes");
    writeFile(modDir / "shared.txt", "mod-bytes");
    writeFile(excludedDir / "shared.txt", "excluded-bytes");

    const ResourceId id("shared", ResType::Txt);

    Resources resources;
    resources.addFolder(baseDir, ResourceOwner::Global);
    resources.addFolder(modDir, ResourceOwner::Mod);
    resources.addFolder(excludedDir, ResourceOwner::ActiveModule);

    auto initial = resources.findExcludingOwners(id, {ResourceOwner::ActiveModule});
    ASSERT_TRUE(initial.has_value());
    EXPECT_EQ(std::string(initial->data.begin(), initial->data.end()), "mod-bytes");

    // Remove winning mod file after mounting to exercise vanished-file resilience.
    fs::remove(modDir / "shared.txt");

    auto fallback = resources.findExcludingOwners(id, {ResourceOwner::ActiveModule});
    ASSERT_TRUE(fallback.has_value());
    EXPECT_EQ(std::string(fallback->data.begin(), fallback->data.end()), "base-bytes");
    EXPECT_EQ(fallback->source.owner, ResourceOwner::Global);

    // If every non-excluded source file vanishes, lookup returns std::nullopt cleanly.
    fs::remove(baseDir / "shared.txt");
    EXPECT_FALSE(resources.findExcludingOwners(id, {ResourceOwner::ActiveModule}).has_value());
}
