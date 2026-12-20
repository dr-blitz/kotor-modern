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

#pragma once

#include "modsettings.h"
#include "modulediscovery.h"
#include "odysseyroots.h"
#include "modulemount.h"
#include "resources.h"
#include "saveworkingstate.h"
#include "types.h"

#include <map>

namespace reone {

namespace graphics {

class MaterialOverrides;
struct GraphicsOptions;

} // namespace graphics

namespace resource {

class Gff;
class IResources;
class ITwoDAs;
class PreparedModuleLoadTestFactory;

/**
 * A module mount and its required structural records, prepared without
 * retiring the active module's resource owners.
 *
 * The mount plan remains private to L. Game receives only the records it needs
 * to validate and later construct the destination. Runtime objects, Party and
 * scene state are intentionally not duplicated here.
 */
class PreparedModuleLoad {
public:
    const std::string &moduleName() const { return _moduleName; }
    const std::shared_ptr<Gff> &moduleIfo() const { return _moduleIfo; }
    const std::shared_ptr<Gff> &areaAre() const { return _areaAre; }
    const std::shared_ptr<Gff> &areaGit() const { return _areaGit; }
    bool structurallyValidated() const { return _structurallyValidated; }

private:
    friend class ResourceDirector;
    friend class PreparedModuleLoadTestFactory;

    // Test fixtures may supply already-decoded records, but production code
    // can only obtain a validated candidate through ResourceDirector's L
    // discovery, mount and structural-validation path.
    PreparedModuleLoad(
        std::string moduleName,
        std::shared_ptr<Gff> moduleIfo,
        std::shared_ptr<Gff> areaAre,
        std::shared_ptr<Gff> areaGit) :
        _moduleName(std::move(moduleName)),
        _moduleIfo(std::move(moduleIfo)),
        _areaAre(std::move(areaAre)),
        _areaGit(std::move(areaGit)),
        _structurallyValidated(true) {
    }

    PreparedModuleLoad(
        std::string moduleName,
        RuntimeModuleSourceIndex sources,
        ModuleLoadPlan plan) :
        _moduleName(std::move(moduleName)),
        _sources(std::move(sources)),
        _plan(std::move(plan)) {
    }

    std::string _moduleName;
    RuntimeModuleSourceIndex _sources;
    ModuleLoadPlan _plan;
    std::shared_ptr<Gff> _moduleIfo;
    std::shared_ptr<Gff> _areaAre;
    std::shared_ptr<Gff> _areaGit;
    bool _structurallyValidated {false};
};

/**
 * Whether a game's Odyssey sources are placed in the raw lookup order.
 *
 * A source list is homogeneous, so anything mounting into the game's resource
 * list has to agree with the director about this. K2 is activated; K1 keeps the
 * shared bucketed stack established by its global startup
 * precedence is established.
 */
bool usesBucketedLookup(GameID game);

/** When entering a module writes the autosave. */
enum class ModuleAutosave {
    Never,
    Always,
    /** When the player's autosave option is on and an autosave is due. */
    WhenEnabledAndDue,
    /** When an autosave is due. */
    WhenDue,
};

/** How a module's state takes part in saved games, as the module save table sets it. */
struct ModuleSaveRules {
    /** The module's state is stored with the game and restored when it is entered again. */
    bool includeInSave {true};
    /** Entering the module discards the saved state of every module in this group. */
    std::optional<int> deleteSaveGroupOnEnter;
    ModuleAutosave autosaveOnEnter {ModuleAutosave::Never};
};

class IResourceDirector {
public:
    virtual ~IResourceDirector() = default;

    virtual void init() = 0;
    virtual void onModuleLoad(const std::string &name) = 0;
    virtual void onNewGame() = 0;
    /**
     * Mount a save resolved by name below the game path.
     *
     * Convenience for callers that only hold a name. It re-resolves the
     * directory, so it does not carry durable slot identity: code that already
     * discovered a slot must pass the descriptor overload instead.
     */
    virtual void onGameLoad(std::string_view name) = 0;

    /** Mount the exact slot discovered during indexing. */
    virtual void onGameLoad(const SaveSlotDescriptor &slot) = 0;

    /**
     * Build an unpublished candidate over the exact slot discovered during
     * indexing.
     *
     * Throws if the slot cannot be opened, and mutates nothing when it does:
     * the committed session stays authoritative until commitGameLoad accepts
     * the candidate, so a load that cannot proceed leaves the running game
     * intact rather than stranding it.
     */
    virtual std::unique_ptr<SaveSessionState> prepareGameLoad(
        const SaveSlotDescriptor &slot) = 0;

