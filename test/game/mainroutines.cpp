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

#include "../fixtures/engine.h"
#include "reone/game/game.h"
#include "reone/game/object/creature.h"
#include "reone/game/party.h"
#include "reone/game/script/routines.h"
#include "reone/game/types.h"
#include "reone/resource/types.h"
#include "reone/script/executioncontext.h"
#include "reone/script/variable.h"

using namespace reone;
using namespace reone::game;
using namespace reone::resource;
using namespace reone::script;

namespace {

class MainRoutineHarness : boost::noncopyable {
public:
    MainRoutineHarness(GameID gameId) :
        _game(gameId, "", testEngine().options(), testEngine().services(), _console),
        _routines(gameId, &_game, &testEngine().services()) {

        _routines.init();
    }

    Variable call(const std::string &name, std::vector<Variable> args = {}) {
        Routine &routine = _routines.get(_routines.getIndexByName(name));
        ExecutionContext execution;
        execution.routines = &_routines;
        return routine.invoke(args, execution);
    }

    Game &game() { return _game; }

private:
    StubConsole _console;
    Game _game;
    Routines _routines;
};

} // namespace

TEST(MainRoutines, get_last_respawn_button_presser_returns_leader_or_invalid) {
    for (auto gameId : {GameID::KotOR, GameID::TSL}) {
        MainRoutineHarness harness(gameId);

        Variable empty = harness.call("GetLastRespawnButtonPresser");
        EXPECT_EQ(VariableType::Object, empty.type);
        EXPECT_EQ(kObjectInvalid, empty.objectId);

        auto leader = harness.game().newCreature();
        harness.game().party().addMember(kNpcPlayer, leader);
        harness.game().party().setPlayer(leader);

        Variable active = harness.call("GetLastRespawnButtonPresser");
        EXPECT_EQ(VariableType::Object, active.type);
        EXPECT_EQ(leader->id(), active.objectId);
    }
}

TEST(MainRoutines, show_demo_screen_is_ignored_without_throwing) {
    MainRoutineHarness harness(GameID::TSL);

    Variable result = harness.call("ShowDemoScreen", {
        Variable::ofString("demo_tex"),
        Variable::ofInt(5),
        Variable::ofInt(-1),
        Variable::ofInt(0),
        Variable::ofInt(0),
    });

    EXPECT_EQ(VariableType::Int, result.type);
    EXPECT_EQ(0, result.intValue);
}

TEST(MainRoutines, set_input_class_is_ignored_without_throwing) {
    MainRoutineHarness harness(GameID::TSL);

    Variable result = harness.call("SetInputClass", {Variable::ofInt(1)});

    EXPECT_EQ(VariableType::Void, result.type);
}
