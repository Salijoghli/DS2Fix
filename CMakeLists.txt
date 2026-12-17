cmake_minimum_required(VERSION 3.20)
project(DS2Fix LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
# Release: /O2 for every C++ target except those with the DS2FIX_NO_OPTIMIZE property (the unit tests), which get /Od.
# Set as a compile option instead of CMAKE_CXX_FLAGS_RELEASE so a target can opt out without a flag-override warning.
string(REGEX REPLACE "/O2|/Ob2" "" CMAKE_CXX_FLAGS_RELEASE "${CMAKE_CXX_FLAGS_RELEASE}")
set(_ds2fix_opt "$<AND:$<CONFIG:Release>,$<COMPILE_LANGUAGE:CXX>,$<NOT:$<BOOL:$<TARGET_PROPERTY:DS2FIX_NO_OPTIMIZE>>>>")
set(_ds2fix_noopt "$<AND:$<CONFIG:Release>,$<COMPILE_LANGUAGE:CXX>,$<BOOL:$<TARGET_PROPERTY:DS2FIX_NO_OPTIMIZE>>>")
add_compile_options("$<${_ds2fix_opt}:/O2;/Ob2>" "$<${_ds2fix_noopt}:/Od>")

option(DS2FIX_BUILD_TESTS "Build unit tests" ON)
option(DS2FIX_BUILD_TOOLS "Build patchcheck (offline patch verifier)" ON)

include(FetchContent)
# Dependencies come as the pinned release's source archive (checked by hash), not a git clone with full history, and
# are fetched straight into _deps (no sub-build per dependency, CMP0168): a fresh build directory configures in well
# under a minute instead of ~2.5. Zydis is fetched by safetyhook (a shallow clone: it needs its zycore submodule).
# CMP0135: files extracted from the archives get the extraction time. The defaults reach the dependencies' own
# FetchContent calls (safetyhook's Zydis).
foreach(_p CMP0135 CMP0168)
    if(POLICY ${_p})
        cmake_policy(SET ${_p} NEW)
        set(CMAKE_POLICY_DEFAULT_${_p} NEW)
    endif()
endforeach()
# Some dependencies (doctest, zycore) declare cmake_minimum_required below 3.5, which CMake 4 rejects.
set(CMAKE_POLICY_VERSION_MINIMUM 3.5)
set(SAFETYHOOK_FETCH_ZYDIS ON CACHE BOOL "" FORCE)
FetchContent_Declare(safetyhook
    URL https://github.com/cursey/safetyhook/archive/refs/tags/v0.6.4.tar.gz
    URL_HASH SHA256=57c2a7e23e9e0857eb0f5c6322d97d75147b579ae2b8831c821e6dbf6da04298)
FetchContent_MakeAvailable(safetyhook)
include(cmake/safetyhook_serial.cmake)  # one hook write at a time across threads (startup hang fix)

FetchContent_Declare(imgui
    URL https://github.com/ocornut/imgui/archive/refs/tags/v1.91.9.tar.gz
    URL_HASH SHA256=3872a5f90df78fced023c1945f4466b654fd74573370b77b17742149763a7a7c)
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

# zlib-ng (zlib licence) in zlib-compatible mode: the faster inflate behind the game's own (src/fixes/fastunpack.cpp).
# A static library with the zlib API and z_stream layout; no tests, no shared library, nothing installed.
set(ZLIB_COMPAT ON CACHE BOOL "" FORCE)
set(WITH_GTEST OFF CACHE BOOL "" FORCE)
set(SKIP_INSTALL_ALL ON CACHE BOOL "" FORCE)
set(_ds2_build_testing ${BUILD_TESTING})
set(BUILD_TESTING OFF)
set(BUILD_SHARED_LIBS OFF)
FetchContent_Declare(zlibng
    URL https://github.com/zlib-ng/zlib-ng/archive/refs/tags/2.3.3.tar.gz
    URL_HASH SHA256=f9c65aa9c852eb8255b636fd9f07ce1c406f061ec19a2e7d508b318ca0c907d1)
FetchContent_MakeAvailable(zlibng)
set(BUILD_TESTING ${_ds2_build_testing})

# Code with no game/hook dependencies, shared by the DLL, tests and tools.
add_library(ds2fix_core STATIC
    src/pattern.cpp
    src/config.cpp
    src/log.cpp)
target_include_directories(ds2fix_core PUBLIC src)
target_compile_definitions(ds2fix_core PUBLIC WIN32_LEAN_AND_MEAN NOMINMAX UNICODE _UNICODE)

# The settings registry, used by the DLL and the unit tests: compiled once for both.
add_library(ds2fix_settings OBJECT src/settings.cpp)
target_link_libraries(ds2fix_settings PUBLIC ds2fix_core)

# Built as dinput8.dll: the game imports DirectInput8Create from it, so Windows loads us automatically.
add_library(DS2Fix SHARED
    src/dllmain.cpp
    src/proxy.cpp
    src/memory.cpp
    src/buildcheck.cpp
    src/iat.cpp
    src/d3d9hook.cpp
    src/fixes/renderer.cpp
    src/dxvktest.cpp
    src/input.cpp
    src/testinput.cpp
    src/menu/menu.cpp
    src/menu/native.cpp
    src/menu/modpage.cpp
    src/menu/cameditor.cpp
    src/menu/menuclose.cpp
    src/menu/photomode.cpp
    src/menu/devmenu.cpp
    src/crashlog.cpp
    src/diag/header.cpp
    src/diag/monitor.cpp
    src/diag/report.cpp
    src/diag/perf.cpp
    src/diag/stall.cpp
    src/diag/darken.cpp
    src/diag/traversal.cpp
    src/diag/recent.cpp
    src/diag/software.cpp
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
    src/fixes/fastunpack.cpp
    src/fixes/title.cpp
    src/fixes/background.cpp
    src/fixes/audio.cpp
    src/xaudiopatch.cpp
    src/fixes/captions.cpp
    src/fixes/narration.cpp
    src/fixes/cursor.cpp
    src/fixes/borderless.cpp
    src/fixes/resolution.cpp
    src/fixes/displaymode.cpp
    src/fixes/introvideos.cpp
    src/fixes/fov.cpp
    src/fixes/camera.cpp
    src/fixes/blackbars.cpp
    src/fixes/drawdistance.cpp
    src/fixes/hud.cpp
    src/fixes/dialogwide.cpp
    src/fixes/radialmenu.cpp
    src/fixes/subtitles.cpp
    src/fixes/menutext.cpp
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
    src/fixes/drawdiff.cpp
    src/fixes/lightfade.cpp
    src/fixes/actorlight.cpp
    src/fixes/tpslash.cpp
    src/fixes/splitstore.cpp
    src/fixes/stringtable.cpp
    src/fixes/postfx.cpp
    src/fixes/pausestill.cpp
    src/fixes/cheats.cpp
    src/fixes/foundry.cpp
    src/fixes/barrier.cpp
    src/fixes/devtools.cpp
    src/fixes/arena.cpp
    src/fixes/bloodless.cpp
    src/fixes/rolleyball.cpp
    src/fixes/minimap.cpp
    src/fixes/climb.cpp
    src/fixes/polejump.cpp
    src/fixes/animwindow.cpp
    src/fixes/leveldefer.cpp
    src/fixes/inventory.cpp
    src/fixes/inventorygrid.cpp
    src/fixes/possessedframe.cpp
    src/fixes/dollrotate.cpp
    src/fixes/cutsceneskip.cpp
    src/fixes/randomizer.cpp
    src/fixes/levelscaling.cpp
    src/fixes/enemyinfo.cpp
    src/fixes/keycombos.cpp
    src/fixes/keymove.cpp
    src/fixes/accessinput.cpp
    src/fixes/padbinds.cpp
    src/fixes/gun.cpp
    src/fixes/sacrifice.cpp
    src/fixes/rename.cpp
    src/fixes/shop.cpp
    src/fixes/sacrificescript.cpp
    src/fixes/sacrificefire.cpp
    src/fixes/gnomad.cpp
    src/fixes/transition.cpp
    src/fixes/ngplus.cpp
    src/fixes/chestbands.cpp
    src/fixes/cutweapons.cpp
    src/fixes/dust.cpp
    src/fixes/envvolume.cpp
    src/scriptvm.cpp
    src/fixes/dialogskip.cpp
    src/fixes/exitwait.cpp
    src/fixes/menustuck.cpp
    src/fixes/savebackup.cpp
    src/gfxtest.cpp
    src/horsetest.cpp
    src/dusttest.cpp
    src/combotest.cpp
    src/jumptest.cpp
    src/jumpcamtest.cpp
    src/lifttest.cpp
    src/movetest.cpp
    src/sacrificetest.cpp
    src/possessedtest.cpp
    src/renametest.cpp
    src/gnomadtest.cpp
    src/ngplustest.cpp
    src/chestbandstest.cpp
    src/padbindstest.cpp
    src/bindsavetest.cpp
    src/dialogexittest.cpp
    src/cutweaponstest.cpp
    src/scriptfixtest.cpp
    src/invtest.cpp
    src/cutscenetest.cpp
    src/videokeystest.cpp
    src/ridetest.cpp
    src/pausetest.cpp
    src/introtest.cpp
    src/bgtest.cpp
    src/cheattest.cpp
    src/earthguntest.cpp
    src/griptest.cpp
    src/splitaimtest.cpp
    src/arenatest.cpp
    src/bloodlesstest.cpp
    src/balltest.cpp
    src/minimaptest.cpp
    src/statsbartest.cpp
    src/dialogwidetest.cpp
    src/foundrytest.cpp
    src/leveldefertest.cpp
    src/climbtest.cpp
    src/swingtest.cpp
    src/portaltest.cpp
    src/randomizertest.cpp
    src/scalingtest.cpp
    src/appearancetest.cpp
    src/headpiecetest.cpp
    src/cursortest.cpp
    src/restest.cpp
    src/camedtest.cpp
    src/aimpitchtest.cpp
    src/phototest.cpp
    src/itemhelptest.cpp
    src/shoptest.cpp
    src/itemtexttest.cpp
    src/soundtest.cpp
    src/idletest.cpp
    src/splitsteptest.cpp
    src/cputest.cpp
    src/loadfaulttest.cpp
    src/stilltest.cpp
    src/hudtest.cpp
    src/hudalwaystest.cpp
    src/hudhidetest.cpp
    src/enemyinfotest.cpp
    src/backuptest.cpp
    src/collecttest.cpp
    src/loadtest.cpp
    src/titletest.cpp
    src/barstest.cpp
    src/dinput8.def)
target_link_libraries(DS2Fix PRIVATE ds2fix_core ds2fix_settings safetyhook imgui zlibstatic dbghelp psapi dwmapi winmm version)
target_link_libraries(DS2Fix PRIVATE ds2fix_core safetyhook imgui dbghelp psapi dwmapi winmm windowscodecs ole32 shell32)
set_target_properties(DS2Fix PROPERTIES OUTPUT_NAME "dinput8")
# Precompiled header: the system and library headers nearly every file includes (parsed once, not ~120 times).
# Only headers that don't change with DS2Fix's own code, so editing a project header doesn't rebuild it.
target_precompile_headers(DS2Fix PRIVATE
    <windows.h> <algorithm> <atomic> <cmath> <cstdint> <cstdio> <cstdlib> <cstring> <format> <mutex> <string>
    <string_view> <vector> <safetyhook.hpp>)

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

# DXVK (Direct3D 9 on Vulkan) for [Graphics] Renderer = Vulkan: a pinned release's 64-bit d3d9.dll, its licence and
# DS2Fix's dxvk.conf go to build/DS2Fix/dxvk/ (the release zip ships that folder; install it next to dinput8.dll).
# Downloaded once at configure time; without network the build still works, only without DXVK.
option(DS2FIX_FETCH_DXVK "Download DXVK's d3d9.dll for the Vulkan renderer option" ON)
set(DXVK_VERSION 3.2)
set(DXVK_SHA256 17449ed21602377971289eb2984750699825ac1bac3bbfa2426b2bba0f355692)
set(DXVK_LICENSE_SHA256 a5cb1a6ded7d2d7e92d550ba28edd21be2d1d4044662b399887351023e30ce64)
set(DXVK_OUT ${CMAKE_BINARY_DIR}/DS2Fix/dxvk)
configure_file(${CMAKE_SOURCE_DIR}/dxvk.conf ${DXVK_OUT}/dxvk.conf COPYONLY)
set(_dl ${CMAKE_BINARY_DIR}/_deps/dxvk-${DXVK_VERSION})
if(DS2FIX_FETCH_DXVK AND NOT (EXISTS ${_dl}/done AND EXISTS ${DXVK_OUT}/d3d9.dll))
    file(DOWNLOAD https://github.com/doitsujin/dxvk/releases/download/v${DXVK_VERSION}/dxvk-${DXVK_VERSION}.tar.gz
         ${_dl}/dxvk.tar.gz EXPECTED_HASH SHA256=${DXVK_SHA256} STATUS _st)
    list(GET _st 0 _code)
    if(_code EQUAL 0)
        file(ARCHIVE_EXTRACT INPUT ${_dl}/dxvk.tar.gz DESTINATION ${_dl} PATTERNS dxvk-${DXVK_VERSION}/x64/d3d9.dll)
        file(COPY ${_dl}/dxvk-${DXVK_VERSION}/x64/d3d9.dll DESTINATION ${DXVK_OUT})
        file(DOWNLOAD https://raw.githubusercontent.com/doitsujin/dxvk/v${DXVK_VERSION}/LICENSE ${DXVK_OUT}/LICENSE.txt
             EXPECTED_HASH SHA256=${DXVK_LICENSE_SHA256} STATUS _st)
        file(TOUCH ${_dl}/done)
        message(STATUS "DXVK ${DXVK_VERSION}: ${DXVK_OUT}/d3d9.dll")
    else()
        message(WARNING "DXVK ${DXVK_VERSION} download failed (${_st}); building without DXVK")
    endif()
endif()

if(DS2FIX_BUILD_TOOLS)
    add_executable(patchcheck tools/patchcheck/main.cpp)
    target_link_libraries(patchcheck PRIVATE ds2fix_core Zydis)
endif()

if(DS2FIX_BUILD_TESTS)
    FetchContent_Declare(doctest
        URL https://github.com/doctest/doctest/archive/refs/tags/v2.4.11.tar.gz
        URL_HASH SHA256=632ed2c05a7f53fa961381497bf8069093f0d6628c5f26286161fbd32a560186)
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
        tests/test_shadows.cpp
        tests/test_projmath.cpp
        tests/test_textscroll.cpp
        tests/test_navprompts.cpp
        tests/test_cursor.cpp
        tests/test_audio.cpp
        tests/test_xaudiogate.cpp
        tests/test_captions.cpp
        tests/test_narration.cpp
        tests/test_gearlist.cpp
        tests/test_foundry.cpp
        tests/test_balls.cpp
        tests/test_probes.cpp
        tests/test_barrier.cpp
        tests/test_arena.cpp
        tests/test_buildcheck.cpp
        tests/test_cutsceneskip.cpp
        tests/test_randomizer.cpp
        tests/test_keycombos.cpp
        tests/test_radialmenu.cpp
        tests/test_testinput.cpp
        tests/test_smoothmove.cpp
        tests/test_sacrifice.cpp
        tests/test_shopkeys.cpp
        tests/test_rename.cpp
        tests/test_inventory.cpp
        tests/test_dollrotate.cpp
        tests/test_scaling.cpp
        tests/test_smallfixes.cpp
        tests/test_tpslash.cpp
        tests/test_stringtable.cpp
        tests/test_appearance.cpp
        tests/test_presets.cpp
        tests/test_hudpresets.cpp
        tests/test_hudstart.cpp
        tests/test_hudhide.cpp
        tests/test_itemhelp.cpp
        tests/test_possessedframe.cpp
        tests/test_shopnames.cpp
        tests/test_savebackup.cpp
        tests/test_diag.cpp
        tests/test_software.cpp
        tests/test_recent.cpp
        tests/test_loadtimes.cpp
        tests/test_fastunpack.cpp
        tests/test_title.cpp
        tests/test_padcache.cpp
        tests/test_inputlatch.cpp
        tests/test_traversallog.cpp
        tests/test_gnomad.cpp
        tests/test_transition.cpp
        tests/test_ngplus.cpp
        tests/test_chestbands.cpp
        tests/test_cutweapons.cpp
        tests/test_dust.cpp
        tests/test_envvolume.cpp
        tests/test_introlo.cpp
        tests/test_dialogskip.cpp
        tests/test_probeskip.cpp
        tests/test_exitwait.cpp
        tests/test_renderer.cpp
        tests/test_scriptfixes.cpp
        tests/test_leveldefer.cpp
        tests/test_jumpcam.cpp
        tests/test_campause.cpp
        tests/test_menuclose.cpp
        tests/test_pauserows.cpp
        tests/test_aimpitch.cpp
        tests/test_horseaim.cpp
        tests/test_padglyphs.cpp
        tests/test_enemyinfo.cpp
        tests/test_where.cpp
        tests/test_legendrows.cpp
        tests/test_bloom.cpp
        tests/test_aniso.cpp
        tests/test_picture.cpp
        tests/test_renderscale.cpp
        tests/test_splitteraim.cpp
        tests/test_splitterclick.cpp
        tests/test_gearowner.cpp
        tests/test_gunpress.cpp
        tests/test_blackbars.cpp
        tests/test_modpage.cpp
        tests/test_version.cpp
        tests/test_bosses.cpp
        tests/test_lift.cpp
        tests/test_splitcam.cpp
        tests/test_menuhealth.cpp
        tests/test_dialogwide.cpp
        tests/test_popup.cpp
        tests/test_minimap.cpp
        tests/test_minimapmove.cpp
        tests/test_climb.cpp
        tests/test_polejump.cpp
        tests/test_animwindow.cpp
        tests/test_mapicons.cpp
        tests/test_photomode.cpp
        tests/test_accvisual.cpp
        tests/test_subtitles.cpp
        tests/test_promptsubs.cpp
        tests/test_accessinput.cpp
        tests/test_gearcombo.cpp
        tests/test_padbinds.cpp
        tests/test_perf.cpp
        tests/test_stall.cpp
        tests/test_darken.cpp
        tests/test_pace.cpp
        tests/test_pausestill.cpp
        tests/test_hookrace.cpp
        tests/stubs.cpp)
    target_link_libraries(ds2fix_tests PRIVATE ds2fix_core ds2fix_settings doctest::doctest safetyhook zlibstatic)
    target_compile_definitions(ds2fix_tests PRIVATE DS2FIX_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
    # The tests run in a second: built without optimisation (see DS2FIX_NO_OPTIMIZE above); the code they link from
    # ds2fix_core and ds2fix_settings is the optimised build the DLL uses. doctest and common standard headers are
    # precompiled; test_main.cpp builds doctest's runner (a define before the include), so it can't use them.
    set_target_properties(ds2fix_tests PROPERTIES DS2FIX_NO_OPTIMIZE ON)
    target_precompile_headers(ds2fix_tests PRIVATE <doctest/doctest.h> <algorithm> <cmath> <cstring> <format> <string> <vector>)
    set_source_files_properties(tests/test_main.cpp PROPERTIES SKIP_PRECOMPILE_HEADERS ON)
    add_test(NAME unit COMMAND ds2fix_tests)
    # Mod Settings layout preview (tools/modpreview): every tab at every screen of the unit tests as SVG files.
    add_executable(modpreview tools/modpreview/main.cpp tests/stubs.cpp)
    target_link_libraries(modpreview PRIVATE ds2fix_core ds2fix_settings)
    # XAudio2 2.7 device-loss deadlock with the real XAudio2_7.dll (tools/xaudiorepro): "xaudiorepro" must hang (exit 1),
    # "xaudiorepro fix" must not (exit 0); exit 2 = can't run on this machine. Local check (docs/regression.md).
    add_executable(xaudiorepro tools/xaudiorepro/main.cpp src/xaudiopatch.cpp)
    target_include_directories(xaudiorepro PRIVATE src)
    target_link_libraries(xaudiorepro PRIVATE ole32)
endif()
