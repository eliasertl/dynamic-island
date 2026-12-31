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
find_package(unofficial-lua CONFIG REQUIRED)

# fxc from the Windows SDK compiles the liquid glass HLSL shader at build time.
set(_island_fxc_hints)
if(DEFINED ENV{WindowsSdkVerBinPath})
    list(APPEND _island_fxc_hints "$ENV{WindowsSdkVerBinPath}x64")
endif()
find_program(ISLAND_FXC_EXECUTABLE NAMES fxc HINTS ${_island_fxc_hints})
if(NOT ISLAND_FXC_EXECUTABLE AND CMAKE_MT)
    get_filename_component(_island_sdk_bin_dir "${CMAKE_MT}" DIRECTORY)
    find_program(ISLAND_FXC_EXECUTABLE NAMES fxc PATHS "${_island_sdk_bin_dir}" NO_DEFAULT_PATH)
endif()
if(NOT ISLAND_FXC_EXECUTABLE)
    message(FATAL_ERROR "fxc.exe not found; configure from an x64 Visual Studio Developer Command Prompt")
endif()
# Derive the SDK um include folder (for d2d1effecthelpers.hlsli) from the fxc path:
# <SDK>/bin/<version>/x64/fxc.exe -> <SDK>/Include/<version>/um
get_filename_component(_island_fxc_dir "${ISLAND_FXC_EXECUTABLE}" DIRECTORY)
get_filename_component(_island_sdk_version_dir "${_island_fxc_dir}" DIRECTORY)
get_filename_component(_island_sdk_version "${_island_sdk_version_dir}" NAME)
get_filename_component(_island_sdk_bin_root "${_island_sdk_version_dir}" DIRECTORY)
get_filename_component(_island_sdk_root "${_island_sdk_bin_root}" DIRECTORY)
set(ISLAND_D2D_SHADER_INCLUDE "${_island_sdk_root}/Include/${_island_sdk_version}/um")
set(ISLAND_CPPWINRT_INCLUDE "${_island_sdk_root}/Include/${_island_sdk_version}/cppwinrt")
if(NOT EXISTS "${ISLAND_D2D_SHADER_INCLUDE}/d2d1effecthelpers.hlsli")
    message(FATAL_ERROR "d2d1effecthelpers.hlsli not found in '${ISLAND_D2D_SHADER_INCLUDE}'")
endif()
set(ISLAND_SHADER_GENERATED_DIR "${CMAKE_BINARY_DIR}/generated/shaders")
set(ISLAND_LIQUID_GLASS_HLSL "${CMAKE_CURRENT_SOURCE_DIR}/Src/ui/shaders/liquid_glass.hlsl")
add_custom_command(
    OUTPUT "${ISLAND_SHADER_GENERATED_DIR}/liquid_glass_shader.hpp"
           "${ISLAND_SHADER_GENERATED_DIR}/liquid_glass_shader.cso"
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${ISLAND_SHADER_GENERATED_DIR}"
    COMMAND "${ISLAND_FXC_EXECUTABLE}" /nologo /O3 /T ps_4_0 /E main /D D2D_ENTRY=main
            /I "${ISLAND_D2D_SHADER_INCLUDE}"
            /Fo "${ISLAND_SHADER_GENERATED_DIR}/liquid_glass_shader.cso"
            /Fh "${ISLAND_SHADER_GENERATED_DIR}/liquid_glass_shader.hpp"
            /Vn island_liquid_glass_ps "${ISLAND_LIQUID_GLASS_HLSL}"
    DEPENDS "${ISLAND_LIQUID_GLASS_HLSL}"
    COMMENT "Compiling liquid glass shader"
    VERBATIM)

function(island_configure_target target)
    target_compile_definitions(${target} PRIVATE UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN)
    target_compile_options(${target} PRIVATE /W4 /WX /permissive- /utf-8 /Zc:__cplusplus)
    target_compile_features(${target} PRIVATE cxx_std_20)
endfunction()

