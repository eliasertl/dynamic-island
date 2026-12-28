#include "island/platform/screen_capture.hpp"

namespace island::platform {

ScreenCapture capture_screen_rect(const RECT& rect) {
    ScreenCapture capture;
    const int width = rect.right - rect.left;
    const int height = rect.bottom - rect.top;
    if (width <= 0 || height <= 0) {
        return capture;
    }

    HDC screen = GetDC(nullptr);
    if (screen == nullptr) {
        return capture;
    }
    HDC memory = CreateCompatibleDC(screen);
    if (memory == nullptr) {
        ReleaseDC(nullptr, screen);
        return capture;
    }

    BITMAPINFO info{};
    info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    info.bmiHeader.biWidth = width;
    info.bmiHeader.biHeight = -height;
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    info.bmiHeader.biCompression = BI_RGB;

    void* bits = nullptr;
    HBITMAP bitmap = CreateDIBSection(memory, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (bitmap == nullptr || bits == nullptr) {
        if (bitmap != nullptr) {
            DeleteObject(bitmap);
        }
        DeleteDC(memory);
        ReleaseDC(nullptr, screen);
        return capture;
    }

    HGDIOBJ old = SelectObject(memory, bitmap);
    const BOOL copied =
        BitBlt(memory, 0, 0, width, height, screen, rect.left, rect.top, SRCCOPY | CAPTUREBLT);
    if (copied && bits != nullptr) {
        const std::size_t byte_count =
            static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * 4;
        const auto* source = static_cast<const std::uint8_t*>(bits);
        capture.bgra.assign(source, source + byte_count);
        for (std::size_t i = 3; i < capture.bgra.size(); i += 4) {
            capture.bgra[i] = 255;
        }
        capture.width = width;
        capture.height = height;
    }

    SelectObject(memory, old);
    DeleteObject(bitmap);
    DeleteDC(memory);
    ReleaseDC(nullptr, screen);
    return capture;
}

} // namespace island::platform
