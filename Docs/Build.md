# Build

Status: implemented in M3

Builds run locally only. There is no CI and no hosted build.

## Toolchain

- C++20, MSVC v143 (compiler version 19.40 or newer).
- Windows 11 22H2 or newer (build 22621 or newer).
- Windows SDK 10.0.26100 or newer.
- CMake 3.28 or newer.
- Ninja Multi-Config generator.
- vcpkg in manifest mode (`vcpkg.json`). The dependency list stays short: WIL, C++/WinRT, MinHook, nlohmann/json, Lua 5.4, spdlog, cpp-httplib, Catch2 v3.
- Compiler flags: `/W4 /WX` and `/permissive-`. A warning is an error.

## vcpkg

- `VCPKG_ROOT` points to the local vcpkg clone.
- `vcpkg.json` pins baseline `e456309491fd875487bf02b8a0dca76c1b1b00cc` and lists only the dependencies a milestone needs. M1 uses nlohmann-json, spdlog and Catch2.
- The triplet overlay `CMake/triplets/x64-windows-island.cmake` pins the MSVC v143 toolset (`VCPKG_PLATFORM_TOOLSET=v143`) so dependency binaries match the app toolchain.
- Dependencies install to `build/vcpkg_installed` and are shared by both presets.
- C++/WinRT headers come from the Windows SDK (`cppwinrt` folder in the SDK include directory). No vcpkg package is needed.

## Presets

`CMakePresets.json` defines configure, build and test presets for `x64-debug` and `x64-release`. Both use Ninja Multi-Config with the `Debug;Release` configurations.

## Commands

Run from an x64 Native Tools Command Prompt for Visual Studio with the v143 toolset, with `VCPKG_ROOT` set and a real `ninja.exe` first on `PATH`:

- Configure: `cmake --preset x64-debug` (or `x64-release`)
- Build: `cmake --build --preset x64-debug` (or `x64-release`)
- Test: `ctest --preset x64-debug` (or `x64-release`)

The app is `build/<preset>/<Config>/dynamic-island.exe`. The build copies `Assets/` next to the exe.

Local run overrides: `ISLAND_DATA_DIR` and `ISLAND_LOG_DIR` replace the data and log folders. Local flags: `--glass off|blur|liquid`, `--mode island|pill|bar`, `--notification` (show a sample notification), `--edit` (start in edit mode), `--animate` (start the timer live activity), `--launcher` (open the centered launcher window), `--launcher-query <text>` (open the launcher window with a query), `--overlay`, `--no-autostart`, `--exit-after-ms <n>`.

## Shader compilation

- `Src/ui/shaders/liquid_glass.hlsl` is the pixel shader (`ps_4_0`) for the `liquid` glass mode (D-025). It is compiled at build time, never loaded or compiled at runtime.
- CMake finds `fxc.exe` in the Windows SDK (`%WindowsSdkVerBinPath%x64`, or next to `mt.exe`) and derives the SDK `Include/<version>/um` folder for `d2d1effecthelpers.hlsli`. Configure fails with a clear error if either is missing.
- A custom command compiles the shader with `/nologo /O3 /T ps_4_0 /E main /D D2D_ENTRY=main` into `build/<preset>/generated/shaders/liquid_glass_shader.hpp` (byte array `island_liquid_glass_ps`) and `.cso`; target `island_liquid_glass_shader` runs before `island_ui` builds.
- The generated header is private to `island_ui` and embedded in the static library, so the exe needs no `.cso` or `.hlsl` file at runtime.

## Targets

See `Docs/Architecture.md` for the target table. From M1 on, the build produces:

- Static libs: `island_core`, `island_platform`, `island_ui`, `island_ipc`, `island_widgets`, `island_notifications`, `island_launcher`, `island_hook_core`.
- Executables: `dynamic-island.exe`, `dynamic-island-cli.exe`.
- DLL: `island-hook.dll`.
- Sample extension (Lua and native sample from `Sdk/`).
- Tests (Catch2 v3).

M1 builds `island_core`, `island_platform`, `island_ui`, `dynamic-island.exe`, `dynamic-island-cli.exe` and `island_tests`. M2 adds `island_shell` and `island_components`. M3 adds `island_launcher`. The other targets land with their milestones. M2 uses OS APIs only for media sessions (WinRT `Windows.Media.Control`, SDK C++/WinRT headers, `windowsapp.lib`), HTTP (WinHTTP), Core Audio, monitor brightness (DXVA2), network table (`iphlpapi`) and PDH; no new vcpkg package. M3 uses shell APIs (`shell32`, `shlobj`, `shlguid`, `ole32` for shortcuts, the Apps folder and app activation), the registry (`advapi32`) and `user32` for the keyboard hook; no new vcpkg package.

## Version

`VERSION` in the repo root is the single source of truth. CMake reads it and generates `island/core/version_generated.hpp` from `CMake/version_generated.hpp.in`. `Tools/bump-version.py <major.minor.patch>` edits `VERSION` and the `version` field of `vcpkg.json` and prints the new value. Re-run configure after a version bump so the generated header updates.

## Code style

- `.clang-format`: LLVM base, 4-space indent, 100 columns.
- `.editorconfig`: UTF-8, LF, 4 spaces, final newline.
- `Tools/format.sh` runs clang-format over the C++ sources. Run it before a commit.
- Warnings are errors (`/W4 /WX`). A clang-tidy config is not set up yet.

## Local builds only

- No GitHub Actions and no hosted CI. Do not add a workflow file.
- A release is prepared from a clean local release build and a passing local `ctest` run (`Docs/Releases.md`).
