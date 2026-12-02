/*
 * Copyright (c) 2026 The reone project contributors
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 */

#include <gtest/gtest.h>

#include <gmock/gmock.h>

#include "../fixtures/engine.h"

#include "reone/game/game.h"
#include "reone/game/gui/crafting.h"
#include "reone/game/minigame.h"
#include "reone/game/object/item.h"
#include "reone/game/party.h"
#include "reone/game/script/routines.h"
#include "reone/gui/control/button.h"
#include "reone/gui/control/listbox.h"
#include "reone/input/event.h"
#include "reone/resource/2da.h"
#include "reone/resource/gff.h"
#include "reone/resource/types.h"
#include "reone/script/executioncontext.h"
#include "reone/script/variable.h"
#include "reone/game/minigameview.h"
#include "reone/game/object/area.h"
#include "reone/game/object/creature.h"
#include "reone/graphics/animation.h"
#include "reone/graphics/model.h"
#include "reone/graphics/modelnode.h"
#include "reone/graphics/types.h"

using namespace reone;
using namespace reone::game;
using namespace reone::graphics;

namespace {

constexpr float kEpsilon = 1e-3f;

// Where the track model is placed in the area (its LYT position).
const glm::vec3 kPlacement(1000.0f, 2000.0f, 10.0f);

// The hook's parent sits 1 unit up in the model; the hook rests 5 units along
// X from it, turned 30 degrees.
const glm::vec3 kHookParentRest(0.0f, 0.0f, 1.0f);
const glm::vec3 kHookRest(5.0f, 0.0f, 0.0f);
const glm::quat kHookRestOrientation(glm::angleAxis(glm::radians(30.0f), glm::vec3(0.0f, 0.0f, 1.0f)));

// The "track" animation: 4 seconds, the hook moving from 10 units behind its
// rest position to 90 ahead, then 50 to the side while turning 90 degrees.
constexpr float kTrackLength = 4.0f;

glm::quat yaw(float degrees) {
    return glm::angleAxis(glm::radians(degrees), glm::vec3(0.0f, 0.0f, 1.0f));
}

// A track model built the way the MDL reader builds one: a root, the hook's
// parent and the "modelhook" node, plus a "track" animation with position and
// orientation keys on the hook. withAnimation false leaves the animation out.
std::shared_ptr<Model> makeTrackModel(bool withAnimation = true, bool withHook = true) {
    auto root = std::make_shared<ModelNode>(0, "trk_root", glm::vec3(0.0f), glm::quat(1.0f, 0.0f, 0.0f, 0.0f), true);
    auto base = std::make_shared<ModelNode>(1, "trk_base", kHookParentRest, glm::quat(1.0f, 0.0f, 0.0f, 0.0f), true, root.get());
    root->addChild(base);
    if (withHook) {
        auto hook = std::make_shared<ModelNode>(2, "modelhook", kHookRest, kHookRestOrientation, true, base.get());
        base->addChild(hook);
    }

    std::vector<std::shared_ptr<Animation>> animations;
    if (withAnimation) {
        auto animRoot = std::make_shared<ModelNode>(0, "trk_root", glm::vec3(0.0f), glm::quat(1.0f, 0.0f, 0.0f, 0.0f), true);
        auto animHook = std::make_shared<ModelNode>(2, "modelhook", glm::vec3(0.0f), glm::quat(1.0f, 0.0f, 0.0f, 0.0f), true, animRoot.get());
        // Keys added out of order: the track sorts them.
        auto &positions = animHook->vectorTracks()[ControllerTypes::position];
        positions.add(2.0f, glm::vec3(0.0f, 90.0f, 0.0f));
        positions.add(0.0f, glm::vec3(0.0f, -10.0f, 0.0f));
        positions.add(4.0f, glm::vec3(50.0f, 90.0f, 0.0f));
        auto &orientations = animHook->quaternionTracks()[ControllerTypes::orientation];
        orientations.add(0.0f, yaw(0.0f));
        orientations.add(2.0f, yaw(0.0f));
        orientations.add(4.0f, yaw(90.0f));
        animRoot->addChild(animHook);
        animations.push_back(std::make_shared<Animation>("track", kTrackLength, 0.0f, "trk_root", animRoot, std::vector<Animation::Event>()));
    }
    return std::make_shared<Model>("trk_test", 0, root, animations, "", 1.0f);
}

// World position of the hook at rest, with the animation's position offset.
glm::vec3 hookWorld(const glm::vec3 &animOffset) {
    return kPlacement + kHookParentRest + kHookRest + animOffset;
}

glm::vec3 translationOf(const glm::mat4 &m) {
    return glm::vec3(m[3]);
}

glm::vec3 forwardOf(const glm::mat4 &m) {
    return glm::normalize(glm::mat3(m) * glm::vec3(0.0f, 1.0f, 0.0f));
}

void expectNear(const glm::vec3 &expected, const glm::vec3 &actual) {
    EXPECT_NEAR(expected.x, actual.x, kEpsilon);
    EXPECT_NEAR(expected.y, actual.y, kEpsilon);
    EXPECT_NEAR(expected.z, actual.z, kEpsilon);
}

glm::vec3 yawForward(float degrees) {
    return glm::vec3(-glm::sin(glm::radians(degrees)), glm::cos(glm::radians(degrees)), 0.0f);
}

MinigameSpec makeSwoopSpec(int numLoops) {
    MinigameSpec spec;
    spec.type = MinigameType::SwoopRace;
    spec.movementPerSec = 100.0f;
    spec.lateralAccel = 300.0f;
    spec.player.numLoops = numLoops;
    return spec;
}

// The hook's rest pose in the world.
const glm::vec3 kRestStart(hookWorld(glm::vec3(0.0f)));

class NullHost : public IMinigameHost {
public:
    void runScript(const std::string &resRef, uint32_t callerId) override {}
};

// The bike rides the player's track at speed 100, the authored rate.
struct SwoopRaceFixture : testing::Test {
    NullHost host;
    MinigameSession session {host};