# island_core: config, paths, logging, theme tokens, version. Depends on no internal target.
add_library(island_core STATIC
    Src/core/src/config.cpp
    Src/core/src/layout.cpp
    Src/core/src/log.cpp
    Src/core/src/paths.cpp
    Src/core/src/profiles.cpp
    Src/core/src/text.cpp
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
    Src/platform/win/src/audio_outputs.cpp
    Src/platform/win/src/autostart.cpp
    Src/platform/win/src/bluetooth.cpp
    Src/platform/win/src/brightness.cpp
    Src/platform/win/src/file_watcher.cpp
    Src/platform/win/src/gfx.cpp
    Src/platform/win/src/http.cpp
    Src/platform/win/src/perf.cpp
    Src/platform/win/src/quick_settings.cpp
    Src/platform/win/src/screen_capture.cpp
    Src/platform/win/src/single_instance.cpp
    Src/platform/win/src/system.cpp
    Src/platform/win/src/volume.cpp
    Src/platform/win/src/wifi.cpp)
target_include_directories(island_platform PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/Src/platform/include")
target_include_directories(island_platform PRIVATE "${ISLAND_CPPWINRT_INCLUDE}")
target_link_libraries(island_platform PUBLIC
    island_core
    advapi32 bthprops d2d1 d3d11 dcomp dwrite dxva2 dxgi dxguid gdi32 ole32 pdh psapi user32
    winhttp winmm wlanapi
    PRIVATE windowsapp)
island_configure_target(island_platform)

# island_ui: retained toolkit on Direct2D/DirectWrite/DirectComposition.
add_library(island_ui STATIC
    Src/ui/src/geometry.cpp
    Src/ui/src/liquid_glass.cpp
    Src/ui/src/renderer.cpp
    Src/ui/src/shapes.cpp
    Src/ui/src/window.cpp)
target_include_directories(island_ui PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/Src/ui/include")
target_include_directories(island_ui PRIVATE "${ISLAND_SHADER_GENERATED_DIR}")
target_link_libraries(island_ui PUBLIC island_core island_platform dwmapi)
island_configure_target(island_ui)
add_custom_target(island_liquid_glass_shader
    DEPENDS "${ISLAND_SHADER_GENERATED_DIR}/liquid_glass_shader.hpp")
add_dependencies(island_ui island_liquid_glass_shader)

# island_shell: surface geometry and layout animation for island and bar modes.
add_library(island_shell STATIC
    Src/shell/src/control_panel.cpp
    Src/shell/src/surface.cpp)
target_include_directories(island_shell PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/Src/shell/include")
target_link_libraries(island_shell PUBLIC island_ui)
island_configure_target(island_shell)

# island_launcher: launcher trigger hook, search providers, ranking, actions (M3).
add_library(island_launcher STATIC
    Src/launcher/src/action_registry.cpp
    Src/launcher/src/apps.cpp
    Src/launcher/src/files.cpp
    Src/launcher/src/history.cpp
    Src/launcher/src/icons.cpp
    Src/launcher/src/key_hook.cpp
    Src/launcher/src/search.cpp
    Src/launcher/src/settings.cpp
    Src/launcher/src/trigger.cpp)
target_include_directories(island_launcher PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/Src/launcher/include")
target_link_libraries(island_launcher PUBLIC island_ui PRIVATE ole32 shell32 advapi32 user32)
island_configure_target(island_launcher)

# island_widgets: manifest, sandboxed Lua host, native C ABI host, extension manager, updates (M4).
add_library(island_widgets STATIC
    Src/widgets/src/extension.cpp
    Src/widgets/src/extension_manager.cpp
    Src/widgets/src/manifest.cpp
    Src/widgets/src/updates.cpp)
target_include_directories(island_widgets PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/Src/widgets/include")
target_include_directories(island_widgets PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/Sdk/cpp")
target_link_libraries(island_widgets PUBLIC island_ui unofficial::lua::lua)
island_configure_target(island_widgets)

# Native C ABI sample extension: builds Sdk/cpp/sample-extension/plugin.cpp into plugin.dll
# next to its manifest so tests and the extension manager can install it from one folder.
add_library(island_sample_extension SHARED Sdk/cpp/sample-extension/plugin.cpp)
set_target_properties(island_sample_extension PROPERTIES
    OUTPUT_NAME "plugin"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/samples/native"
    LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/samples/native"
    ARCHIVE_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/samples/native")
island_configure_target(island_sample_extension)
add_custom_command(TARGET island_sample_extension POST_BUILD
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different
        "${CMAKE_CURRENT_SOURCE_DIR}/Sdk/cpp/sample-extension/manifest.json"
        "$<TARGET_FILE_DIR:island_sample_extension>/manifest.json"
    COMMENT "Copying native sample manifest")

# Test-only plugin that reports a wrong ABI version to prove the host refuses it.
add_library(island_bad_abi_extension SHARED Tests/fixtures/native-bad-abi/plugin.cpp)
set_target_properties(island_bad_abi_extension PROPERTIES
    OUTPUT_NAME "plugin"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/samples/bad-abi"
    LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/samples/bad-abi"
    ARCHIVE_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/samples/bad-abi")
island_configure_target(island_bad_abi_extension)

# island_components: built-in M2 components.
add_library(island_components STATIC
    Src/components/battery/battery.cpp
    Src/components/bluetooth/bluetooth.cpp
    Src/components/clock/clock.cpp
    Src/components/controlpanel/controlpanel.cpp
    Src/components/launcher/launcher.cpp
    Src/components/layout/layout.cpp
    Src/components/media/media.cpp
    Src/components/notes/notes.cpp
    Src/components/sysmon/sysmon.cpp
    Src/components/timers/timers.cpp
    Src/components/volume/volume.cpp
    Src/components/weather/weather.cpp
    Src/components/wifi/wifi.cpp
    Src/components/worldclock/worldclock.cpp)
target_include_directories(island_components PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/Src/components/include"
    "${CMAKE_CURRENT_SOURCE_DIR}/Src/components")
target_include_directories(island_components PRIVATE "${ISLAND_CPPWINRT_INCLUDE}")
target_link_libraries(island_components PUBLIC island_ui
    PRIVATE iphlpapi pdh shell32 windowsapp)
island_configure_target(island_components)

# dynamic-island.exe: app entry.
add_executable(dynamic-island WIN32
    Src/app/control_panel.cpp
    Src/app/glass_lab.cpp
    Src/app/main.cpp
    Src/app/perf_overlay.cpp
    Src/app/perf_overlay.hpp
    Src/app/settings_window.cpp
    Src/app/app.manifest)
target_link_libraries(dynamic-island PRIVATE island_ui island_shell island_components island_launcher
    island_widgets windowscodecs)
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
        Tests/unit/components/test_launcher.cpp
        Tests/unit/components/test_timers.cpp
        Tests/unit/core/test_config.cpp
        Tests/unit/core/test_layout.cpp
        Tests/unit/core/test_profiles.cpp
        Tests/unit/core/test_theme.cpp
        Tests/unit/core/test_version.cpp
        Tests/unit/launcher/test_icons.cpp
        Tests/unit/launcher/test_search.cpp
        Tests/unit/launcher/test_trigger.cpp
        Tests/unit/platform/test_quick_settings.cpp
        Tests/unit/platform/test_screen_capture.cpp
        Tests/unit/shell/test_control_panel.cpp
        Tests/unit/shell/test_surface.cpp
        Tests/unit/ui/test_frame_scheduler.cpp
        Tests/unit/ui/test_layout.cpp
        Tests/unit/ui/test_shapes.cpp
        Tests/unit/widgets/test_manifest.cpp
        Tests/unit/widgets/test_lua.cpp
        Tests/unit/widgets/test_extensions.cpp
        Tests/unit/widgets/test_updates.cpp)
    target_link_libraries(island_tests PRIVATE island_core island_ui island_shell island_components
        island_launcher island_widgets Catch2::Catch2WithMain)
    add_dependencies(island_tests island_sample_extension island_bad_abi_extension)
    target_compile_definitions(island_tests PRIVATE ISLAND_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}"
        ISLAND_SAMPLE_EXTENSION_DIR="$<TARGET_FILE_DIR:island_sample_extension>"
        ISLAND_BAD_ABI_EXTENSION_DIR="$<TARGET_FILE_DIR:island_bad_abi_extension>")
    island_configure_target(island_tests)
    add_test(NAME island_tests COMMAND $<TARGET_FILE:island_tests>)
endif()
