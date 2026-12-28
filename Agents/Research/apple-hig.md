# Apple HIG Notes

Public Apple Human Interface Guidelines pages were used as background for `Docs/Design.md`. Where the HIG and our binding design guide differ (for example, we use three glass modes), `Docs/Design.md` wins. Text below is a short paraphrase of public Apple HIG pages, not copied text.

## What we know

Links: all on `https://developer.apple.com/design/human-interface-guidelines/`. The table below lists the 17 public HIG pages we reviewed and the rule each one supports in `Docs/Design.md`.

### Pages reviewed and rules adopted

| HIG page | URL | Notes | Rule adopted in `Docs/Design.md` |
| --- | --- | --- | --- |
| App Shortcuts | `/app-shortcuts` | Up to 10 shortcuts per app, few quick actions, short titles, predictable order. | Up to 10 shortcuts and up to 4 quick actions per app; most useful first, then most used; icon per action; no app name or emoji as icon. |
| Controls | `/controls` | Controls stay predictable; labels are short; state is visible. | Toggles show symbol, title, value and a tinted on-state; a symbol for on and off. |
| Live Activities | `/live-activities` | Compact, minimal and expanded forms; start for tasks with a clear start and end; update only on change; end at once; no sensitive data. | Up to three live activities in the island (one attached, others detached); under 8 h; update only on change; end at once; one main action at most; no sensitive data. |
| Notifications | `/notifications` | Short title, clear body, actions that do real work, respect Focus, no sensitive data. | Short title and clear body, actions do real work, destructive last in red; no sensitive data; Focus/DND holds alerts back. |
| Status bars | `/status-bars` | Status items are compact, icon-first, essential items get space, details open on demand. | Status items icon-first and compact, state symbol for on/off, essential items get space first, details in a menu or small anchored panel. |
| Widgets | `/widgets` | Small, medium and large sizes when each adds value; clear density; content updates without noise. | small/medium/large only when each adds value; minimum text 11 px; 16 px margin (11 px tight groups); update content animates up to 2 s; reading-order alignment. |
| The menu bar | `/the-menu-bar` | Menus are short, grouped, predictable; most used items first. | Bar menus: short verb labels, most used first, about three groups, one submenu level, unavailable items dimmed. |
| Menus | `/menus` | Short labels, groups, one submenu level; shortcuts belong in menus, not context menus. | Normal menus dim unavailable items; shortcuts shown in menu-button menus; all menus built with `island_ui` squircles and glass. |
| Context menus | `/context-menus` | Short verb labels, hide unavailable items, no keyboard shortcuts, most used first. | Context menus hide unavailable items, no shortcuts, destructive last in red. |
| Home Screen quick actions | `/home-screen-quick-actions` | A few quick actions on the app entry, short verb titles, order by usefulness. | Up to 4 quick actions per app with short verb title and optional subtitle; predictable order. |
| Layout | `/layout` | Grid, alignment, consistent margins, readable density. | Harmonic scale 4, 8, 12, 16, 24, 32 px at 100 %; concentric radii (inner = outer - padding); 16 px / 11 px margins. |
| Materials | `/materials` | Materials sit on the functional layer, behind content; provide fallbacks; respect contrast and reduced transparency. | Three glass modes (`off` fallback, `blur`, `liquid`); glass only on the functional layer, never inside content; `off` always available; high contrast replaces theme colors. |
| Motion | `/motion` | Purposeful, short, interruptible, not decorative, respect Reduce Motion. | Short, purposeful, interruptible motion; never the only signal; none on frequent actions; respect Windows "show animations"; no decorative loops; layout changes animate. |
| Settings | `/settings` | Few settings with good defaults, options near the task, remember place. | Settings opens on the last pane, title shows the pane, task options sit in the task, follow Windows system settings. |
| Drag and drop | `/drag-and-drop` | Clear drag image, highlight drop targets, handle failure and multiple items. | Translucent drag image, highlight valid target, animate back or fade on failed drop, count badge for many items, progress for slow transfers, undo where possible. |
| Searching | `/searching` | One search place, clear scope, recent searches, clear-history option. | One search place, visible scope, recent searches with clear-history option. |
| Managing notifications | `/managing-notifications` | Let people control notifications and Focus; do not lose notifications silently. | Priority levels (passive, active, time-sensitive, critical); Focus/DND holds and collects in history; per-app mute; history keeps unread items. |

## Where we differ from the HIG

- Materials: the HIG describes system materials. We define one glass mode setting with three values: `off`, `blur`, `liquid`. `off` is a user choice and the forced fallback, not only an accessibility fallback.
- Shape: every rounded shape is a squircle with continuous curvature; Apple uses continuous corners for icons and app shapes, we apply it to all surfaces.
- Platforms: the HIG is written for Apple platforms; we map system conventions to Windows (dark mode, high contrast, "show animations" setting).
- Live Activities: the HIG limit on duration is not a fixed number; we fix it at 8 hours and cap the island at three at once.

## What to verify

- Pages change over time. Re-read a page before changing a rule it supports. Record changes in `Agents/Decisions.md` and update the table.

## Constraints

- Public Apple HIG links only in this file.
- This file never overrides `Docs/Design.md`.

## Sources

- `https://developer.apple.com/design/human-interface-guidelines/app-shortcuts`
- `https://developer.apple.com/design/human-interface-guidelines/controls`
- `https://developer.apple.com/design/human-interface-guidelines/live-activities`
- `https://developer.apple.com/design/human-interface-guidelines/notifications`
- `https://developer.apple.com/design/human-interface-guidelines/status-bars`
- `https://developer.apple.com/design/human-interface-guidelines/widgets`
- `https://developer.apple.com/design/human-interface-guidelines/the-menu-bar`
- `https://developer.apple.com/design/human-interface-guidelines/context-menus`
- `https://developer.apple.com/design/human-interface-guidelines/home-screen-quick-actions`
- `https://developer.apple.com/design/human-interface-guidelines/layout`
- `https://developer.apple.com/design/human-interface-guidelines/materials`
- `https://developer.apple.com/design/human-interface-guidelines/motion`
- `https://developer.apple.com/design/human-interface-guidelines/settings`
- `https://developer.apple.com/design/human-interface-guidelines/drag-and-drop`
- `https://developer.apple.com/design/human-interface-guidelines/searching`
- `https://developer.apple.com/design/human-interface-guidelines/managing-notifications`
- `https://developer.apple.com/design/human-interface-guidelines/menus`