    void startOnTrack(int numLoops) {
        auto track = buildMinigameTrack(*makeTrackModel(), kPlacement);
        ASSERT_TRUE(track.has_value());
        session.load(makeSwoopSpec(numLoops), std::move(*track), {}, {});
        session.setPlayerSpeed(100.0f);
        session.setPlayerMaxSpeed(100.0f);
        session.start();
    }

    const MinigameActor &bike() const { return *session.player(); }

    // Whether a track with no loops left has played to its end.
    bool trackEnded() const { return bike().trackTime >= bike().track.length(); }
};

} // namespace

TEST(MinigameTrack, the_hook_follows_the_track_animation_keys) {
    auto track = buildMinigameTrack(*makeTrackModel(), kPlacement);

    ASSERT_TRUE(track.has_value());
    EXPECT_FLOAT_EQ(track->length(), kTrackLength);

    // On a key: the key's offset from the rest position, the key's orientation
    // in place of the rest orientation.
    expectNear(hookWorld(glm::vec3(0.0f, -10.0f, 0.0f)), translationOf(track->hookAt(0.0f)));
    expectNear(yawForward(0.0f), forwardOf(track->hookAt(0.0f)));
    expectNear(hookWorld(glm::vec3(0.0f, 90.0f, 0.0f)), translationOf(track->hookAt(2.0f)));

    // Between keys: positions mix and orientations slerp.
    expectNear(hookWorld(glm::vec3(0.0f, 40.0f, 0.0f)), translationOf(track->hookAt(1.0f)));
    expectNear(hookWorld(glm::vec3(25.0f, 90.0f, 0.0f)), translationOf(track->hookAt(3.0f)));
    expectNear(yawForward(45.0f), forwardOf(track->hookAt(3.0f)));
}

TEST(MinigameTrack, the_hook_holds_the_last_key_at_and_past_the_end) {
    auto track = buildMinigameTrack(*makeTrackModel(), kPlacement);

    ASSERT_TRUE(track.has_value());
    for (float time : {4.0f, 4.5f, 10.0f}) {
        expectNear(hookWorld(glm::vec3(50.0f, 90.0f, 0.0f)), translationOf(track->hookAt(time)));
        expectNear(yawForward(90.0f), forwardOf(track->hookAt(time)));
    }
    // Before the first key: the first key.
    expectNear(hookWorld(glm::vec3(0.0f, -10.0f, 0.0f)), translationOf(track->hookAt(-1.0f)));
}

