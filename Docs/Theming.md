# Theming

Status: refined in M1

## Theme files

- A theme is a JSON file. It holds design tokens only, no layout.
- Themes live in `%APPDATA%\dynamic-island\themes\`. Default themes ship in `Assets/themes/`.
- A theme pack is a folder or zip with a theme JSON and optional assets (see M8).
- Theme names are shown as-is. All UI text is English, but a theme name is a proper noun.

## Tokens

Token groups (names are final; default values are in `Assets/themes/default.json` and match the built-in fallback):

| Group | Examples |
| --- | --- |
| color | `surface`, `surfaceRaised`, `text`, `textMuted`, `accent`, `danger`, `onTint`, `separator`; light and dark variants |
| radius | `radiusIsland`, `radiusBar`, `radiusDock`, `radiusPanel`, `radiusCard`, `radiusControl`, `radiusBadge` |
| squircle | `squircleExponent` (curvature of the superellipse, shared by every rounded shape) |
| spacing | steps from the harmonic scale: 4, 8, 12, 16, 24, 32 px at 100 % |
| typography | family, size and weight per text role; smallest size 11 px at 100 % |
| glass | `glassTint`, `glassStrength`, `glassBlurRadius`, `glassRefraction`, `glassEdgeHighlight`, `glassEdgeWidth` |
| motion | durations (short, medium, long) and easing curves |
| elevation | shadow tokens for the functional layer |

Rules:

- Components read tokens. No hard-coded colors, radii or spacing in component code.
- Squircle radii are theme tokens. Inner radii are computed as outer radius - padding (concentric rule in `Docs/Design.md`).
- Spacing values come from the harmonic scale only.
- Glass tokens apply only when glass mode is `blur` or `liquid`. In `off`, the surface fill is the flat `surface` color and no glass token is used.
- `glassTint` is multiplied by the active color variant's `surface` color, so dark mode glass stays dark and light mode glass stays light.
- The backdrop capture adds a padding ring of `1.5 x glassBlurRadius` (at least 3 sigma) on every side, with edge pixels repeated at the monitor border. The blur kernel therefore sees real pixels at the surface edges and the blur is equally strong everywhere. In `liquid` mode the ring is also at least as wide as the widest refracted sample, so refraction keeps working when `glassBlurRadius` is small or zero.
- In `liquid`, the blur is Gaussian with sigma `glassBlurRadius / 2`. The lens bends the blur across the whole shape: strongest at the rim and falling linearly to zero at the center. `glassRefraction` scales the lens displacement (capped to the padded ring); `glassEdgeHighlight` (colour and alpha) and `glassEdgeWidth` set the rim highlight line. `glassTint` (times the variant `surface`) and `glassStrength` (alpha) set the tint. The shader uses only these tokens, with no hard-coded theme colours; its saturation lift and shadow are fixed material constants.
- The three glass modes are an app setting, not a theme value. A theme can tune the look of each glass mode through its glass tokens, but the user chooses the mode in Settings > Appearance.

## Glass mode

The glass mode is one setting in Settings > Appearance: `off`, `blur`, `liquid`. Every surface follows it. `off` is always available and needs no GPU effect. See `Docs/Design.md` for scope and `Docs/Performance.md` for the cost limits.

## Lookup and resolution

- Per-role tokens (typography, radius) are looked up by name. Missing tokens are an error in development and fall back to the default theme in release.
- Light/dark variant follows the Windows app theme setting unless the user overrides it in Settings.
- High contrast mode replaces theme colors with system colors. Squircle radii and spacing stay.

## Hot reload

- Theme files are watched (filesystem change notification, no polling).
- On change, the theme is parsed, validated and applied to every window without restart.
- A broken file is rejected with a log entry and a visible error in Settings; the last good theme stays active.
- Layouts and widget manifests hot-reload the same way.

## Open questions

- Whether a theme pack may ship fonts (licensing and load size). Owner: M8.
