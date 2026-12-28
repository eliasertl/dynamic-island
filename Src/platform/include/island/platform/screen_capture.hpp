#pragma once

#include <windows.h>

#include <cstdint>
#include <vector>

namespace island::platform {

/// BGRA snapshot of a desktop rectangle, top-down rows.
struct ScreenCapture {
    int width = 0;
    int height = 0;
    std::vector<std::uint8_t> bgra;

    bool valid() const {
        return width > 0 && height > 0 &&
               bgra.size() ==
                   static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * 4;
    }
};

/// Capture a screen rectangle (in physical pixels) with GDI BitBlt.
/// Capture the area before the surface window is shown, so the surface does not blur itself.
ScreenCapture capture_screen_rect(const RECT& rect);

} // namespace island::platform
