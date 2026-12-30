#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace island::launcher {

inline constexpr int kLauncherIconSize = 32;

/// A decoded icon ready for Direct2D: 32-bit BGRA pixels with premultiplied alpha, top-down.
struct IconImage {
    int width = 0;
    int height = 0;
    std::vector<uint8_t> bgra;

    bool valid() const {
        return width > 0 && height > 0 &&
               bgra.size() ==
                   static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * 4;
    }
};

/// Load the shell icon for a parsing name (file, shortcut, executable or
/// `shell:AppsFolder\<AUMID>`). Runs shell code, so call it off the UI thread.
bool load_shell_icon(const std::wstring& parsing_name, int size_px, IconImage& out);

} // namespace island::launcher