TEST(MinigameTrack, a_model_without_a_track_animation_gives_a_still_hook_at_rest) {
    auto track = buildMinigameTrack(*makeTrackModel(false), kPlacement);

    ASSERT_TRUE(track.has_value());
    EXPECT_FLOAT_EQ(track->length(), 0.0f);
    expectNear(kRestStart, translationOf(track->hookAt(0.0f)));
    expectNear(kRestStart, translationOf(track->hookAt(3.0f)));
    expectNear(yawForward(30.0f), forwardOf(track->hookAt(3.0f)));
}

TEST(MinigameTrack, a_model_without_a_modelhook_gives_no_track) {
    EXPECT_FALSE(buildMinigameTrack(*makeTrackModel(true, false), kPlacement).has_value());
}

TEST_F(SwoopRaceFixture, the_bike_starts_on_the_first_track_key_not_the_rest_pose) {
    startOnTrack(0);

    expectNear(hookWorld(glm::vec3(0.0f, -10.0f, 0.0f)), bike().position);
    expectNear(yawForward(0.0f), forwardOf(bike().hook));
}

TEST_F(SwoopRaceFixture, the_bike_rides_the_track_at_speed_over_one_hundred) {
    startOnTrack(0);

    session.update(3.0f, MinigameInput());
    EXPECT_NEAR(session.playerSpeed(), 100.0f, kEpsilon);
    EXPECT_NEAR(bike().trackTime, 3.0f, kEpsilon);
    expectNear(hookWorld(glm::vec3(25.0f, 90.0f, 0.0f)), bike().position);
    expectNear(yawForward(45.0f), forwardOf(bike().hook));

    session.update(0.5f, MinigameInput());
    EXPECT_NEAR(bike().trackTime, 3.5f, kEpsilon);
    expectNear(hookWorld(glm::vec3(37.5f, 90.0f, 0.0f)), bike().position);
    EXPECT_FALSE(trackEnded());
}

TEST_F(SwoopRaceFixture, the_bike_stops_at_the_end_of_a_track_without_loops) {
    startOnTrack(0);

    session.update(3.0f, MinigameInput());
    session.update(1.5f, MinigameInput());

    EXPECT_TRUE(trackEnded());
    EXPECT_FLOAT_EQ(bike().trackTime, kTrackLength);
    expectNear(hookWorld(glm::vec3(50.0f, 90.0f, 0.0f)), bike().position);

    session.update(5.0f, MinigameInput());
    EXPECT_FLOAT_EQ(bike().trackTime, kTrackLength);
    expectNear(hookWorld(glm::vec3(50.0f, 90.0f, 0.0f)), bike().position);
}

TEST_F(SwoopRaceFixture, a_track_with_negative_loops_wraps_forever) {
    startOnTrack(-1);

    session.update(3.0f, MinigameInput());
    session.update(2.0f, MinigameInput());

    EXPECT_FALSE(trackEnded());
    EXPECT_NEAR(bike().trackTime, 1.0f, kEpsilon);
    expectNear(hookWorld(glm::vec3(0.0f, 40.0f, 0.0f)), bike().position);
}

TEST_F(SwoopRaceFixture, a_track_with_two_loops_plays_twice_then_stops) {
    startOnTrack(2);

    session.update(3.0f, MinigameInput());
    session.update(2.0f, MinigameInput()); // into the second play
    EXPECT_FALSE(trackEnded());
    EXPECT_NEAR(bike().trackTime, 1.0f, kEpsilon);

    session.update(3.5f, MinigameInput()); // past the end of the second play
    EXPECT_TRUE(trackEnded());
    EXPECT_FLOAT_EQ(bike().trackTime, kTrackLength);
}

TEST_F(SwoopRaceFixture, the_bike_strafes_along_the_hook_x_axis) {
    startOnTrack(0);
    session.setTunnelPos(glm::vec3(50.0f, 0.0f, 0.0f));
    session.setTunnelNeg(glm::vec3(-50.0f, 0.0f, 0.0f));
    session.update(3.0f, MinigameInput());
    session.update(1.5f, MinigameInput()); // at the end, the hook turned 90 degrees

    MinigameInput right;
    right.steer = 1.0f;
    session.update(0.1f, right);

    ASSERT_GT(session.offset().x, 0.0f);
    // The hook's X axis now points along world +Y.
    expectNear(translationOf(bike().hook) + glm::vec3(0.0f, session.offset().x, 0.0f), bike().position);
}

