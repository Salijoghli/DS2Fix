cmake_minimum_required(VERSION 3.20)
project(DS2Fix LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

include(FetchContent)
set(SAFETYHOOK_FETCH_ZYDIS ON CACHE BOOL "" FORCE)
FetchContent_Declare(safetyhook
    GIT_REPOSITORY https://github.com/cursey/safetyhook.git
    GIT_TAG v0.6.4)
FetchContent_MakeAvailable(safetyhook)

# Built as dinput8.dll: the game imports DirectInput8Create from it, so Windows loads us automatically.
add_library(DS2Fix SHARED
    src/dllmain.cpp
    src/proxy.cpp
    src/config.cpp
    src/log.cpp
    src/memory.cpp
    src/crashlog.cpp
    src/fixes/worldmap.cpp
    src/fixes/damagenumbers.cpp
    src/dinput8.def)
target_include_directories(DS2Fix PRIVATE src)
target_link_libraries(DS2Fix PRIVATE safetyhook dbghelp psapi)
target_compile_definitions(DS2Fix PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX UNICODE _UNICODE)
set_target_properties(DS2Fix PROPERTIES OUTPUT_NAME "dinput8")
