# Testing

Status: draft for M0 - refined in the milestone that implements it

Tests run locally with `ctest`. There is no CI and no hosted test run.

## What we test

Write only tests that catch a real regression or guard core behaviour:

- Config and profile loading (valid, missing fields, unknown version, bad JSON).
- IPC protocol (frame round-trip, version mismatch, oversized payload).
- Manifest parsing (good manifest, missing field, wrong type, API version mismatch).
- Lua sandbox limits (blocked libraries, memory and instruction limits, error isolation).
- Permissions (missing permission fails a call, revoked permission reloads).
- Update asset selection (`dynamic-island-Setup-<version>.exe` found, no installer available, wrong asset ignored).
- Performance gates (idle: no redraws, no polls; glass mode `off` GPU budget).

Do not add tests for trivial getters, simple wrappers or formatting helpers. Delete weak or duplicate tests freely.

## Layout

- `Tests/unit/` mirrors the target folder it tests.
- `Tests/integration/` holds tests that span targets (IPC between app and hook model, manifest load and run).
- `Tests/fixtures/` holds small fixture files: configs, manifests, theme JSON, sample payloads.

Catch2 v3 is the test framework. The test list lives in CTest. Test commands are set in M1.

## Performance gate

- A test or benchmark script measures the rules that can be checked without a human: no timers when idle, no redraws when hidden, frame timing in glass mode `off`.
- The full numbers in `Docs/Performance.md` are checked manually on the reference laptop before each release.
- A failing gate blocks the release until the cause is fixed or a new decision is recorded.

## Manual checklist

Run before a milestone release (the milestone's checklist in `Agents/Roadmap.md` is the minimum):

- The app starts, starts once, and registers autostart.
- Both modes and all three glass modes switch live; theme reloads without restart.
- The changed surfaces of the milestone work with real data.
- Idle budgets hold (CPU, RAM, GPU) and animations hold 60 FPS on integrated graphics.
- No error in the log at startup.

## Review agent

- After every large feature (a new surface, a new subsystem, or a set of related components) and after every finished milestone, start a fresh reviewer agent with no context of the implementation.
- The reviewer reads the repo and reports issues and bad design. It changes nothing.
- The working agent fixes the real findings, records them in `Agents/Memory.md` (and `Agents/Decisions.md` when a decision changes), then releases if the milestone is finished.
- A milestone is not released with an open finding.

## No CI

- No workflow files. `git ls-files` must never show `.github/workflows/`.
