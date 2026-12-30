#pragma once

#include <windows.h>

namespace island::app {

/// Local visual test surface for the liquid glass material (`--glass-lab`). Draws three test
/// shapes (tile, pill, panel) through Renderer::draw_squircle_glass over a vivid wallpaper or a
/// photo. Keys: B toggles the background, D toggles the dark/light variant, Esc quits.
int run_glass_lab(HINSTANCE instance);

} // namespace island::app
