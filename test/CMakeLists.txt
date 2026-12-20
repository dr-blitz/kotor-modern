# Copyright (c) 2020-2023 The reone project contributors

# This program is free software: you can redistribute it and/or modify
# it under the terms of the GNU General Public License as published by
# the Free Software Foundation, either version 3 of the License, or
# (at your option) any later version.

# This program is distributed in the hope that it will be useful,
# but WITHOUT ANY WARRANTY; without even the implied warranty of
# MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
# GNU General Public License for more details.

# You should have received a copy of the GNU General Public License
# along with this program.  If not, see <https://www.gnu.org/licenses/>.

if(MSVC)
    find_package(GTest CONFIG REQUIRED)
else()
    find_package(GTest REQUIRED)
endif()

set(TESTS_SOURCE_DIR ${CMAKE_SOURCE_DIR}/test)

set(TESTS_HEADERS
    ${TESTS_SOURCE_DIR}/checkutil.h
    ${TESTS_SOURCE_DIR}/fixtures/archive.h
    ${TESTS_SOURCE_DIR}/fixtures/audio.h
    ${TESTS_SOURCE_DIR}/fixtures/data.h
    ${TESTS_SOURCE_DIR}/fixtures/engine.h
    ${TESTS_SOURCE_DIR}/fixtures/game.h
    ${TESTS_SOURCE_DIR}/fixtures/graphics.h
    ${TESTS_SOURCE_DIR}/fixtures/gui.h
    ${TESTS_SOURCE_DIR}/fixtures/itempresentation.h
    ${TESTS_SOURCE_DIR}/fixtures/movie.h
    ${TESTS_SOURCE_DIR}/fixtures/resource.h
    ${TESTS_SOURCE_DIR}/fixtures/scene.h
    ${TESTS_SOURCE_DIR}/fixtures/script.h
    ${TESTS_SOURCE_DIR}/fixtures/system.h)