    /** Publish a prepared candidate, retiring the previous save mounts. */
    virtual void commitGameLoad(std::unique_ptr<SaveSessionState> candidate) = 0;

    /**
     * Validate the destination module's effective IFO/ARE/GIT/LYT view while
     * the current resource session remains authoritative.
     */
    virtual std::unique_ptr<PreparedModuleLoad> prepareModuleLoad(
        const std::string &name,
        std::shared_ptr<const SaveWorkingState> workingState) = 0;

    /** Publish a previously prepared module mount. */
    virtual void commitModuleLoad(
        std::unique_ptr<PreparedModuleLoad> candidate) = 0;
    virtual std::optional<Resource> findSaveMetadata(const ResourceId &id) = 0;
    virtual std::optional<Resource> findSaveWorking(const ResourceId &id) = 0;
    virtual std::unordered_set<ResourceId> saveWorkingResourceIds() const = 0;
    virtual std::shared_ptr<const SaveWorkingState> committedSaveWorkingState() const = 0;
    virtual std::optional<SaveSlotDescriptor> saveSlotDescriptor() const = 0;
    virtual void adoptSaveWorkingState(
        std::shared_ptr<const SaveWorkingState> state) = 0;
    virtual void adoptPublishedSave(
        SaveSlotDescriptor descriptor,
        std::shared_ptr<const SaveWorkingState> state) = 0;

    virtual std::set<std::string> moduleNames() = 0;
    virtual std::set<std::string> saveNames() = 0;

    // Load-order mods. A mod is a folder below the mods root, mounted as a
    // loose source in the order the load file gives it. Nothing is copied into
    // the game directory.

    /// One known mod, as the Mods tab shows it.
    struct ModStatus {
        std::string name;
        bool enabled {false};
        int priority {0};
        std::size_t files {0};
        std::string mountError {};
    };

    virtual std::vector<ModStatus> mods() const = 0;
    /// Files more than one enabled mod ships, winner first.
    virtual std::vector<ModCollision> modCollisions() const = 0;
    /// Enables or disables a mod and remounts the load order. Returns whether
    /// the load file could be written.
    virtual bool setModEnabled(const std::string &name, bool enabled) = 0;
    /// Moves a mod one step towards the front (+1) or the back (-1) and
    /// remounts. Returns whether the load file could be written.
    virtual bool moveMod(const std::string &name, int direction) = 0;
    /// Rescans the mods root, then remounts.
    virtual void reloadMods() = 0;
    /// Remounts the current load order. Decoded textures and models are not
    /// re-read, so a caller that needs them refreshed asks for a restart.
    virtual void remountMods() = 0;
    virtual bool saveMods() const = 0;
    virtual const std::filesystem::path &modsRoot() const = 0;
    virtual const std::filesystem::path &modsFile() const = 0;

    virtual ModuleSaveRules moduleSaveRules(const std::string &module) = 0;
    /** Every module whose saved state belongs to the save group. */
    virtual std::vector<std::string> saveGroupModules(int group) = 0;
};

class ResourceDirector : public IResourceDirector, boost::noncopyable {
public:
    ResourceDirector(GameID gameId,
                     const std::filesystem::path &gamePath,
                     const graphics::GraphicsOptions &graphicsOpt,
                     IResources &resources,
                     IResources &auxResources,
                     ITwoDAs &twoDas,
                     std::filesystem::path modsRoot = {},
                     std::filesystem::path modsFile = {},
                     OdysseyResourceRoots odysseyRoots = {},
                     graphics::MaterialOverrides *materialOverrides = nullptr) :
        _gameId(gameId),
        _gamePath(gamePath),
        _odysseyRoots(std::move(odysseyRoots)),
        _graphicsOpt(graphicsOpt),
        _resources(resources),
        _auxResources(auxResources),
        _twoDas(twoDas),
        _modsRoot(std::move(modsRoot)),
        _modsFile(std::move(modsFile)),
        _materialOverrides(materialOverrides) {
        if (!_odysseyRoots.nwmFiles) {
            _odysseyRoots.nwmFiles = defaultOdysseyResourceRoots(_gamePath).nwmFiles;
        }
    }

