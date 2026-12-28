# dynamic-island

A standalone Windows 11 app that draws a macOS-style Dynamic Island and top bar, and replaces the Windows taskbar with a custom dock. It is written in C++20 with Direct2D and DirectComposition.

**Status:** Milestone M1 is done. The app starts as a single instance, registers autostart, shows a transparent `island_ui` test window with a squircle shape, switches the three glass modes (off, blur, liquid) live, hot-reloads config and theme, and has a performance overlay and a CLI skeleton. The island and bar surfaces come in M2.

- Agent guide: [AGENTS.md](AGENTS.md)
- Documentation: [Docs/](Docs/)
- Build instructions: [Docs/Build.md](Docs/Build.md)
- Roadmap: [Agents/Roadmap.md](Agents/Roadmap.md)
- Binding design guide: [Docs/Design.md](Docs/Design.md)

M1 test window: `1`/`2`/`3` switch glass mode off/blur/liquid, `Space` toggles the test animation, `O` toggles the performance overlay, `Esc` closes.

**License:** MIT. See [LICENSE](LICENSE).