set(TESTS_SOURCES
    ${TESTS_SOURCE_DIR}/audio/arbiter.cpp
    ${TESTS_SOURCE_DIR}/audio/context.cpp
    ${TESTS_SOURCE_DIR}/audio/mixer.cpp
    ${TESTS_SOURCE_DIR}/audio/format/wavreader.cpp
    ${TESTS_SOURCE_DIR}/fixtures/audio.cpp
    ${TESTS_SOURCE_DIR}/fixtures/engine.cpp
    ${TESTS_SOURCE_DIR}/fixtures/game.cpp
    ${TESTS_SOURCE_DIR}/fixtures/graphics.cpp
    ${TESTS_SOURCE_DIR}/fixtures/gui.cpp
    ${TESTS_SOURCE_DIR}/fixtures/movie.cpp
    ${TESTS_SOURCE_DIR}/fixtures/resource.cpp
    ${TESTS_SOURCE_DIR}/fixtures/scene.cpp
    ${TESTS_SOURCE_DIR}/fixtures/script.cpp
    ${TESTS_SOURCE_DIR}/game/action.cpp
    ${TESTS_SOURCE_DIR}/game/actionactor.cpp
    ${TESTS_SOURCE_DIR}/game/area.cpp
    ${TESTS_SOURCE_DIR}/game/assigncommand.cpp
    ${TESTS_SOURCE_DIR}/game/avoidance.cpp
    ${TESTS_SOURCE_DIR}/game/chargenpoints.cpp
    ${TESTS_SOURCE_DIR}/game/cheats.cpp
    ${TESTS_SOURCE_DIR}/game/classselect.cpp
    ${TESTS_SOURCE_DIR}/game/console.cpp
    ${TESTS_SOURCE_DIR}/game/d20/class.cpp
    ${TESTS_SOURCE_DIR}/game/d20/recommended.cpp
    ${TESTS_SOURCE_DIR}/game/d20/skills.cpp
    ${TESTS_SOURCE_DIR}/game/d20/spells.cpp
    ${TESTS_SOURCE_DIR}/game/conversation.cpp
    ${TESTS_SOURCE_DIR}/game/computer.cpp
    ${TESTS_SOURCE_DIR}/game/globalnumber.cpp
    ${TESTS_SOURCE_DIR}/game/iconselection.cpp
    ${TESTS_SOURCE_DIR}/game/mainmenu.cpp
    ${TESTS_SOURCE_DIR}/game/mainroutines.cpp
    ${TESTS_SOURCE_DIR}/game/globalfade.cpp
    ${TESTS_SOURCE_DIR}/game/hudinput.cpp
    ${TESTS_SOURCE_DIR}/game/interaction.cpp
    ${TESTS_SOURCE_DIR}/game/itempossession.cpp
    ${TESTS_SOURCE_DIR}/game/inventorydisturbed.cpp
    ${TESTS_SOURCE_DIR}/game/equipmentoperation.cpp
    ${TESTS_SOURCE_DIR}/game/equipmentweaponsetlabels.cpp
    ${TESTS_SOURCE_DIR}/game/k1partyarrowmenus.cpp
    ${TESTS_SOURCE_DIR}/game/effect.cpp
    ${TESTS_SOURCE_DIR}/game/entrylifecycle.cpp
    ${TESTS_SOURCE_DIR}/game/galaxymap.cpp
    ${TESTS_SOURCE_DIR}/game/galaxymaproutines.cpp
    ${TESTS_SOURCE_DIR}/game/soundobject.cpp
    ${TESTS_SOURCE_DIR}/game/partycontrol.cpp
    ${TESTS_SOURCE_DIR}/game/galaxymapstate.cpp
    ${TESTS_SOURCE_DIR}/game/inventoryroutines.cpp
    ${TESTS_SOURCE_DIR}/game/worldtime.cpp
    ${TESTS_SOURCE_DIR}/game/savedruntime.cpp
    ${TESTS_SOURCE_DIR}/game/saveprovenance.cpp
    ${TESTS_SOURCE_DIR}/game/savedsituation.cpp
    ${TESTS_SOURCE_DIR}/game/journal.cpp
    ${TESTS_SOURCE_DIR}/game/listenpattern.cpp
    ${TESTS_SOURCE_DIR}/game/minigame.cpp
    ${TESTS_SOURCE_DIR}/game/minigameview.cpp
    ${TESTS_SOURCE_DIR}/game/minigamesession.cpp
    ${TESTS_SOURCE_DIR}/game/modulename.cpp
    ${TESTS_SOURCE_DIR}/game/modulesnapshot.cpp
    ${TESTS_SOURCE_DIR}/game/loadfromsavegame.cpp
    ${TESTS_SOURCE_DIR}/game/savenpcstate.cpp
    ${TESTS_SOURCE_DIR}/game/savegame.cpp
    ${TESTS_SOURCE_DIR}/game/savedgame.cpp
    ${TESTS_SOURCE_DIR}/game/saveload.cpp
    ${TESTS_SOURCE_DIR}/game/saveslotpublisher.cpp
    ${TESTS_SOURCE_DIR}/game/savewidesnapshot.cpp
    ${TESTS_SOURCE_DIR}/game/object.cpp
    ${TESTS_SOURCE_DIR}/game/options.cpp
    ${TESTS_SOURCE_DIR}/game/runtimesession.cpp
    ${TESTS_SOURCE_DIR}/game/pazaak.cpp
    ${TESTS_SOURCE_DIR}/game/pazaakintegration.cpp
    ${TESTS_SOURCE_DIR}/game/pazaaksession.cpp
    ${TESTS_SOURCE_DIR}/game/presentationpointer.cpp
    ${TESTS_SOURCE_DIR}/game/queryroutines.cpp
    ${TESTS_SOURCE_DIR}/game/partyroutines.cpp
    ${TESTS_SOURCE_DIR}/game/partyselection.cpp
    ${TESTS_SOURCE_DIR}/game/platformroutines.cpp
    ${TESTS_SOURCE_DIR}/game/pathfinder.cpp
    ${TESTS_SOURCE_DIR}/game/reputes.cpp
    ${TESTS_SOURCE_DIR}/game/room.cpp
    ${TESTS_SOURCE_DIR}/game/rostermaterialization.cpp
    ${TESTS_SOURCE_DIR}/game/runscriptvar.cpp
    ${TESTS_SOURCE_DIR}/game/itemmenubacking.cpp
    ${TESTS_SOURCE_DIR}/game/idlecycle.cpp
    ${TESTS_SOURCE_DIR}/game/sharedpresentation.cpp
    ${TESTS_SOURCE_DIR}/game/spitempresentation.cpp
    ${TESTS_SOURCE_DIR}/game/statussummary.cpp
    ${TESTS_SOURCE_DIR}/game/stringroutines.cpp
    ${TESTS_SOURCE_DIR}/game/swooprace.cpp
    ${TESTS_SOURCE_DIR}/game/timingepoch.cpp
    ${TESTS_SOURCE_DIR}/game/transitioncandidate.cpp
    ${TESTS_SOURCE_DIR}/game/turret.cpp
    ${TESTS_SOURCE_DIR}/graphics/aabb.cpp
    ${TESTS_SOURCE_DIR}/graphics/context.cpp
    ${TESTS_SOURCE_DIR}/graphics/dxtutil.cpp
    ${TESTS_SOURCE_DIR}/graphics/framelimiter.cpp
    ${TESTS_SOURCE_DIR}/graphics/materialoverrides.cpp
    ${TESTS_SOURCE_DIR}/graphics/options.cpp
    ${TESTS_SOURCE_DIR}/graphics/rtshadows.cpp
    ${TESTS_SOURCE_DIR}/graphics/taa.cpp
    ${TESTS_SOURCE_DIR}/graphics/format/bwmreader.cpp
    ${TESTS_SOURCE_DIR}/graphics/format/mdlmdxreader.cpp
    ${TESTS_SOURCE_DIR}/graphics/format/tgareader.cpp
    ${TESTS_SOURCE_DIR}/graphics/format/tgawriter.cpp
    ${TESTS_SOURCE_DIR}/graphics/format/tpcreader.cpp
    ${TESTS_SOURCE_DIR}/graphics/shadersemantics.cpp
    ${TESTS_SOURCE_DIR}/graphics/format/txireader.cpp
    ${TESTS_SOURCE_DIR}/graphics/imagequad.cpp
    ${TESTS_SOURCE_DIR}/graphics/keyframetrack.cpp
    ${TESTS_SOURCE_DIR}/graphics/vulkanprobe.cpp
    ${TESTS_SOURCE_DIR}/graphics/walkmesh.cpp
    ${TESTS_SOURCE_DIR}/gui/control/listbox.cpp
    ${TESTS_SOURCE_DIR}/gui/control/imagebutton.cpp
    ${TESTS_SOURCE_DIR}/gui/control/progressbar.cpp
    ${TESTS_SOURCE_DIR}/gui/control/border.cpp
    ${TESTS_SOURCE_DIR}/gui/control/slider.cpp
    ${TESTS_SOURCE_DIR}/gui/controlrender.cpp
    ${TESTS_SOURCE_DIR}/gui/gui.cpp
    ${TESTS_SOURCE_DIR}/gui/guiinput.cpp
    ${TESTS_SOURCE_DIR}/gui/keys.cpp
    ${TESTS_SOURCE_DIR}/gui/textinput.cpp
    ${TESTS_SOURCE_DIR}/gui/tooltip.cpp
    ${TESTS_SOURCE_DIR}/json/gff.cpp
    ${TESTS_SOURCE_DIR}/resource/archivevalidation.cpp
    ${TESTS_SOURCE_DIR}/resource/foldercontainer.cpp
    ${TESTS_SOURCE_DIR}/resource/gameprobe.cpp
    ${TESTS_SOURCE_DIR}/resource/modulediscovery.cpp
    ${TESTS_SOURCE_DIR}/resource/moduleloading.cpp
    ${TESTS_SOURCE_DIR}/resource/modulemount.cpp
    ${TESTS_SOURCE_DIR}/resource/modulepolicy.cpp
    ${TESTS_SOURCE_DIR}/resource/modpatcher.cpp
    ${TESTS_SOURCE_DIR}/resource/modsettings.cpp
    ${TESTS_SOURCE_DIR}/resource/replacements.cpp
    ${TESTS_SOURCE_DIR}/resource/format/2dareader.cpp
    ${TESTS_SOURCE_DIR}/resource/format/2dawriter.cpp
    ${TESTS_SOURCE_DIR}/resource/format/bifreader.cpp
    ${TESTS_SOURCE_DIR}/resource/format/erfreader.cpp
    ${TESTS_SOURCE_DIR}/resource/format/erfwriter.cpp
    ${TESTS_SOURCE_DIR}/resource/format/gffreader.cpp
    ${TESTS_SOURCE_DIR}/resource/format/gffwriter.cpp
    ${TESTS_SOURCE_DIR}/resource/format/keyreader.cpp
    ${TESTS_SOURCE_DIR}/resource/format/rimreader.cpp
    ${TESTS_SOURCE_DIR}/resource/format/rimwriter.cpp
    ${TESTS_SOURCE_DIR}/resource/format/tlkreader.cpp
    ${TESTS_SOURCE_DIR}/resource/format/tlkwriter.cpp
    ${TESTS_SOURCE_DIR}/resource/parser/gvt.cpp
    ${TESTS_SOURCE_DIR}/resource/parser/jrl.cpp
    ${TESTS_SOURCE_DIR}/resource/k1startup.cpp
    ${TESTS_SOURCE_DIR}/resource/lookup.cpp
    ${TESTS_SOURCE_DIR}/resource/provider/2das.cpp
    ${TESTS_SOURCE_DIR}/resource/provider/audioclips.cpp
    ${TESTS_SOURCE_DIR}/resource/provider/dialogs.cpp
    ${TESTS_SOURCE_DIR}/resource/provider/gffs.cpp
    ${TESTS_SOURCE_DIR}/resource/provider/scripts.cpp
    ${TESTS_SOURCE_DIR}/resource/provider/textures.cpp
    ${TESTS_SOURCE_DIR}/resource/2da.cpp
    ${TESTS_SOURCE_DIR}/resource/resources.cpp
    ${TESTS_SOURCE_DIR}/resource/resref.cpp
    ${TESTS_SOURCE_DIR}/resource/saveworkingstate.cpp
    ${TESTS_SOURCE_DIR}/resource/sourcebuckets.cpp
    ${TESTS_SOURCE_DIR}/resource/sourcelifetimes.cpp
    ${TESTS_SOURCE_DIR}/resource/strings.cpp
    ${TESTS_SOURCE_DIR}/scene/dynamiclight.cpp
    ${TESTS_SOURCE_DIR}/scene/emitter.cpp
    ${TESTS_SOURCE_DIR}/scene/graph.cpp
    ${TESTS_SOURCE_DIR}/scene/mesh.cpp
    ${TESTS_SOURCE_DIR}/scene/model.cpp
    ${TESTS_SOURCE_DIR}/scene/lightrank.cpp
    ${TESTS_SOURCE_DIR}/scene/particleutil.cpp
    ${TESTS_SOURCE_DIR}/scene/walk.cpp
    ${TESTS_SOURCE_DIR}/script/format/ncsreader.cpp
    ${TESTS_SOURCE_DIR}/script/format/ncswriter.cpp
    ${TESTS_SOURCE_DIR}/script/virtualmachine.cpp
    ${TESTS_SOURCE_DIR}/system/arrayref.cpp
    ${TESTS_SOURCE_DIR}/system/binaryreader.cpp
    ${TESTS_SOURCE_DIR}/system/binarywriter.cpp
    ${TESTS_SOURCE_DIR}/system/cast.cpp
    ${TESTS_SOURCE_DIR}/system/crashreport.cpp
    ${TESTS_SOURCE_DIR}/system/fileutil.cpp
    ${TESTS_SOURCE_DIR}/system/hexutil.cpp
    ${TESTS_SOURCE_DIR}/system/logger.cpp
    ${TESTS_SOURCE_DIR}/system/lognames.cpp
    ${TESTS_SOURCE_DIR}/system/logspec.cpp
    ${TESTS_SOURCE_DIR}/system/smallset.cpp
    ${TESTS_SOURCE_DIR}/system/smallvector.cpp
    ${TESTS_SOURCE_DIR}/system/stream/fileinput.cpp
    ${TESTS_SOURCE_DIR}/system/stream/fileoutput.cpp
    ${TESTS_SOURCE_DIR}/system/stream/filereader.cpp
    ${TESTS_SOURCE_DIR}/system/stream/memoryinput.cpp
    ${TESTS_SOURCE_DIR}/system/stream/memoryoutput.cpp
    ${TESTS_SOURCE_DIR}/system/stringbuilder.cpp
    ${TESTS_SOURCE_DIR}/system/stringutil.cpp
    ${TESTS_SOURCE_DIR}/system/textbuffer.cpp
    ${TESTS_SOURCE_DIR}/system/textreader.cpp
    ${TESTS_SOURCE_DIR}/system/textwriter.cpp
    ${TESTS_SOURCE_DIR}/system/threadpool.cpp
    ${TESTS_SOURCE_DIR}/system/threadutil.cpp
    ${TESTS_SOURCE_DIR}/system/timer.cpp
    ${TESTS_SOURCE_DIR}/system/unicodeutil.cpp
    ${TESTS_SOURCE_DIR}/tools/lip/audioanalyzer.cpp
    ${TESTS_SOURCE_DIR}/tools/lip/composer.cpp
    ${TESTS_SOURCE_DIR}/tools/script/exprtree.cpp
    ${TESTS_SOURCE_DIR}/tools/script/exprtreeoptimizer.cpp)

