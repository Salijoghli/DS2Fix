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
    src/crashlog.cpp
    src/fixes/worldmap.cpp
    src/fixes/damagenumbers.cpp
    src/fixes/framelimiter.cpp
    src/fixes/borderless.cpp
    src/fixes/introvideos.cpp
    src/fixes/fov.cpp
    src/fixes/hud.cpp
    src/dinput8.def)
target_link_libraries(DS2Fix PRIVATE ds2fix_core safetyhook dbghelp psapi)
set_target_properties(DS2Fix PROPERTIES OUTPUT_NAME "dinput8")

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
        tests/test_borderless.cpp)
    target_link_libraries(ds2fix_tests PRIVATE ds2fix_core doctest::doctest)
    target_compile_definitions(ds2fix_tests PRIVATE DS2FIX_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
    add_test(NAME unit COMMAND ds2fix_tests)
endif()