TEST_F(SwoopRaceFixture, without_an_animated_track_the_bike_holds_the_hook_at_rest) {
    auto track = buildMinigameTrack(*makeTrackModel(false), kPlacement);
    ASSERT_TRUE(track.has_value());
    session.load(makeSwoopSpec(0), std::move(*track), {}, {});
    session.setPlayerSpeed(100.0f);
    session.setPlayerMaxSpeed(100.0f);

    session.update(3.0f, MinigameInput());

    expectNear(kRestStart, bike().position);
}

namespace {

// startswooprace is a developer command.
struct SwoopConsoleFixture : testing::Test {
    void SetUp() override {
        engine.options().game.developer = true;
        ON_CALL(engine.sceneModule().graphs(), get(testing::_)).WillByDefault(testing::ReturnRef(sceneGraph));
        game = std::make_unique<Game>(resource::GameID::KotOR, "", engine.options(), engine.services(), console);
        game->initLocalServices();
        TestGameModule::initConsole(*game);
    }

    void TearDown() override {
        game.reset();
        engine.options().game.developer = developerWasEnabled;
    }

    TestEngine &engine {testEngine()};
    bool developerWasEnabled {engine.options().game.developer};
    testing::NiceMock<scene::MockSceneGraph> sceneGraph;
    StubConsole console;
    std::unique_ptr<Game> game;
};

} // namespace

TEST_F(SwoopConsoleFixture, startswooprace_needs_a_module_with_a_swoop_race) {
    ASSERT_TRUE(console.hasCommand("startswooprace"));

    console.execute("startswooprace");
    ASSERT_FALSE(console.lines.empty());
    EXPECT_EQ(console.lines.back(), "swoop: no module loaded");

    TestGameModule::configureModuleSnapshot(*game, game->newArea(), game->newCreature(), "end_m01aa", "end_m01aa");
    console.execute("startswooprace");
    EXPECT_EQ(console.lines.back(), "swoop: current area has no swoop minigame");
    EXPECT_EQ(game->minigameSession(), nullptr);
}

// The clip for a lean: the nearest roll, whose steps are not even. The values
// are the thresholds of the retail bikes' rolls (K1 v_superbike, TSL v_supertrike01).
TEST(MinigameBank, the_clip_is_the_one_with_the_nearest_roll) {
    for (bool tsl : {false, true}) {
        EXPECT_EQ(minigameBankAnimation(0.0f, tsl), "Ready_01");
        EXPECT_EQ(minigameBankAnimation(0.015f, tsl), "Ready_01");
        EXPECT_EQ(minigameBankAnimation(0.035f, tsl), "BankR_01");
        EXPECT_EQ(minigameBankAnimation(-0.035f, tsl), "BankL_01");
        EXPECT_EQ(minigameBankAnimation(1.0f, tsl), "BankR_10");
        EXPECT_EQ(minigameBankAnimation(-1.0f, tsl), "BankL_10");
        EXPECT_EQ(minigameBankAnimation(3.0f, tsl), "BankR_10");
        // Even steps would give 8 here; the clips bunch up toward the end.
        EXPECT_EQ(minigameBankAnimation(0.75f, tsl), "BankR_07");
        EXPECT_EQ(minigameBankAnimation(0.80f, tsl), "BankR_08");
        EXPECT_EQ(minigameBankAnimation(0.95f, tsl), "BankR_09");
        EXPECT_EQ(minigameBankAnimation(0.98f, tsl), "BankR_10");
        EXPECT_EQ(minigameBankAnimation(-0.30f, tsl), "BankL_03");
        EXPECT_EQ(minigameBankAnimation(-0.31f, tsl), "BankL_04");
    }
    // The two bikes' first clips differ a little: 0.025 of a full lean is 0.29 degrees.
    EXPECT_EQ(minigameBankAnimation(0.025f, false), "BankR_01");
    EXPECT_EQ(minigameBankAnimation(0.025f, true), "Ready_01");
}