    void init() override;
    void onModuleLoad(const std::string &name) override;
    void onNewGame() override;
    void onGameLoad(std::string_view name) override;
    void onGameLoad(const SaveSlotDescriptor &slot) override;
    std::unique_ptr<SaveSessionState> prepareGameLoad(
        const SaveSlotDescriptor &slot) override;
    void commitGameLoad(std::unique_ptr<SaveSessionState> candidate) override;
    std::unique_ptr<PreparedModuleLoad> prepareModuleLoad(
        const std::string &name,
        std::shared_ptr<const SaveWorkingState> workingState) override;
    void commitModuleLoad(
        std::unique_ptr<PreparedModuleLoad> candidate) override;
    std::optional<Resource> findSaveMetadata(const ResourceId &id) override;
    std::optional<Resource> findSaveWorking(const ResourceId &id) override;
    std::unordered_set<ResourceId> saveWorkingResourceIds() const override;
    std::shared_ptr<const SaveWorkingState> committedSaveWorkingState() const override;
    std::optional<SaveSlotDescriptor> saveSlotDescriptor() const override;
    void adoptSaveWorkingState(
        std::shared_ptr<const SaveWorkingState> state) override;
    void adoptPublishedSave(
        SaveSlotDescriptor descriptor,
        std::shared_ptr<const SaveWorkingState> state) override;

    std::set<std::string> moduleNames() override;
    std::set<std::string> saveNames() override;

    std::vector<ModStatus> mods() const override;
    std::vector<ModCollision> modCollisions() const override;
    bool setModEnabled(const std::string &name, bool enabled) override;
    bool moveMod(const std::string &name, int direction) override;
    void reloadMods() override;
    void remountMods() override;
    bool saveMods() const override;
    const std::filesystem::path &modsRoot() const override;
    const std::filesystem::path &modsFile() const override;

    ModuleSaveRules moduleSaveRules(const std::string &module) override;
    std::vector<std::string> saveGroupModules(int group) override;

private:
    GameID _gameId;
    const std::filesystem::path &_gamePath;
    OdysseyResourceRoots _odysseyRoots;
    const graphics::GraphicsOptions &_graphicsOpt;
    IResources &_resources;
    IResources &_auxResources;
    ITwoDAs &_twoDas;
    std::filesystem::path _modsRoot;
    std::filesystem::path _modsFile;
    graphics::MaterialOverrides *_materialOverrides {nullptr};

    ModSettings _mods;
    /// Files below each mod folder, by mod name; filled on demand.
    mutable std::map<std::string, std::vector<std::string>> _modFiles;
    /// Mount errors keyed by mod name from the most recent mountMods() pass.
    std::map<std::string, std::string> _modErrors;

    std::unique_ptr<SaveSessionState> _saveSession;

    bool bucketed() const { return usesBucketedLookup(_gameId); }

    /// The given bucket, or nothing when this game is not activated. A list is
    /// homogeneous, so a game either places every source or places none.
    std::optional<ResourceSourceBucket> bucketOf(ResourceSourceBucket bucket) const;

    void loadGlobalResources();
    void loadAuxiliaryResources();
    void loadStreamResources();
    void loadK1StreamResources();
    void loadRimsDirectory();
    void loadGlobalRimResource();
    void loadOverrideTexturesResource();
    void loadTexturePackResources();
    void loadPlayerSupportResource();
    void loadK1GlobalResources();
    void loadLiveResources();
    void loadMods();
    void mountMods();
    void reloadMaterialOverrides();
    void scanMods();
    const std::map<std::string, std::vector<std::string>> &modFiles() const;
    std::vector<std::string> modFolders() const;
    ModEntry *findMod(const std::string &name);
    std::unique_ptr<SaveSessionState> buildSaveSession(std::string_view name);
    std::unique_ptr<SaveSessionState> buildSaveSession(const SaveSlotDescriptor &slot);
    void commitSaveSession(std::unique_ptr<SaveSessionState> candidate);

    std::unique_ptr<PreparedModuleLoad> planModuleLoad(
        const std::string &name,
        std::shared_ptr<const SaveWorkingState> workingState);
    /** Mounts the candidate's plan into a list: the game's at a commit, a detached one while preparing. */
    ModuleMountReport mountModuleLoad(
        IResources &resources,
        const PreparedModuleLoad &candidate);
    void logModuleMount(
        const PreparedModuleLoad &candidate,
        const ModuleMountReport &report) const;

    std::vector<ModuleSearchRoot> moduleSearchRoots();
    void addStagedModuleSources(
        const std::string &moduleRoot,
        const std::shared_ptr<const SaveWorkingState> &workingState,
        RuntimeModuleSourceIndex &index);

};

} // namespace resource

} // namespace reone
