cmake_minimum_required(VERSION 3.16)

project(beatdown VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR})
set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR})

if(MSVC)
  add_compile_options(/W4)
else()
  # aarch64 GCC defaults to unsigned char. Keep the x86 signed-char
  # behavior for the engine and the vendored decoders.
  add_compile_options(-Wall -Wextra -Wpedantic -fsigned-char)
endif()

find_package(SDL2 QUIET)
set(BD_SDL2_TARGET "")
if(TARGET SDL2::SDL2)
  set(BD_SDL2_TARGET SDL2::SDL2)
elseif(TARGET SDL2::SDL2-static)
  set(BD_SDL2_TARGET SDL2::SDL2-static)
elseif(SDL2_FOUND AND SDL2_LIBRARIES)
  set(BD_SDL2_TARGET "")
else()
  find_package(PkgConfig REQUIRED)
  pkg_check_modules(PC_SDL2 REQUIRED IMPORTED_TARGET sdl2)
  set(BD_SDL2_TARGET PkgConfig::PC_SDL2)
endif()

# libsmacker is LGPL-2.1 (third_party/libsmacker). stb_vorbis is public
# domain. dr_flac is public domain or MIT-0. They are compiled separately
# so their warnings stay out of the engine.
add_library(bd_vendor STATIC
  third_party/libsmacker/smacker.c
  src/engine/vendor_dec.c
)
target_include_directories(bd_vendor PUBLIC
  ${CMAKE_CURRENT_SOURCE_DIR}/third_party/libsmacker
  ${CMAKE_CURRENT_SOURCE_DIR}/src/engine
)
target_include_directories(bd_vendor PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR}/third_party/stb
  ${CMAKE_CURRENT_SOURCE_DIR}/third_party/dr_libs
)
if(MSVC)
  target_compile_options(bd_vendor PRIVATE /w)
else()
  target_compile_options(bd_vendor PRIVATE -w)
endif()

add_library(beatdown_engine STATIC
  src/engine/scale.cpp
  src/engine/framebuffer.cpp
  src/engine/font.cpp
  src/engine/pattern.cpp
  src/engine/bindings.cpp
  src/engine/osk.cpp
  src/engine/datadir.cpp
  src/engine/png.cpp
  src/engine/input.cpp
  src/engine/container.cpp
  src/engine/palette.cpp
  src/engine/rle.cpp
  src/engine/sprites.cpp
  src/engine/viewer.cpp
  src/engine/cti.cpp
  src/engine/mapfile.cpp
  src/engine/mapview.cpp
  src/engine/units.cpp
  src/engine/play.cpp
  src/engine/play_fight.cpp
  src/engine/script.cpp
  src/engine/campaign.cpp
  src/engine/skirmish.cpp
  src/engine/shell.cpp
  src/engine/sfx.cpp
  src/engine/pcm.cpp
  src/engine/mixer.cpp
  src/engine/music.cpp
  src/engine/smk.cpp
  src/engine/settings.cpp
  src/engine/app.cpp
)

target_include_directories(beatdown_engine PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)

target_link_libraries(beatdown_engine PUBLIC bd_vendor)

if(BD_SDL2_TARGET)
  target_link_libraries(beatdown_engine PUBLIC ${BD_SDL2_TARGET})
else()
  target_include_directories(beatdown_engine PUBLIC ${SDL2_INCLUDE_DIRS})
  target_link_libraries(beatdown_engine PUBLIC ${SDL2_LIBRARIES})
endif()

add_executable(beatdown src/app/main.cpp)
target_link_libraries(beatdown PRIVATE beatdown_engine)

enable_testing()

add_executable(gen_fixtures tests/gen_fixtures.cpp)
target_include_directories(gen_fixtures PRIVATE ${CMAKE_SOURCE_DIR}/tests)

add_executable(beatdown_tests tests/test_engine.cpp tests/test_formats.cpp tests/test_units.cpp tests/test_play.cpp tests/test_fight.cpp tests/test_mission.cpp tests/test_media.cpp tests/test_skirmish.cpp)
target_include_directories(beatdown_tests PRIVATE ${CMAKE_SOURCE_DIR}/tests)
target_link_libraries(beatdown_tests PRIVATE beatdown_engine)
target_compile_definitions(beatdown_tests PRIVATE
  BD_FIXTURE_DIR="${CMAKE_SOURCE_DIR}/tests/fixtures/sample"
  BD_BINDINGS_PATH="${CMAKE_SOURCE_DIR}/config/bindings.cfg"
)