namespace {

std::shared_ptr<resource::Gff> makeGuiExtent(int left, int top, int width, int height) {
    return resource::Gff::Builder()
        .field(resource::Gff::Field::newInt("LEFT", left))
        .field(resource::Gff::Field::newInt("TOP", top))
        .field(resource::Gff::Field::newInt("WIDTH", width))
        .field(resource::Gff::Field::newInt("HEIGHT", height))
        .build();
}

std::shared_ptr<resource::Gff> makeGuiControl(gui::ControlType type, const std::string &tag, int id, int x, int y, int w, int h) {
    auto builder = resource::Gff::Builder()
                       .field(resource::Gff::Field::newInt("CONTROLTYPE", static_cast<int>(type)))
                       .field(resource::Gff::Field::newCExoString("TAG", tag))
                       .field(resource::Gff::Field::newCExoString("Obj_Parent", "ROOT"))
                       .field(resource::Gff::Field::newInt("ID", id))
                       .field(resource::Gff::Field::newStruct("EXTENT", makeGuiExtent(x, y, w, h)));
    if (type == gui::ControlType::ListBox) {
        auto proto = resource::Gff::Builder()
                         .field(resource::Gff::Field::newInt("CONTROLTYPE", static_cast<int>(gui::ControlType::Label)))
                         .field(resource::Gff::Field::newCExoString("TAG", tag + "_PROTO"))
                         .field(resource::Gff::Field::newStruct("EXTENT", makeGuiExtent(0, 0, w, 24)))
                         .build();
        builder.field(resource::Gff::Field::newStruct("PROTOITEM", std::move(proto)));
    }
    return builder.build();
}

std::shared_ptr<resource::Gff> makeSwoopUpGuiGff() {
    std::vector<std::shared_ptr<resource::Gff>> controls;
    int id = 1;
    auto add = [&](gui::ControlType type, const std::string &tag, int x, int y, int w, int h) {
        controls.push_back(makeGuiControl(type, tag, id++, x, y, w, h));
    };
    add(gui::ControlType::Button, "BTN_ASSEMBLE", 106, 407, 185, 33);
    add(gui::ControlType::Button, "BTN_BACK", 403, 415, 73, 24);
    add(gui::ControlType::Button, "BTN_UPGRADE31", 93, 310, 64, 64);
    add(gui::ControlType::Button, "BTN_UPGRADE32", 161, 310, 64, 64);
    add(gui::ControlType::Button, "BTN_UPGRADE33", 229, 310, 64, 64);
    add(gui::ControlType::Label, "LBL_UPGRADE31", 93, 310, 64, 64);
    add(gui::ControlType::Label, "LBL_UPGRADE32", 161, 310, 64, 64);
    add(gui::ControlType::Label, "LBL_UPGRADE33", 229, 310, 64, 64);
    add(gui::ControlType::Label, "LBL_TITLE", 179, 42, 280, 26);
    add(gui::ControlType::Label, "LBL_SLOTNAME", 60, 66, 265, 25);
    add(gui::ControlType::Label, "LBL_PROPERTY", 60, 122, 265, 187);
    add(gui::ControlType::Label, "LBL_UPGRADES", 60, 94, 199, 25);
    add(gui::ControlType::Label, "LBL_UPGRADE_COUNT", 262, 94, 63, 25);
    add(gui::ControlType::Label, "LBL_DESCBG", 327, 65, 257, 245);
    add(gui::ControlType::Label, "3D_MODEL", 320, 312, 249, 92);
    add(gui::ControlType::ListBox, "LB_DESC", 332, 69, 253, 237);
    add(gui::ControlType::ListBox, "LB_ITEMS", 60, 66, 265, 338);
    return resource::Gff::Builder()
        .field(resource::Gff::Field::newInt("CONTROLTYPE", static_cast<int>(gui::ControlType::Panel)))
        .field(resource::Gff::Field::newCExoString("TAG", "ROOT"))
        .field(resource::Gff::Field::newStruct("EXTENT", makeGuiExtent(0, 0, 640, 480)))
        .field(resource::Gff::Field::newList("CONTROLS", std::move(controls)))
        .build();
}

std::shared_ptr<resource::Gff> makeSwoopUpgradeItemGff(const std::string &tag, const std::string &name) {
    return resource::Gff::Builder()
        .field(resource::Gff::Field::newResRef("TemplateResRef", tag))
        .field(resource::Gff::Field::newCExoString("Tag", tag))
        .field(resource::Gff::Field::newCExoLocString("LocalizedName", -1, name))
        .field(resource::Gff::Field::newInt("BaseItem", 0))
        .field(resource::Gff::Field::newWord("StackSize", 1))
        .field(resource::Gff::Field::newByte("Identified", 1))
        .build();
}

std::shared_ptr<resource::TwoDA> makeBaseItemsTwoDA() {
    resource::TwoDA::Builder builder;
    builder.columns({"label", "equipableslots", "itemclass", "modeltype", "stacking", "defaultmodel", "defaulticon"});
    builder.row({"Upgrade_Items", "0", "i_upgrade", "0", "99", "i_null", "i_energy"});
    return std::shared_ptr<resource::TwoDA>(builder.build().release());
}

std::shared_ptr<resource::TwoDA> makeSwoopUpgradeTwoDA() {
    resource::TwoDA::Builder builder;
    builder.columns({"label", "template", "level", "group", "desc_strref"});
    builder.row({"g_a_class8001", "g_a_class8001", "0", "0", "0"});
    builder.row({"SwoopEngine02", "s_e_incom", "2", "0", "48570"});
    builder.row({"SwoopAccel02", "s_a_ultra9", "2", "1", "48569"});
    builder.row({"SwoopFrame01", "s_f_reinforce", "1", "2", "48571"});
    return std::shared_ptr<resource::TwoDA>(builder.build().release());
}

script::Variable callRoutine(Routines &routines, const std::string &name, std::vector<script::Variable> args = {}) {
    script::Routine &routine = routines.get(routines.getIndexByName(name));
    script::ExecutionContext execution;
    execution.routines = &routines;
    return routine.invoke(args, execution);
}

} // namespace

