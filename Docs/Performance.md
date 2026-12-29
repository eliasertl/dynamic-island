# Performance

Status: refined in M2

These numbers are binding. A milestone does not pass if a number is not met.

## Budget

| State | Metric | Budget |
| --- | --- | --- |
| Any animation | Frame rate | 60 FPS minimum on integrated graphics, including the oldest supported Intel iGPU |
| Idle bar mode | CPU | under 0.5 % average |
| Idle bar mode | RAM | under 150 MB |
| Idle bar mode | GPU | under 2 % |
| Hidden or idle island | Redraws | none with glass `off`; with `blur` or `liquid`, only when the desktop behind changed (checked at 30 FPS or more, then every 2 s when static) |
| Hidden or idle island | GPU | under 1 % |
| Glass mode `off`, while animating | GPU | under 1 % on integrated graphics |
| Glass mode `blur` | Frame rate | 60 FPS minimum while animating; idle glass follows D-024; idle budgets of bar and island mode hold |
| Glass mode `liquid` | Frame rate | 60 FPS minimum while animating; idle glass follows D-024; idle budgets of bar and island mode hold |

"Idle" means no animation runs and no data changes.

## Rules

1. No polling when idle. No timer that wakes up and finds nothing to do. Every data source is event-driven or has a push subscription. Exception (D-024): while glass is `blur` or `liquid`, the backdrop check runs at 30 FPS to follow desktop changes and backs off to every 2 s when the desktop is static.
2. Event-driven updates: the UI redraws when a value, state or layout changes, not when a clock ticks on its own.
3. Redraw only dirty regions. A change to one widget redraws that widget's rectangle only.
4. Animate only what is visible. Off-screen or collapsed surfaces do not animate and do not redraw.
5. The frame clock stops when nothing visible animates. Hidden surfaces release their swap chain if idle.
6. Text layout and icon bitmaps are cached. They are rebuilt only on theme, DPI or size change.
7. Data source work (HTTP, CLI, file reads, shell calls) runs off the UI thread. A slow source never blocks a frame.
8. Glass mode `off` must need no GPU effect and hit its budget. It is the fallback on weak hardware and for users who choose it.
9. A performance gate in `Tests/` guards the budget from M1 on (see `Docs/Testing.md`).

## Performance overlay

- Shows FPS, frame time in milliseconds, and the app's RAM, GPU and CPU use.
- Lives in debug builds and can be turned on in Settings > About.
- The overlay itself must not change the measured numbers in idle state: it samples instead of redrawing every frame when the overlay is closed, and it stops sampling when hidden.

## Measuring

- Benchmarks live in `Tools/` and run locally. There is no CI.
- The reference machine is the owner's laptop with integrated Intel graphics. Numbers must also be checked on the oldest supported Intel iGPU the owner can reach.
- A measurement is read after 60 s idle for idle budgets and during a scripted animation for frame rate.
- Recovery: if a change breaks a budget, fix the cause or revert the change. Do not raise the budget without a new decision in `Agents/Decisions.md`.

## M2 notes and local measurements

- Surface changes (mode or content width, and cards opening/closing below the line) animate with the theme's `mediumMs` duration (ease-out) on the frame clock; the frame timer stops when the animation ends. Windows "show animations" off snaps instantly.
- The system monitor component samples once per second while it is enabled and redraws only when a shown value changes. This is the one intentional periodic data source; it keeps idle bar mode well inside the budget (debug build, local machine, 144 dpi: CPU 0.0-0.2 %, RAM 77 MB, GPU 0.02-0.10 %).
- Media is event-driven through SMTC session events; volume is event-driven through Core Audio callbacks; clock and world clock tick at minute boundaries; weather refreshes every 30 minutes with backoff after errors.
- A release measurement on the reference laptop with the oldest supported Intel iGPU is still pending (see open questions).

## Open questions

- Confirm the `liquid` glass shader (one Gaussian blur plus one custom pixel shader pass, D-025) at 60 FPS and the idle budgets on the oldest Intel iGPU (see `Agents/Research/rendering-and-glass.md`). Owner: M2.
- GPU use is read from the Windows GPU Engine performance counters (`\GPU Engine(*)\Utilization Percentage`, own process) by the performance overlay and cross-checked in Windows Task Manager. Owner: M1, resolved.