add_test(NAME engine COMMAND beatdown_tests)
add_test(NAME gen_fixtures COMMAND gen_fixtures ${CMAKE_CURRENT_BINARY_DIR}/fixtures)
add_test(NAME viewer_headless
  COMMAND beatdown
    --viewer
    --headless
    --base 640x480
    --data ${CMAKE_CURRENT_BINARY_DIR}/fixtures
    --sprite res/sample.csp
    --frame 0
    --screenshot ${CMAKE_CURRENT_BINARY_DIR}/viewer-shot.png
)
add_test(NAME viewer_sheet
  COMMAND beatdown
    --viewer
    --headless
    --data ${CMAKE_CURRENT_BINARY_DIR}/fixtures
    --sprite res/sample.csp
    --frames 4
    --sheet ${CMAKE_CURRENT_BINARY_DIR}/viewer-sheet.png
)
set_tests_properties(viewer_headless viewer_sheet PROPERTIES
  DEPENDS gen_fixtures
  ENVIRONMENT "SDL_VIDEODRIVER=dummy"
)
add_test(NAME map_headless
  COMMAND beatdown
    --headless
    --base 640x480
    --data ${CMAKE_CURRENT_BINARY_DIR}/fixtures
    --map maps/sample.map
    --camera 0,0
    --screenshot ${CMAKE_CURRENT_BINARY_DIR}/map-shot.png
)
add_test(NAME map_overview
  COMMAND beatdown
    --headless
    --data ${CMAKE_CURRENT_BINARY_DIR}/fixtures
    --map maps/sample.map
    --overview ${CMAKE_CURRENT_BINARY_DIR}/map-overview.png
    --overview-scale 1
)
add_test(NAME map_bench
  COMMAND beatdown
    --headless
    --data ${CMAKE_CURRENT_BINARY_DIR}/fixtures
    --map maps/sample.map
    --bench 4
)
add_test(NAME map_units
  COMMAND beatdown
    --headless
    --base 640x480
    --data ${CMAKE_CURRENT_BINARY_DIR}/fixtures
    --map maps/sample.map
    --units on
    --camera 0,0
    --screenshot ${CMAKE_CURRENT_BINARY_DIR}/map-units.png
)
add_test(NAME map_units_overview
  COMMAND beatdown
    --headless
    --data ${CMAKE_CURRENT_BINARY_DIR}/fixtures
    --map maps/sample.map
    --units on
    --overview ${CMAKE_CURRENT_BINARY_DIR}/map-units-overview.png
    --overview-scale 1
)
add_test(NAME map_units_bench
  COMMAND beatdown
    --headless
    --data ${CMAKE_CURRENT_BINARY_DIR}/fixtures
    --map maps/sample.map
    --units on
    --bench 3
)
add_test(NAME map_units_demo
  COMMAND beatdown
    --headless
    --base 640x480
    --data ${CMAKE_CURRENT_BINARY_DIR}/fixtures
    --map maps/sample.map
    --units on
    --demo
    --anim-time 640
    --frames 1
    --screenshot ${CMAKE_CURRENT_BINARY_DIR}/map-units-demo.png
)
add_test(NAME anim_sheet
  COMMAND beatdown
    --headless
    --data ${CMAKE_CURRENT_BINARY_DIR}/fixtures
    --anim-test ${CMAKE_CURRENT_BINARY_DIR}/anim-sheet.png
    --anim-bank 0
    --anim-time 201
)
set_tests_properties(map_headless map_overview map_bench map_units map_units_overview map_units_bench map_units_demo anim_sheet PROPERTIES
  DEPENDS gen_fixtures
  ENVIRONMENT "SDL_VIDEODRIVER=dummy"
)
add_test(NAME play_select
  COMMAND bash ${CMAKE_SOURCE_DIR}/tests/play_shot.sh
    $<TARGET_FILE:beatdown>
    ${CMAKE_CURRENT_BINARY_DIR}/fixtures
    select
    ${CMAKE_CURRENT_BINARY_DIR}/select.png
)
add_test(NAME play_path
  COMMAND bash ${CMAKE_SOURCE_DIR}/tests/play_shot.sh
    $<TARGET_FILE:beatdown>
    ${CMAKE_CURRENT_BINARY_DIR}/fixtures
    path
    ${CMAKE_CURRENT_BINARY_DIR}/path.png
)
add_test(NAME play_bench
  COMMAND beatdown
    --headless
    --data ${CMAKE_CURRENT_BINARY_DIR}/fixtures
    --map maps/play.map
    --bench 16
)
set_tests_properties(play_select play_path play_bench PROPERTIES
  DEPENDS gen_fixtures
  ENVIRONMENT "SDL_VIDEODRIVER=dummy"
)
foreach(kind kill molotov ai economy)
  add_test(NAME fight_${kind}
    COMMAND bash ${CMAKE_SOURCE_DIR}/tests/fight_run.sh
      $<TARGET_FILE:beatdown>
      ${CMAKE_CURRENT_BINARY_DIR}/fixtures
      ${kind}
      ${CMAKE_CURRENT_BINARY_DIR}/fight-${kind}.png
  )