TEST(MinigameRoutines, all_eleven_swmg_routines_succeed_without_throwing_outside_session) {
    TestEngine engine;
    engine.init();
    StubConsole console;

    // KotOR exposes the six speed/acceleration routines.
    {
        Game game(resource::GameID::KotOR, "", engine.options(), engine.services(), console);
        Routines routines(resource::GameID::KotOR, &game, &engine.services());
        routines.init();

        EXPECT_NO_THROW(callRoutine(routines, "SWMG_SetPlayerMinSpeed", {script::Variable::ofFloat(10.0f)}));
        EXPECT_FLOAT_EQ(callRoutine(routines, "SWMG_GetPlayerMinSpeed").floatValue, 0.0f);
        EXPECT_NO_THROW(callRoutine(routines, "SWMG_SetPlayerMaxSpeed", {script::Variable::ofFloat(200.0f)}));
        EXPECT_FLOAT_EQ(callRoutine(routines, "SWMG_GetPlayerMaxSpeed").floatValue, 0.0f);
        EXPECT_NO_THROW(callRoutine(routines, "SWMG_SetPlayerAccelerationPerSecond", {script::Variable::ofFloat(15.0f)}));
        EXPECT_FLOAT_EQ(callRoutine(routines, "SWMG_GetPlayerAccelerationPerSecond").floatValue, 0.0f);
    }

    // TSL exposes all eleven routines, including SWMG_GetSwoopUpgrade which reads party state even outside a race.
    {
        Game game(resource::GameID::TSL, "", engine.options(), engine.services(), console);
        game.party().setSwoopUpgrades({2, 3, 4});
        Routines routines(resource::GameID::TSL, &game, &engine.services());
        routines.init();

        EXPECT_NO_THROW(callRoutine(routines, "SWMG_SetPlayerMinSpeed", {script::Variable::ofFloat(10.0f)}));
        EXPECT_FLOAT_EQ(callRoutine(routines, "SWMG_GetPlayerMinSpeed").floatValue, 0.0f);
        EXPECT_NO_THROW(callRoutine(routines, "SWMG_SetPlayerMaxSpeed", {script::Variable::ofFloat(200.0f)}));
        EXPECT_FLOAT_EQ(callRoutine(routines, "SWMG_GetPlayerMaxSpeed").floatValue, 0.0f);
        EXPECT_NO_THROW(callRoutine(routines, "SWMG_SetPlayerAccelerationPerSecond", {script::Variable::ofFloat(15.0f)}));
        EXPECT_FLOAT_EQ(callRoutine(routines, "SWMG_GetPlayerAccelerationPerSecond").floatValue, 0.0f);
        EXPECT_EQ(callRoutine(routines, "SWMG_GetSwoopUpgrade", {script::Variable::ofInt(0)}).intValue, 2);
        EXPECT_EQ(callRoutine(routines, "SWMG_GetSwoopUpgrade", {script::Variable::ofInt(1)}).intValue, 3);
        EXPECT_EQ(callRoutine(routines, "SWMG_GetSwoopUpgrade", {script::Variable::ofInt(2)}).intValue, 4);
        EXPECT_EQ(callRoutine(routines, "SWMG_GetSwoopUpgrade", {script::Variable::ofInt(-1)}).intValue, 0);
        EXPECT_EQ(callRoutine(routines, "SWMG_GetSwoopUpgrade", {script::Variable::ofInt(3)}).intValue, 0);
        EXPECT_EQ(callRoutine(routines, "SWMG_GetTrackPosition", {script::Variable::ofObject(script::kObjectInvalid)}).vecValue, glm::vec3(0.0f));
        EXPECT_EQ(callRoutine(routines, "SWMG_SetFollowerPosition", {script::Variable::ofVector(glm::vec3(1.0f, 2.0f, 3.0f))}).vecValue, glm::vec3(0.0f));
        EXPECT_NO_THROW(callRoutine(routines, "SWMG_SetJumpSpeed", {script::Variable::ofFloat(30.0f)}));
        EXPECT_NO_THROW(callRoutine(routines, "SWMG_PlayerApplyForce", {script::Variable::ofVector(glm::vec3(30.0f, 0.0f, 0.0f))}));
    }
}

