cmake_minimum_required(VERSION 3.20)
project(DS2Fix LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

option(DS2FIX_BUILD_TESTS "Build unit tests" ON)
option(DS2FIX_BUILD_TOOLS "Build patchcheck (offline patch verifier)" ON)

include(FetchContent)
# Some dependencies (doctest, zycore) declare cmake_minimum_required below 3.5, which CMake 4 rejects.
set(CMAKE_POLICY_VERSION_MINIMUM 3.5)
set(SAFETYHOOK_FETCH_ZYDIS ON CACHE BOOL "" FORCE)
FetchContent_Declare(safetyhook
    GIT_REPOSITORY https://github.com/cursey/safetyhook.git
    GIT_TAG v0.6.4)
FetchContent_MakeAvailable(safetyhook)

FetchContent_Declare(imgui
    GIT_REPOSITORY https://github.com/ocornut/imgui.git
    GIT_TAG v1.91.9)
FetchContent_MakeAvailable(imgui)
add_library(imgui STATIC
    ${imgui_SOURCE_DIR}/imgui.cpp
    ${imgui_SOURCE_DIR}/imgui_draw.cpp
    ${imgui_SOURCE_DIR}/imgui_tables.cpp
    ${imgui_SOURCE_DIR}/imgui_widgets.cpp
    ${imgui_SOURCE_DIR}/backends/imgui_impl_dx9.cpp
    ${imgui_SOURCE_DIR}/backends/imgui_impl_win32.cpp)
target_include_directories(imgui PUBLIC ${imgui_SOURCE_DIR})
target_compile_definitions(imgui PUBLIC IMGUI_DISABLE_OBSOLETE_FUNCTIONS)

# Code with no game/hook dependencies, shared by the DLL, tests and tools.
add_library(ds2fix_core STATIC
    src/pattern.cpp
    src/config.cpp
    src/log.cpp)
target_include_directories(ds2fix_core PUBLIC src)
target_compile_definitions(ds2fix_core PUBLIC WIN32_LEAN_AND_MEAN NOMINMAX UNICODE _UNICODE)

# Built as dinput8.dll: the game imports DirectInput8Create from it, so Windows loads us automatically.
add_library(DS2Fix SHARED
    src/dllmain.cpp
    src/proxy.cpp
    src/memory.cpp
    src/iat.cpp
    src/d3d9hook.cpp
    src/input.cpp
    src/settings.cpp
    src/menu/menu.cpp
    src/menu/native.cpp
    src/menu/modpage.cpp
    src/menu/cameditor.cpp
    src/crashlog.cpp
    src/diag/header.cpp
    src/diag/monitor.cpp
    src/diag/report.cpp
    src/diag/perf.cpp
    src/diagtest.cpp
    src/fixes/worldmap.cpp
    src/fixes/waypoint.cpp
    src/fixes/collectibles.cpp
    src/fixes/damagenumbers.cpp
    src/fixes/uimemory.cpp
    src/fixes/framelimiter.cpp
    src/fixes/gamestate.cpp
    src/fixes/gametiming.cpp
    src/fixes/loadtimes.cpp
    src/fixes/background.cpp
    src/fixes/audio.cpp
    src/fixes/cursor.cpp
    src/fixes/borderless.cpp
    src/fixes/resolution.cpp
    src/fixes/displaymode.cpp
    src/fixes/introvideos.cpp
    src/fixes/fov.cpp
    src/fixes/camera.cpp
    src/fixes/drawdistance.cpp
    src/fixes/hud.cpp
    src/fixes/radialmenu.cpp
    src/fixes/menuscroll.cpp
    src/fixes/navbar.cpp
    src/fixes/dialogexit.cpp
    src/fixes/workers.cpp
    src/fixes/achievements.cpp
    src/fixes/itemhelp.cpp
    src/fixes/appearance.cpp
    src/fixes/appearancemenu.cpp
    src/gfx.cpp
    src/fixes/gearscroll.cpp
    src/fixes/keybinds.cpp
    src/fixes/shadows.cpp
    src/fixes/lightfade.cpp
    src/fixes/postfx.cpp
    src/fixes/cheats.cpp
    src/fixes/foundry.cpp
    src/fixes/arena.cpp
    src/fixes/bloodless.cpp
    src/fixes/rolleyball.cpp
    src/fixes/climb.cpp
    src/fixes/inventory.cpp
    src/fixes/inventorygrid.cpp
    src/fixes/cutsceneskip.cpp
    src/fixes/randomizer.cpp
    src/fixes/levelscaling.cpp
    src/fixes/keycombos.cpp
    src/fixes/keymove.cpp
    src/fixes/gun.cpp
    src/fixes/sacrifice.cpp
    src/fixes/sacrificescript.cpp
    src/fixes/savebackup.cpp
    src/gfxtest.cpp
    src/horsetest.cpp
    src/combotest.cpp
    src/jumptest.cpp
    src/lifttest.cpp
    src/movetest.cpp
    src/sacrificetest.cpp
    src/invtest.cpp
    src/cutscenetest.cpp
    src/pausetest.cpp
    src/bgtest.cpp
    src/cheattest.cpp
    src/earthguntest.cpp
    src/arenatest.cpp
    src/bloodlesstest.cpp
    src/balltest.cpp
    src/climbtest.cpp
    src/randomizertest.cpp
    src/scalingtest.cpp
    src/appearancetest.cpp
    src/cursortest.cpp
    src/restest.cpp
    src/camedtest.cpp
    src/itemhelptest.cpp
    src/soundtest.cpp
    src/hudtest.cpp
    src/hudalwaystest.cpp
    src/backuptest.cpp
    src/collecttest.cpp
    src/loadtest.cpp
    src/dinput8.def)
target_link_libraries(DS2Fix PRIVATE ds2fix_core safetyhook imgui dbghelp psapi dwmapi winmm)
set_target_properties(DS2Fix PROPERTIES OUTPUT_NAME "dinput8")

# DS2Fix version (git describe), commit and build date for the log header, refreshed at every build.
find_package(Git QUIET)
set(DS2FIX_VERSION_H ${CMAKE_BINARY_DIR}/generated/ds2fix_version.h)
add_custom_target(ds2fix_version
    COMMAND ${CMAKE_COMMAND} -DSRC=${CMAKE_SOURCE_DIR} -DOUT=${DS2FIX_VERSION_H} -DGIT=${GIT_EXECUTABLE}
            -P ${CMAKE_SOURCE_DIR}/tools/version.cmake
    BYPRODUCTS ${DS2FIX_VERSION_H}
    COMMENT "DS2Fix version header")
add_dependencies(DS2Fix ds2fix_version)
target_include_directories(DS2Fix PRIVATE ${CMAKE_BINARY_DIR}/generated)

if(DS2FIX_BUILD_TOOLS)
    add_executable(patchcheck tools/patchcheck/main.cpp)
    target_link_libraries(patchcheck PRIVATE ds2fix_core Zydis)
endif()

if(DS2FIX_BUILD_TESTS)
    FetchContent_Declare(doctest
        GIT_REPOSITORY https://github.com/doctest/doctest.git
        GIT_TAG v2.4.11)
    FetchContent_MakeAvailable(doctest)
    enable_testing()
    add_executable(ds2fix_tests
        tests/test_main.cpp
        tests/test_pattern.cpp
        tests/test_patches.cpp
        tests/test_config.cpp
        tests/test_borderless.cpp
        tests/test_settings.cpp
        tests/test_timing.cpp
        tests/test_gfxmetrics.cpp
        tests/test_projmath.cpp
        tests/test_textscroll.cpp
        tests/test_navprompts.cpp
        tests/test_cursor.cpp
        tests/test_audio.cpp
        tests/test_gearlist.cpp
        tests/test_foundry.cpp
        tests/test_arena.cpp
        tests/test_cutsceneskip.cpp
        tests/test_randomizer.cpp
        tests/test_keycombos.cpp
        tests/test_smoothmove.cpp
        tests/test_sacrifice.cpp
        tests/test_inventory.cpp
        tests/test_scaling.cpp
        tests/test_appearance.cpp
        tests/test_presets.cpp
        tests/test_hudpresets.cpp
        tests/test_itemhelp.cpp
        tests/test_savebackup.cpp
        tests/test_diag.cpp
        tests/test_loadtimes.cpp
        tests/test_padcache.cpp
        tests/stubs.cpp
        src/settings.cpp)
    target_link_libraries(ds2fix_tests PRIVATE ds2fix_core doctest::doctest)
    target_compile_definitions(ds2fix_tests PRIVATE DS2FIX_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
    add_test(NAME unit COMMAND ds2fix_tests)
endif()