endforeach()
add_test(NAME fight_bench
  COMMAND bash ${CMAKE_SOURCE_DIR}/tests/fight_run.sh
    $<TARGET_FILE:beatdown>
    ${CMAKE_CURRENT_BINARY_DIR}/fixtures
    bench
    ${CMAKE_CURRENT_BINARY_DIR}/fight-bench.txt
)
set_tests_properties(fight_kill fight_molotov fight_ai fight_economy fight_bench PROPERTIES
  DEPENDS gen_fixtures
  ENVIRONMENT "SDL_VIDEODRIVER=dummy"
)
add_test(NAME mission_win
  COMMAND bash ${CMAKE_SOURCE_DIR}/tests/mission_run.sh
    $<TARGET_FILE:beatdown>
    ${CMAKE_CURRENT_BINARY_DIR}/fixtures
    win
    ${CMAKE_CURRENT_BINARY_DIR}/progress-win.txt
)
add_test(NAME mission_lose
  COMMAND bash ${CMAKE_SOURCE_DIR}/tests/mission_run.sh
    $<TARGET_FILE:beatdown>
    ${CMAKE_CURRENT_BINARY_DIR}/fixtures
    lose
    ${CMAKE_CURRENT_BINARY_DIR}/progress-lose.txt
)
add_test(NAME group_attack
  COMMAND bash ${CMAKE_SOURCE_DIR}/tests/group_attack.sh
    $<TARGET_FILE:beatdown>
    ${CMAKE_CURRENT_BINARY_DIR}/fixtures
)
add_test(NAME debug_kill
  COMMAND bash ${CMAKE_SOURCE_DIR}/tests/debug_kill.sh
    $<TARGET_FILE:beatdown>
    ${CMAKE_CURRENT_BINARY_DIR}/fixtures
    ${CMAKE_SOURCE_DIR}/tests/debug_kill.txt
)
set_tests_properties(debug_kill PROPERTIES
  DEPENDS gen_fixtures
  ENVIRONMENT "SDL_VIDEODRIVER=dummy"
)
add_test(NAME menu_quit
  COMMAND beatdown
    --headless
    --data ${CMAKE_CURRENT_BINARY_DIR}/fixtures
    --menu-script ${CMAKE_SOURCE_DIR}/tests/menu_quit.txt
)
set_tests_properties(group_attack PROPERTIES
  DEPENDS gen_fixtures
  ENVIRONMENT "SDL_VIDEODRIVER=dummy"
)
set_tests_properties(menu_quit PROPERTIES
  ENVIRONMENT "SDL_VIDEODRIVER=dummy"
  PASS_REGULAR_EXPRESSION "quit"
)
add_test(NAME mission_menu
  COMMAND bash ${CMAKE_SOURCE_DIR}/tests/mission_run.sh
    $<TARGET_FILE:beatdown>
    ${CMAKE_CURRENT_BINARY_DIR}/fixtures
    menu
    ${CMAKE_CURRENT_BINARY_DIR}/progress-menu.txt
    ${CMAKE_SOURCE_DIR}/tests/menu_campaign.txt
)
set_tests_properties(mission_win mission_lose mission_menu PROPERTIES
  DEPENDS gen_fixtures
  ENVIRONMENT "SDL_VIDEODRIVER=dummy"
)
add_test(NAME skirmish_spec
  COMMAND bash ${CMAKE_SOURCE_DIR}/tests/skirmish_run.sh
    $<TARGET_FILE:beatdown>
    ${CMAKE_CURRENT_BINARY_DIR}/fixtures
    spec
)
add_test(NAME skirmish_auto
  COMMAND bash ${CMAKE_SOURCE_DIR}/tests/skirmish_run.sh
    $<TARGET_FILE:beatdown>
    ${CMAKE_CURRENT_BINARY_DIR}/fixtures
    auto
)
add_test(NAME skirmish_seed
  COMMAND bash ${CMAKE_SOURCE_DIR}/tests/skirmish_run.sh
    $<TARGET_FILE:beatdown>
    ${CMAKE_CURRENT_BINARY_DIR}/fixtures
    seed
)
add_test(NAME skirmish_menu
  COMMAND bash ${CMAKE_SOURCE_DIR}/tests/skirmish_run.sh
    $<TARGET_FILE:beatdown>
    ${CMAKE_CURRENT_BINARY_DIR}/fixtures
    menu
    ${CMAKE_SOURCE_DIR}/tests/menu_skirmish.txt
)
add_test(NAME skirmish_seek
  COMMAND bash ${CMAKE_SOURCE_DIR}/tests/skirmish_run.sh
    $<TARGET_FILE:beatdown>
    ${CMAKE_CURRENT_BINARY_DIR}/fixtures
    seek
)
add_test(NAME skirmish_seek_seed
  COMMAND bash ${CMAKE_SOURCE_DIR}/tests/skirmish_run.sh
    $<TARGET_FILE:beatdown>
    ${CMAKE_CURRENT_BINARY_DIR}/fixtures
    seek-seed
)
add_test(NAME skirmish_menu_seed
  COMMAND bash ${CMAKE_SOURCE_DIR}/tests/skirmish_run.sh
    $<TARGET_FILE:beatdown>
    ${CMAKE_CURRENT_BINARY_DIR}/fixtures
    menu-seed
    ${CMAKE_SOURCE_DIR}/tests/menu_skirmish_seed.txt
)
add_test(NAME skirmish_difficulty
  COMMAND bash ${CMAKE_SOURCE_DIR}/tests/skirmish_run.sh
    $<TARGET_FILE:beatdown>
    ${CMAKE_CURRENT_BINARY_DIR}/fixtures
    difficulty
    ${CMAKE_SOURCE_DIR}/tests/menu_skirmish_seed.txt
    ${CMAKE_SOURCE_DIR}/tests/menu_skirmish_difficulty.txt
)
add_test(NAME skirmish_finish
  COMMAND bash ${CMAKE_SOURCE_DIR}/tests/skirmish_run.sh
    $<TARGET_FILE:beatdown>
    ${CMAKE_CURRENT_BINARY_DIR}/fixtures
    finish
)
add_test(NAME pad_debug
  COMMAND bash ${CMAKE_SOURCE_DIR}/tests/pad_debug.sh
    $<TARGET_FILE:beatdown>
    ${CMAKE_CURRENT_BINARY_DIR}/fixtures
    ${CMAKE_SOURCE_DIR}/tests
)
set_tests_properties(skirmish_spec skirmish_auto skirmish_seed skirmish_menu skirmish_seek skirmish_seek_seed skirmish_menu_seed skirmish_difficulty skirmish_finish pad_debug PROPERTIES
  DEPENDS gen_fixtures
  ENVIRONMENT "SDL_VIDEODRIVER=dummy;SDL_AUDIODRIVER=dummy"
)
add_test(NAME cli_headless
  COMMAND beatdown
    --headless
    --frames 1
    --base 640x480
    --screenshot ${CMAKE_CURRENT_BINARY_DIR}/cli-shot.png
    --data ${CMAKE_SOURCE_DIR}/tests/fixtures/sample
)
set_tests_properties(cli_headless PROPERTIES ENVIRONMENT "SDL_VIDEODRIVER=dummy;SDL_AUDIODRIVER=dummy")
add_test(NAME audio_mix
  COMMAND beatdown --audio-test ${CMAKE_CURRENT_BINARY_DIR}/audio-mix.wav
)
add_test(NAME mission_bench
  COMMAND beatdown
    --headless
    --data ${CMAKE_CURRENT_BINARY_DIR}/fixtures
    --mission maps/sample.map
    --bench 2
)
set_tests_properties(mission_bench PROPERTIES
  DEPENDS gen_fixtures
  ENVIRONMENT "SDL_VIDEODRIVER=dummy"
)
add_test(NAME video_missing
  COMMAND bash ${CMAKE_SOURCE_DIR}/tests/video_fail.sh
    $<TARGET_FILE:beatdown>
    ${CMAKE_CURRENT_BINARY_DIR}/no-such-video.smk
    ${CMAKE_CURRENT_BINARY_DIR}/video-missing.png
)
add_test(NAME video_name
  COMMAND bash ${CMAKE_SOURCE_DIR}/tests/video_name.sh $<TARGET_FILE:beatdown>
)
add_test(NAME video_movies
  COMMAND bash ${CMAKE_SOURCE_DIR}/tests/video_movies.sh $<TARGET_FILE:beatdown>
)
add_test(NAME script_movies
  COMMAND bash ${CMAKE_SOURCE_DIR}/tests/script_movies.sh
    $<TARGET_FILE:beatdown>
    ${CMAKE_CURRENT_BINARY_DIR}/fixtures
)
add_test(NAME pause_music
  COMMAND bash ${CMAKE_SOURCE_DIR}/tests/pause_music.sh
    $<TARGET_FILE:beatdown>
    ${CMAKE_CURRENT_BINARY_DIR}/fixtures
)
set_tests_properties(script_movies pause_music PROPERTIES
  DEPENDS gen_fixtures
  ENVIRONMENT "SDL_VIDEODRIVER=dummy;SDL_AUDIODRIVER=dummy"
)
set_tests_properties(video_movies PROPERTIES ENVIRONMENT "SDL_VIDEODRIVER=dummy;SDL_AUDIODRIVER=dummy")
set_tests_properties(video_name PROPERTIES ENVIRONMENT "SDL_VIDEODRIVER=dummy;SDL_AUDIODRIVER=dummy")
add_test(NAME headless_drivers
  COMMAND bash ${CMAKE_SOURCE_DIR}/tests/headless_drivers.sh
    ${CMAKE_SOURCE_DIR}/launch-beatdown.sh
    $<TARGET_FILE:beatdown>
    ${CMAKE_CURRENT_BINARY_DIR}/fixtures
)
set_tests_properties(headless_drivers PROPERTIES
  DEPENDS gen_fixtures
)
add_test(NAME osk_menu
  COMMAND bash ${CMAKE_SOURCE_DIR}/tests/osk_menu.sh
    $<TARGET_FILE:beatdown>
    ${CMAKE_CURRENT_BINARY_DIR}/fixtures
    ${CMAKE_SOURCE_DIR}/tests
)
set_tests_properties(osk_menu PROPERTIES
  DEPENDS gen_fixtures
  ENVIRONMENT "SDL_VIDEODRIVER=dummy;SDL_AUDIODRIVER=dummy"
)
add_test(NAME steam_shortcut
  COMMAND bash ${CMAKE_SOURCE_DIR}/tests/steam_shortcut.sh
)
add_test(NAME launch_gamescope
  COMMAND bash ${CMAKE_SOURCE_DIR}/tests/launch_gamescope.sh
    ${CMAKE_SOURCE_DIR}/launch-beatdown.sh
    ${CMAKE_SOURCE_DIR}/launch-beatdown-gamescope.sh
    $<TARGET_FILE:beatdown>
    ${CMAKE_CURRENT_BINARY_DIR}/fixtures
)
set_tests_properties(launch_gamescope PROPERTIES
  DEPENDS gen_fixtures
)
