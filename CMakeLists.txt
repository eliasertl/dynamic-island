cmake_minimum_required(VERSION 3.28)

file(READ "${CMAKE_CURRENT_SOURCE_DIR}/VERSION" ISLAND_VERSION)
string(STRIP "${ISLAND_VERSION}" ISLAND_VERSION)
string(REPLACE "." ";" ISLAND_VERSION_PARTS "${ISLAND_VERSION}")
list(LENGTH ISLAND_VERSION_PARTS ISLAND_VERSION_PART_COUNT)
if(NOT ISLAND_VERSION_PART_COUNT EQUAL 3)
    message(FATAL_ERROR "VERSION must be MAJOR.MINOR.PATCH, got '${ISLAND_VERSION}'")
endif()
list(GET ISLAND_VERSION_PARTS 0 ISLAND_VERSION_MAJOR)
list(GET ISLAND_VERSION_PARTS 1 ISLAND_VERSION_MINOR)
list(GET ISLAND_VERSION_PARTS 2 ISLAND_VERSION_PATCH)

project(dynamic-island VERSION ${ISLAND_VERSION} LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if(NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_CONFIGURATION_TYPES "Debug;Release" CACHE STRING "" FORCE)
endif()
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL")
set_property(GLOBAL PROPERTY USE_FOLDERS ON)

configure_file(
    "${CMAKE_CURRENT_SOURCE_DIR}/CMake/version_generated.hpp.in"
    "${CMAKE_BINARY_DIR}/generated/include/island/core/version_generated.hpp"
    @ONLY)

find_package(nlohmann_json CONFIG REQUIRED)
find_package(spdlog CONFIG REQUIRED)
find_package(Catch2 3 CONFIG REQUIRED)

function(island_configure_target target)
    target_compile_definitions(${target} PRIVATE UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN)
    target_compile_options(${target} PRIVATE /W4 /WX /permissive- /utf-8 /Zc:__cplusplus)
    target_compile_features(${target} PRIVATE cxx_std_20)
endfunction()

# island_core: config, paths, logging, theme tokens, version. Depends on no internal target.
add_library(island_core STATIC
    Src/core/src/config.cpp
    Src/core/src/log.cpp
    Src/core/src/paths.cpp
    Src/core/src/theme.cpp
    Src/core/src/version.cpp)
target_include_directories(island_core PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/Src/core/include"
    "${CMAKE_BINARY_DIR}/generated/include")
target_link_libraries(island_core
    PUBLIC nlohmann_json::nlohmann_json spdlog::spdlog
    PRIVATE shell32 ole32)
island_configure_target(island_core)

# island_platform: Win32/COM wrappers on island_core.
add_library(island_platform STATIC
    Src/platform/win/src/autostart.cpp
    Src/platform/win/src/file_watcher.cpp
    Src/platform/win/src/gfx.cpp
    Src/platform/win/src/perf.cpp
    Src/platform/win/src/screen_capture.cpp
    Src/platform/win/src/single_instance.cpp
    Src/platform/win/src/system.cpp)
target_include_directories(island_platform PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/Src/platform/include")
target_link_libraries(island_platform PUBLIC
    island_core
    advapi32 d2d1 d3d11 dcomp dwrite dxgi dxguid gdi32 pdh psapi user32 winmm)
island_configure_target(island_platform)

# island_ui: retained toolkit on Direct2D/DirectWrite/DirectComposition.
add_library(island_ui STATIC
    Src/ui/src/geometry.cpp
    Src/ui/src/renderer.cpp
    Src/ui/src/shapes.cpp
    Src/ui/src/window.cpp)
target_include_directories(island_ui PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/Src/ui/include")
target_link_libraries(island_ui PUBLIC island_core island_platform)
island_configure_target(island_ui)

# dynamic-island.exe: app entry.
add_executable(dynamic-island WIN32
    Src/app/main.cpp
    Src/app/perf_overlay.cpp
    Src/app/perf_overlay.hpp
    Src/app/app.manifest)
target_link_libraries(dynamic-island PRIVATE island_ui)
island_configure_target(dynamic-island)
add_custom_command(TARGET dynamic-island POST_BUILD
    COMMAND "${CMAKE_COMMAND}" -E copy_directory
        "${CMAKE_CURRENT_SOURCE_DIR}/Assets"
        "$<TARGET_FILE_DIR:dynamic-island>/Assets"
    COMMENT "Copying assets")

# dynamic-island-cli.exe: CLI skeleton.
add_executable(dynamic-island-cli Cli/main.cpp)
target_link_libraries(dynamic-island-cli PRIVATE island_core)
island_configure_target(dynamic-island-cli)

# Tests (Catch2 v3, run with ctest). Few and high-value only.
include(CTest)
if(BUILD_TESTING)
    add_executable(island_tests
        Tests/unit/core/test_config.cpp
        Tests/unit/core/test_theme.cpp
        Tests/unit/core/test_version.cpp
        Tests/unit/platform/test_screen_capture.cpp
        Tests/unit/ui/test_frame_scheduler.cpp
        Tests/unit/ui/test_layout.cpp
        Tests/unit/ui/test_shapes.cpp)
    target_link_libraries(island_tests PRIVATE island_core island_ui Catch2::Catch2WithMain)
    target_compile_definitions(island_tests PRIVATE ISLAND_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
    island_configure_target(island_tests)
    add_test(NAME island_tests COMMAND $<TARGET_FILE:island_tests>)
endif()
