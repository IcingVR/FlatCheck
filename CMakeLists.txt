cmake_minimum_required(VERSION 3.22)
project(FlatCheck VERSION 0.2.0 LANGUAGES C CXX)

# Build Microsoft's C++ runtime in, so the plugin loads on PCs that don't have it installed.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(APPLE)
    enable_language(OBJC OBJCXX)
endif()

# FlatCheck is a fork of Earware (https://github.com/AilaScott/Earware).
# The original plugin still lives in plugins/Earware and can be built with
# -DBUILD_EARWARE=ON. It needs the WebView2 SDK on Windows, FlatCheck does not.
option(BUILD_EARWARE "Also build the original Earware plugin" OFF)
option(FLATCHECK_BUILD_TESTS "Build FlatCheck's tests" ON)

# JUCE is the git submodule in _tools/JUCE. Point this somewhere else to share
# one copy between projects, or to keep Windows paths under 260 characters.
set(FLATCHECK_JUCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/_tools/JUCE" CACHE PATH "Folder containing JUCE 8.0.12")

if(NOT EXISTS "${FLATCHECK_JUCE_DIR}/CMakeLists.txt")
    message(FATAL_ERROR "JUCE is missing at ${FLATCHECK_JUCE_DIR}. Run: git submodule update --init --recursive")
endif()

if(BUILD_EARWARE AND WIN32)
    set(JUCE_USE_WIN_WEBVIEW2 ON CACHE BOOL "" FORCE)
    add_definitions(-DJUCE_USE_WIN_WEBVIEW2=1)
endif()

if(BUILD_EARWARE)
    set(JUCE_DIR "${FLATCHECK_JUCE_DIR}")
    include(cmake/EarwareLinuxFix.cmake)
endif()

add_subdirectory("${FLATCHECK_JUCE_DIR}" "${CMAKE_CURRENT_BINARY_DIR}/JUCE")

add_subdirectory(plugins/FlatCheck)
if(BUILD_EARWARE)
    add_subdirectory(plugins/Earware)
endif()