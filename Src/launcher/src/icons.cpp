#include "island/launcher/icons.hpp"

#include "provider_util.hpp"

#include <shobjidl.h>
#include <windows.h>
#include <wrl/client.h>

#include <algorithm>
#include <cstdint>

namespace island::launcher {
namespace {

using Microsoft::WRL::ComPtr;

} // namespace

bool load_shell_icon(const std::wstring& parsing_name, int size_px, IconImage& out) {
    out = IconImage{};
    if (parsing_name.empty() || size_px <= 0) {
        return false;
    }
    detail::ComScope com;
    ComPtr<IShellItem> item;
    if (FAILED(SHCreateItemFromParsingName(parsing_name.c_str(), nullptr, IID_PPV_ARGS(&item))) ||
        item == nullptr) {
        return false;
    }
    ComPtr<IShellItemImageFactory> factory;
    if (FAILED(item.As(&factory)) || factory == nullptr) {
        return false;
    }
    const SIZE size{size_px, size_px};
    HBITMAP bitmap = nullptr;
    if (FAILED(factory->GetImage(size, SIIGBF_ICONONLY, &bitmap)) || bitmap == nullptr) {
        return false;
    }
    BITMAP info{};
    if (GetObjectW(bitmap, sizeof(info), &info) == 0 || info.bmWidth <= 0 || info.bmHeight <= 0 ||
        info.bmBitsPixel != 32) {
        DeleteObject(bitmap);
        return false;
    }
    const int width = info.bmWidth;
    const int height = info.bmHeight;
    BITMAPINFO header{};
    header.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    header.bmiHeader.biWidth = width;
    header.bmiHeader.biHeight = -height; // top-down rows
    header.bmiHeader.biPlanes = 1;
    header.bmiHeader.biBitCount = 32;
    header.bmiHeader.biCompression = BI_RGB;
    std::vector<uint8_t> pixels(static_cast<std::size_t>(width) * static_cast<std::size_t>(height) *
                                4);
    const HDC dc = CreateCompatibleDC(nullptr);
    if (dc == nullptr) {
        DeleteObject(bitmap);
        return false;
    }
    const HGDIOBJ old = SelectObject(dc, bitmap);
    const int copied =
        GetDIBits(dc, bitmap, 0, static_cast<UINT>(height), pixels.data(), &header, DIB_RGB_COLORS);
    SelectObject(dc, old);
    DeleteDC(dc);
    DeleteObject(bitmap);
    if (copied != height) {
        return false;
    }
    bool has_alpha = false;
    bool straight_alpha = false;
    for (std::size_t i = 0; i + 3 < pixels.size(); i += 4) {
        const uint8_t alpha = pixels[i + 3];
        if (alpha != 0) {
            has_alpha = true;
        }
        if (pixels[i] > alpha || pixels[i + 1] > alpha || pixels[i + 2] > alpha) {
            straight_alpha = true;
        }
    }
    if (!has_alpha) {
        return false;
    }
    if (straight_alpha) {
        // Direct2D expects premultiplied alpha for alpha blending.
        for (std::size_t i = 0; i + 3 < pixels.size(); i += 4) {
            const unsigned alpha = pixels[i + 3];
            pixels[i] = static_cast<uint8_t>((pixels[i] * alpha + 127) / 255);
            pixels[i + 1] = static_cast<uint8_t>((pixels[i + 1] * alpha + 127) / 255);
            pixels[i + 2] = static_cast<uint8_t>((pixels[i + 2] * alpha + 127) / 255);
        }
    }
    out.width = width;
    out.height = height;
    out.bgra = std::move(pixels);
    return true;
}

} // namespace island::launcher
