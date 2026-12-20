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
#include <optional>
#include <string>

#include "reone/resource/container/folder.h"
#include "reone/resource/exception/readfailed.h"
#include "reone/resource/format/erfwriter.h"
#include "reone/resource/replacementresources.h"
#include "reone/resource/replacements.h"
#include "reone/resource/exception/readfailed.h"
#include "reone/resource/resources.h"
#include "reone/system/stream/memoryoutput.h"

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

TEST(FolderContainer, VanishedModFileFallsBackAndVanishedGameFileFailsTheLookup) {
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

    auto initial = resources.detached({ResourceOwner::ActiveModule})->find(id);
    ASSERT_TRUE(initial.has_value());
    EXPECT_EQ(std::string(initial->data.begin(), initial->data.end()), "mod-bytes");

    // Remove winning mod file after mounting to exercise vanished-file resilience.
    fs::remove(modDir / "shared.txt");

    auto fallback = resources.detached({ResourceOwner::ActiveModule})->find(id);
    ASSERT_TRUE(fallback.has_value());
    EXPECT_EQ(std::string(fallback->data.begin(), fallback->data.end()), "base-bytes");
    EXPECT_EQ(fallback->source.owner, ResourceOwner::Global);

    // A game source that cannot be read fails the lookup rather than letting a lower source win.
    fs::remove(baseDir / "shared.txt");
    EXPECT_THROW(resources.detached({ResourceOwner::ActiveModule})->find(id), ResourceReadException);
}

TEST(FolderContainer, LocateAndExplainPopulateEntryPathAcrossStackedFolders) {
    TempDir dir;
    const fs::path baseDir = dir.path() / "base";
    const fs::path modDir = dir.path() / "mod";
    writeFile(baseDir / "sub" / "hero.tga", "base-hero");
    writeFile(modDir / "nested" / "hero.tga", "mod-hero");

    ErfWriter erfWriter;
    const std::string erfPayload = "erf-hero";
    erfWriter.add(ErfWriter::Resource {"hero", ResType::Tga, ByteBuffer(erfPayload.begin(), erfPayload.end())});
    ByteBuffer erfBytes;
    MemoryOutputStream erfStream(erfBytes);
    erfWriter.save(ErfWriter::FileType::ERF, erfStream);

    auto backend = std::make_unique<Resources>();
    backend->addMemERF(erfBytes, ResourceOwner::Global, ResourceSourceBucket::KeyBif);
    backend->addFolder(baseDir, ResourceOwner::Global, ResourceSourceBucket::LooseDirectory);
    backend->addFolder(modDir, ResourceOwner::Mod, ResourceSourceBucket::LooseDirectory);

    const ResourceId id("hero", ResType::Tga);

    const auto located = backend->locate(id);
    ASSERT_TRUE(located.has_value());
    EXPECT_EQ(located->form, ResourceSourceForm::Folder);
    EXPECT_EQ(located->path, modDir);
    EXPECT_EQ(located->entryPath.generic_string(), "nested/hero.tga");

    const auto found = backend->find(id);
    ASSERT_TRUE(found.has_value());
    EXPECT_EQ(found->source, *located);

    const auto explained = backend->explain(id);
    ASSERT_EQ(explained.size(), 3u);
    EXPECT_EQ(explained[0].path, modDir);
    EXPECT_EQ(explained[0].entryPath.generic_string(), "nested/hero.tga");
    EXPECT_EQ(explained[1].path, baseDir);
    EXPECT_EQ(explained[1].entryPath.generic_string(), "sub/hero.tga");
    EXPECT_EQ(explained[2].form, ResourceSourceForm::Erf);
    EXPECT_TRUE(explained[2].entryPath.empty());

    // ReplacementResources forwards entryPath for stacked folders and leaves it empty for replacements.
    ResourceReplacements replacements;
    ReplacementResources overlay(std::move(backend), replacements);

    const auto forwardedLocate = overlay.locate(id);
    ASSERT_TRUE(forwardedLocate.has_value());
    EXPECT_EQ(forwardedLocate->entryPath.generic_string(), "nested/hero.tga");

    const auto forwardedExplain = overlay.explain(id);
    ASSERT_EQ(forwardedExplain.size(), 3u);
    EXPECT_EQ(forwardedExplain[0].entryPath.generic_string(), "nested/hero.tga");
    EXPECT_EQ(forwardedExplain[1].entryPath.generic_string(), "sub/hero.tga");
    EXPECT_TRUE(forwardedExplain[2].entryPath.empty());

    replacements.replaceResource(id, ByteBuffer {'r', 'e', 'p'});
    const auto replacedLocate = overlay.locate(id);
    ASSERT_TRUE(replacedLocate.has_value());
    EXPECT_EQ(replacedLocate->form, ResourceSourceForm::Replacement);
    EXPECT_TRUE(replacedLocate->entryPath.empty());

    const auto replacedExplain = overlay.explain(id);
    ASSERT_EQ(replacedExplain.size(), 4u);
    EXPECT_EQ(replacedExplain[0].form, ResourceSourceForm::Replacement);
    EXPECT_TRUE(replacedExplain[0].entryPath.empty());
    EXPECT_EQ(replacedExplain[1].entryPath.generic_string(), "nested/hero.tga");
    EXPECT_EQ(replacedExplain[2].entryPath.generic_string(), "sub/hero.tga");
    EXPECT_TRUE(replacedExplain[3].entryPath.empty());
}

TEST(FolderContainer, DescribeFormatsEntryPathForFolderAndOmitsForNonFolderSources) {
    ResourceSourceRef folderRef;
    folderRef.form = ResourceSourceForm::Folder;
    folderRef.path = fs::path("mods") / "coolmod";
    folderRef.entryPath = fs::path("sub") / "hero.tga";
    folderRef.bucket = ResourceSourceBucket::LooseDirectory;
    folderRef.owner = ResourceOwner::Mod;

    const std::string folderDesc = describe(folderRef);
    EXPECT_EQ(folderDesc,
              "folder " + folderRef.path.string() + " (loose directory, mod) -> sub/hero.tga");

    ResourceSourceRef otherFolderRef = folderRef;
    otherFolderRef.entryPath = fs::path("other") / "hero.tga";
    EXPECT_NE(folderRef, otherFolderRef);
    EXPECT_EQ(folderRef, ResourceSourceRef(folderRef));

    ResourceSourceRef erfRef;
    erfRef.form = ResourceSourceForm::Erf;
    erfRef.path = fs::path("patch.erf");
    erfRef.owner = ResourceOwner::Global;
    const std::string erfDesc = describe(erfRef);
    EXPECT_EQ(erfDesc, "ERF patch.erf (global)");
    EXPECT_EQ(erfDesc.find(" -> "), std::string::npos);

    ResourceSourceRef memoryRef;
    memoryRef.form = ResourceSourceForm::Memory;
    memoryRef.owner = ResourceOwner::Global;
    const std::string memoryDesc = describe(memoryRef);
    EXPECT_EQ(memoryDesc, "memory in memory (global)");
    EXPECT_EQ(memoryDesc.find(" -> "), std::string::npos);

    ResourceSourceRef replacementRef;
    replacementRef.form = ResourceSourceForm::Replacement;
    replacementRef.replacementRevision = 7;
    const std::string replacementDesc = describe(replacementRef);
    EXPECT_EQ(replacementDesc, "runtime replacement, revision 7");
    EXPECT_EQ(replacementDesc.find(" -> "), std::string::npos);
}
