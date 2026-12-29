# Testing

Status: implemented in M1

Tests run locally with `ctest`. There is no CI and no hosted test run.

## Commands

- Build, then run `ctest --preset x64-debug` or `ctest --preset x64-release`.
- The test executable is `island_tests` (Catch2 v3). CTest runs it as one suite.

## What we test

Write only tests that catch a real regression or guard core behaviour. Current tests:

- Config: valid settings, missing fields fall back to defaults, unknown version, bad JSON, invalid values, glass mode strings (`Tests/unit/core/test_config.cpp`).
- Theme: shipped `Assets/themes/default.json` matches the built-in fallback, fixture tokens parse, missing token, spacing outside the harmonic scale, bad color, text below 11 px, harmonic membership (`Tests/unit/core/test_theme.cpp`).
- Version: `version()` matches the root `VERSION` file and is MAJOR.MINOR.PATCH (`Tests/unit/core/test_version.cpp`).
- Squircle and shapes: superellipse corners vs a circle, SDF sign, concentric radius, harmonic snapping (`Tests/unit/ui/test_shapes.cpp`).
- Grid: snapping to whole cells with gap (`Tests/unit/ui/test_layout.cpp`).
- Performance gate logic: an idle surface has no timer and no redraws, a content change draws one frame, the frame timer runs only while animating (`Tests/unit/ui/test_frame_scheduler.cpp`).

Planned with their systems: IPC protocol, manifest parsing, Lua sandbox, permissions, update asset selection.

Do not add tests for trivial getters, simple wrappers or formatting helpers. Delete weak or duplicate tests freely.

## Layout

- `Tests/unit/` mirrors the target folder it tests.
- `Tests/integration/` holds tests that span targets (IPC between app and hook model, manifest load and run).
- `Tests/fixtures/` holds small fixture files: configs, manifests, theme JSON, sample payloads.

Catch2 v3 is the test framework. The test list lives in CTest.

## Performance gate

- `FrameScheduler` tests guard the rules that can be checked without a human: no timers when idle, no redraws when hidden or idle.
- The performance overlay (key `O` in the M1 test window, or `performanceOverlay` in `settings.json`) shows FPS, frame time, CPU, RAM and GPU use.
- The full numbers in `Docs/Performance.md` are checked manually on the reference laptop before each release.
- A failing gate blocks the release until the cause is fixed or a new decision is recorded.

## Manual checklist

Run before a milestone release (the milestone's checklist in `Agents/Roadmap.md` is the minimum):

- The app starts, starts once, and registers autostart.
- Both modes and all three glass modes switch live; theme reloads without restart.
- The changed surfaces of the milestone work with real data.
- Idle budgets hold (CPU, RAM, GPU) and animations hold 60 FPS on integrated graphics.
- No error in the log at startup.

M1 test window controls: `1`/`2`/`3` switch glass mode off/blur/liquid, `Space` toggles the test animation, `O` toggles the performance overlay, `Esc` closes.

Glass checks: the shader is compiled at build time, so a build failure catches HLSL errors. With `--glass liquid`, the log must not contain `liquid glass shader unavailable`; if the effect or shader cannot be used, `liquid` logs that warning once and draws the `blur` look (blur plus tint).

## Review agent

- After every large feature (a new surface, a new subsystem, or a set of related components) and after every finished milestone, start a fresh reviewer agent with no context of the implementation.
- The reviewer reads the repo and reports issues and bad design. It changes nothing.
- The working agent fixes the real findings, records them in `Agents/Memory.md` (and `Agents/Decisions.md` when a decision changes), then releases if the milestone is finished.
- A milestone is not released with an open finding.

## No CI

- No workflow files. `git ls-files` must never show `.github/workflows/`.