TEST(SwoopUpgradeScreen, show_swoop_upgrade_screen_installs_cancels_and_commits_upgrades) {
    testing::NiceMock<scene::MockSceneGraph> sceneGraph;
    auto swoopGuiGff = makeSwoopUpGuiGff();
    auto swoopTwoDA = makeSwoopUpgradeTwoDA();
    auto baseItemsTwoDA = makeBaseItemsTwoDA();
    auto engineUti = makeSwoopUpgradeItemGff("s_e_incom", "Incom Engine");
    auto accelUti = makeSwoopUpgradeItemGff("s_a_ultra9", "Ultra-9 Accelerator");

    TestEngine engine;
    engine.init();
    ON_CALL(engine.sceneModule().graphs(), get(testing::_)).WillByDefault(testing::ReturnRef(sceneGraph));

    gui::GUIClock clock;
    gui::Tooltip tooltip(engine.options().graphics);
    ON_CALL(engine.guiModule().guis(), get("swoopup_p", testing::_))
        .WillByDefault(testing::Invoke([&](const std::string &, std::function<void(gui::IGUI &)> preload) -> std::shared_ptr<gui::IGUI> {
            auto gui = std::make_shared<gui::GUI>(
                engine.options().graphics,
                engine.sceneModule().graphs(),
                engine.graphicsModule().services(),
                engine.resourceModule().services(),
                clock,
                tooltip);
            if (preload) {
                preload(*gui);
            }
            gui->load(*swoopGuiGff);
            return gui;
        }));
    ON_CALL(engine.resourceModule().gffs(), get("s_e_incom", resource::ResType::Uti)).WillByDefault(testing::Return(engineUti));
    ON_CALL(engine.resourceModule().gffs(), get("s_a_ultra9", resource::ResType::Uti)).WillByDefault(testing::Return(accelUti));
    ON_CALL(engine.resourceModule().twoDas(), get(std::string("baseitems"))).WillByDefault(testing::Return(baseItemsTwoDA));
    ON_CALL(engine.resourceModule().twoDas(), get(std::string("swoopupgrade"))).WillByDefault(testing::Return(swoopTwoDA));

    StubConsole console;
    Game game(resource::GameID::TSL, "", engine.options(), engine.services(), console);
    game.initLocalServices();
    auto leader = game.newCreature();
    game.party().addMember(kNpcPlayer, leader);
    game.party().setPlayer(leader);

    leader->addItem(game.newItemFromBlueprint("s_e_incom"));
    leader->addItem(game.newItemFromBlueprint("s_a_ultra9"));
    TestGameModule::setCurrentScreen(game, static_cast<int>(Game::Screen::InGame));

    Routines routines(resource::GameID::TSL, &game, &engine.services());
    routines.init();

    // Open via script routine 785 (ShowSwoopUpgradeScreen).
    ASSERT_NO_THROW(callRoutine(routines, "ShowSwoopUpgradeScreen"));
    EXPECT_EQ(game.currentScreen(), Game::Screen::SwoopUpgrade);
    EXPECT_TRUE(game.hasModalPanel());
    EXPECT_TRUE(game.holdsConversation());
    ASSERT_NE(game.swoopUpgradePanel(), nullptr);

    auto *panel = game.swoopUpgradePanel();
    auto clickEnter = [&]() {
        panel->handle(input::Event::newKeyDown(input::KeyEvent {true, input::KeyCode::Return, 0, false}));
    };
    auto pressEscape = [&]() {
        panel->handle(input::Event::newKeyDown(input::KeyEvent {true, input::KeyCode::Escape, 0, false}));
    };
    auto pressDown = [&]() {
        panel->handle(input::Event::newKeyDown(input::KeyEvent {true, input::KeyCode::Down, 0, false}));
    };

    // Slot 0 (Engine) holds keyboard on open: Enter opens candidate list, Down selects s_e_incom, Enter installs it.
    clickEnter();
    pressDown();
    clickEnter();
    EXPECT_EQ(panel->pendingUpgrades()[0], 2u);
    EXPECT_EQ(leader->getItemByTag("s_e_incom"), nullptr);

    // Cancel via Escape restores both party swoop upgrades and inventory.
    pressEscape();
    EXPECT_EQ(game.currentScreen(), Game::Screen::InGame);
    EXPECT_EQ(callRoutine(routines, "SWMG_GetSwoopUpgrade", {script::Variable::ofInt(0)}).intValue, 0);
    EXPECT_NE(leader->getItemByTag("s_e_incom"), nullptr);

    // Reopen, install Engine L2 and Accelerator L2, and commit via BTN_ASSEMBLE.
    ASSERT_NO_THROW(callRoutine(routines, "ShowSwoopUpgradeScreen"));
    ASSERT_EQ(game.currentScreen(), Game::Screen::SwoopUpgrade);
    panel = game.swoopUpgradePanel();
    // Install slot 0 (Engine -> s_e_incom, level 2)
    clickEnter();
    pressDown();
    clickEnter();
    // Click slot 1 (Accelerator -> s_a_ultra9, level 2)
    panel->clickControl("BTN_UPGRADE32");
    pressDown();
    clickEnter();
    EXPECT_EQ(panel->pendingUpgrades()[0], 2u);
    EXPECT_EQ(panel->pendingUpgrades()[1], 2u);

    panel->clickControl("BTN_ASSEMBLE");
    EXPECT_EQ(game.currentScreen(), Game::Screen::InGame);
    EXPECT_EQ(callRoutine(routines, "SWMG_GetSwoopUpgrade", {script::Variable::ofInt(0)}).intValue, 2);
    EXPECT_EQ(callRoutine(routines, "SWMG_GetSwoopUpgrade", {script::Variable::ofInt(1)}).intValue, 2);
    EXPECT_EQ(callRoutine(routines, "SWMG_GetSwoopUpgrade", {script::Variable::ofInt(2)}).intValue, 0);
    EXPECT_EQ(leader->getItemByTag("s_e_incom"), nullptr);
    EXPECT_EQ(leader->getItemByTag("s_a_ultra9"), nullptr);

    // Reopen, uninstall Engine back to None (entry 0), assemble -> returns s_e_incom to inventory.
    ASSERT_NO_THROW(callRoutine(routines, "ShowSwoopUpgradeScreen"));
    panel = game.swoopUpgradePanel();
    clickEnter(); // opens Engine list, entry 0 ("None") is selected by default
    clickEnter(); // picks None
    panel->clickControl("BTN_ASSEMBLE");
    EXPECT_EQ(game.currentScreen(), Game::Screen::InGame);
    EXPECT_EQ(callRoutine(routines, "SWMG_GetSwoopUpgrade", {script::Variable::ofInt(0)}).intValue, 0);
    EXPECT_EQ(callRoutine(routines, "SWMG_GetSwoopUpgrade", {script::Variable::ofInt(1)}).intValue, 2);
    EXPECT_NE(leader->getItemByTag("s_e_incom"), nullptr);
}