add_executable(tests ${TESTS_HEADERS} ${TESTS_SOURCES} ${CLANG_FORMAT_PATH})
set_target_properties(tests PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}$<$<CONFIG:Debug>:/debug>/bin)
target_include_directories(tests PRIVATE ${GTEST_INCLUDE_DIRS})

# Clang keeps template instantiations in the PCH. GCC does not, and builds
# slower with the larger one.
if(CMAKE_CXX_COMPILER_ID MATCHES "Clang")
    target_precompile_headers(tests PRIVATE
        ${CMAKE_SOURCE_DIR}/src/pch.h
        <gtest/gtest.h>
        <gmock/gmock.h>
        ${REONE_INCLUDE_DIR}/reone/game/game.h
        ${TESTS_SOURCE_DIR}/fixtures/engine.h
        ${TESTS_SOURCE_DIR}/fixtures/game.h)
else()
    target_precompile_headers(tests PRIVATE ${CMAKE_SOURCE_DIR}/src/pch.h)
endif()
target_link_libraries(tests PRIVATE tools json GTest::gmock_main OpenAL::OpenAL)

if(MSVC)
    target_compile_options(tests PRIVATE /bigobj)
endif()

add_test(NAME UnitTests COMMAND tests)

# Dependency-free subset for a quick check of the modern-branch logic without the whole suite.
option(REONE_MODERN_TESTS "build the small modern_tests executable" OFF)
if(REONE_MODERN_TESTS)
    if(MSVC)
        set(MODERN_PCH_OPTIONS /FI${CMAKE_SOURCE_DIR}/src/pch.h)
    else()
        set(MODERN_PCH_OPTIONS -include ${CMAKE_SOURCE_DIR}/src/pch.h)
    endif()
    if(WIN32)
        add_executable(crash_probe ${TESTS_SOURCE_DIR}/crash/probe.cpp)
        target_compile_options(crash_probe PRIVATE ${MODERN_PCH_OPTIONS})
        target_link_libraries(crash_probe PRIVATE system)
        set_target_properties(crash_probe PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}$<$<CONFIG:Debug>:/debug>/bin)
    endif()
    add_executable(modern_tests
        ${TESTS_SOURCE_DIR}/graphics/framelimiter.cpp
        ${TESTS_SOURCE_DIR}/graphics/options.cpp
        ${TESTS_SOURCE_DIR}/graphics/rtshadows.cpp
        ${TESTS_SOURCE_DIR}/graphics/vulkanprobe.cpp
        ${TESTS_SOURCE_DIR}/graphics/velocity.cpp
        ${TESTS_SOURCE_DIR}/graphics/jitter.cpp
        ${TESTS_SOURCE_DIR}/graphics/taa.cpp
        ${TESTS_SOURCE_DIR}/graphics/tonemap.cpp
        ${TESTS_SOURCE_DIR}/graphics/surfacedetail.cpp
        ${TESTS_SOURCE_DIR}/graphics/ssgi.cpp
        ${TESTS_SOURCE_DIR}/graphics/shadow.cpp
        ${TESTS_SOURCE_DIR}/graphics/materialguess.cpp
        ${TESTS_SOURCE_DIR}/graphics/materialoverrides.cpp
        ${TESTS_SOURCE_DIR}/graphics/format/txireader.cpp
        ${TESTS_SOURCE_DIR}/scene/lightrank.cpp
        ${TESTS_SOURCE_DIR}/scene/dynamiclight.cpp
        ${TESTS_SOURCE_DIR}/scene/particleutil.cpp
        ${TESTS_SOURCE_DIR}/fixtures/audio.cpp
        ${TESTS_SOURCE_DIR}/fixtures/graphics.cpp
        ${TESTS_SOURCE_DIR}/fixtures/resource.cpp
        ${TESTS_SOURCE_DIR}/fixtures/scene.cpp
        ${TESTS_SOURCE_DIR}/scene/pbrpostprocessing.cpp
        ${TESTS_SOURCE_DIR}/apps/engine/optionsparser.cpp
        ${TESTS_SOURCE_DIR}/apps/engine/frametrace.cpp
        ${TESTS_SOURCE_DIR}/gui/layout.cpp
        ${TESTS_SOURCE_DIR}/game/camera_feel.cpp
        ${TESTS_SOURCE_DIR}/game/outfit.cpp
        ${TESTS_SOURCE_DIR}/resource/foldercontainer.cpp
        ${TESTS_SOURCE_DIR}/resource/modpatcher.cpp
        ${TESTS_SOURCE_DIR}/resource/modsettings.cpp
        ${TESTS_SOURCE_DIR}/crash/dump.cpp
        ${CMAKE_SOURCE_DIR}/src/libs/game/outfit.cpp
        ${CMAKE_SOURCE_DIR}/src/libs/game/menupresentation.cpp
        ${CMAKE_SOURCE_DIR}/src/apps/engine/optionsparser.cpp
        ${CMAKE_SOURCE_DIR}/src/apps/engine/frametrace.cpp
        ${CMAKE_SOURCE_DIR}/src/libs/graphics/framelimiter.cpp
        ${CMAKE_SOURCE_DIR}/src/libs/resource/modsettings.cpp)
    if(WIN32)
        add_dependencies(modern_tests crash_probe)
    endif()
    set_target_properties(modern_tests PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}$<$<CONFIG:Debug>:/debug>/bin)
    target_include_directories(modern_tests PRIVATE ${REONE_INCLUDE_DIR} ${CMAKE_SOURCE_DIR}/src/apps/engine)
    # outfit.cpp is normally compiled under src/pch.h. This target has no PCH.
    target_compile_options(modern_tests PRIVATE ${MODERN_PCH_OPTIONS})
    target_link_libraries(modern_tests PRIVATE scene resource graphics audio system GTest::gmock_main ${Boost_JSON_LIBRARY} ${Boost_PROGRAM_OPTIONS_LIBRARY} $<$<BOOL:${WIN32}>:winmm>)
endif()
