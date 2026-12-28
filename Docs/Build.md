# Build

Status: draft for M0 - refined in the milestone that implements it

Builds run locally only. There is no CI and no hosted build.

## Toolchain

- C++20, MSVC v143 (compiler version 19.40 or newer).
- Windows 11 22H2 or newer (build 22621 or newer).
- Windows SDK 10.0.26100 or newer.
- CMake 3.28 or newer.
- Ninja Multi-Config generator.
- vcpkg in manifest mode (`vcpkg.json`). The dependency list stays short: WIL, C++/WinRT, MinHook, nlohmann/json, Lua 5.4, spdlog, cpp-httplib, Catch2 v3.
- Compiler flags: `/W4 /WX` and `/permissive-`. A warning is an error.

## Presets

`CMakePresets.json` defines configure, build and test presets for `x64-debug` and `x64-release` (with `relwithdebinfo` only if needed). Preset names are fixed in M1.

These files do not exist yet (M1): `CMakeLists.txt`, `CMakePresets.json`, `vcpkg.json`, `CMake/` helpers, the version header template.

## Commands

Set in M1. Expected shape:

- Configure: `cmake --preset <configure-preset>`
- Build: `cmake --build --preset <build-preset>`
- Test: `ctest --preset <test-preset>`

Commands are added to this file, `AGENTS.md` and `README.md` in M1.

## Targets

See `Docs/Architecture.md` for the target table. From M1 on, the build produces:

- Static libs: `island_core`, `island_platform`, `island_ui`, `island_ipc`, `island_widgets`, `island_notifications`, `island_launcher`, `island_hook_core`.
- Executables: `dynamic-island.exe`, `dynamic-island-cli.exe`.
- DLL: `island-hook.dll`.
- Sample extension (Lua and native sample from `Sdk/`).
- Tests (Catch2 v3).

## Version

`VERSION` in the repo root is the single source of truth for the version. CMake reads it in M1 and writes a version header from the template in `CMake/`. See `Docs/Releases.md`.

## Code style

- `.clang-format`: LLVM base, 4-space indent, 100 columns.
- `.editorconfig`: UTF-8, LF, 4 spaces, final newline.
- clang-tidy config is planned for M1.
- `Tools/` holds the format helper. Run it before a commit.

## Local builds only

- No GitHub Actions and no hosted CI. Do not add a workflow file.
- A release is prepared from a clean local release build and a passing local `ctest` run (`Docs/Releases.md`).

## Open questions

- vcpkg baseline commit and the exact preset names. Owner: M1.
- Whether C++/WinRT headers come from the Windows SDK or from a vcpkg package. Owner: M1.
