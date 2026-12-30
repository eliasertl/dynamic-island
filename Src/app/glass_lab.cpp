#include "glass_lab.hpp"

#include "island/core/theme.hpp"
#include "island/platform/gfx.hpp"
#include "island/platform/screen_capture.hpp"
#include "island/ui/liquid_glass.hpp"
#include "island/ui/renderer.hpp"
#include "island/ui/window.hpp"

#include <wincodec.h>
#include <wrl/client.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

namespace island::app {
namespace {

using Microsoft::WRL::ComPtr;

constexpr wchar_t kGlassLabClass[] = L"DynamicIslandGlassLab";
constexpr float kLabWidthDip = 800.0f;
constexpr float kLabHeightDip = 600.0f;
constexpr float kLabMaxRadiusDip = 28.0f;

struct LabState {
    island::core::Theme theme = island::core::default_theme();
    bool dark_variant = false;
    int background = 0; // 0 = wallpaper, 1 = photo
    float dpi = 96.0f;
    int width_px = 0;
    int height_px = 0;
    int pad_px = 0;
    std::vector<std::uint8_t> pixels;
    bool backdrop_primed = false;
    std::wstring dir;
};

struct TestShape {
    island::ui::RectF rect;
    float radius = 0.0f;
};

std::wstring glass_lab_dir() {
    wchar_t buffer[MAX_PATH] = {};
    const DWORD length = GetEnvironmentVariableW(L"ISLAND_GLASS_LAB_DIR", buffer, MAX_PATH);
    if (length > 0 && length < MAX_PATH) {
        return buffer;
    }
    return L".scratch/glass-lab";
}

std::uint8_t to_byte(float value) {
    return static_cast<std::uint8_t>(std::lround(std::clamp(value, 0.0f, 1.0f) * 255.0f));
}

void put_pixel(std::vector<std::uint8_t>& out, int width, int x, int y, float r, float g, float b) {
    const std::size_t i = (static_cast<std::size_t>(y) * static_cast<std::size_t>(width) + x) * 4;
    out[i + 0] = to_byte(b);
    out[i + 1] = to_byte(g);
    out[i + 2] = to_byte(r);
    out[i + 3] = 255;
}

// Compact vivid fallback used when the local wallpaper/photo images are missing.
void make_procedural_background(int width, int height, bool photo, std::vector<std::uint8_t>& out) {
    out.assign(static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * 4, 0);
    for (int y = 0; y < height; ++y) {
        const float v = (static_cast<float>(y) + 0.5f) / static_cast<float>(height);
        for (int x = 0; x < width; ++x) {
            const float u = (static_cast<float>(x) + 0.5f) / static_cast<float>(width);
            const float sheen =
                0.18f * std::pow(0.5f + 0.5f * std::sin((u * 2.6f + v * 1.9f) * 6.283f), 6.0f);
            float r = 0.0f;
            float g = 0.0f;
            float b = 0.0f;
            if (photo) {
                if (v < 0.55f) {
                    const float t = v / 0.55f;
                    r = 0.16f + 0.45f * t;
                    g = 0.48f + 0.38f * t;
                    b = 0.90f - 0.28f * t;
                    const float sun = std::exp(
                        -(std::pow((u - 0.78f) * 1.6f, 2.0f) + std::pow(v - 0.22f, 2.0f) * 4.0f) *
                        26.0f);
                    r += sun * 0.5f;
                    g += sun * 0.42f;
                    b += sun * 0.16f;
                } else {
                    const float t = (v - 0.55f) / 0.45f;
                    r = 0.10f + 0.50f * t + sheen;
                    g = 0.42f + 0.30f * t + sheen;
                    b = 0.16f + 0.30f * (1.0f - t);
                }
            } else {
                const float a = (1.0f - u) * (1.0f - v);
                const float c = u * (1.0f - v);
                const float d = (1.0f - u) * v;
                const float e = u * v;
                r = a * 0.00f + c * 0.91f + d * 0.16f + e * 1.00f + sheen;
                g = a * 0.68f + c * 0.22f + d * 0.20f + e * 0.62f + sheen;
                b = a * 0.84f + c * 0.62f + d * 0.72f + e * 0.12f + sheen;
            }
            put_pixel(out, width, x, y, r, g, b);
        }
    }
}

bool load_image_cover(const std::wstring& path, int width, int height,
                      std::vector<std::uint8_t>& out) {
    if (width <= 0 || height <= 0 || !std::filesystem::exists(path)) {
        return false;
    }
    ComPtr<IWICImagingFactory> factory;
    if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
                                IID_PPV_ARGS(&factory)))) {
        return false;
    }
    ComPtr<IWICBitmapDecoder> decoder;
    if (FAILED(factory->CreateDecoderFromFilename(path.c_str(), nullptr, GENERIC_READ,
                                                  WICDecodeMetadataCacheOnLoad, &decoder))) {
        return false;
    }
    ComPtr<IWICBitmapFrameDecode> frame;
    if (FAILED(decoder->GetFrame(0, &frame))) {
        return false;
    }
    UINT source_w = 0;
    UINT source_h = 0;
    if (FAILED(frame->GetSize(&source_w, &source_h)) || source_w == 0 || source_h == 0) {
        return false;
    }
    const double scale =
        std::max(static_cast<double>(width) / source_w, static_cast<double>(height) / source_h);
    const UINT scaled_w =
        std::max<UINT>(static_cast<UINT>(width), static_cast<UINT>(std::ceil(source_w * scale)));
    const UINT scaled_h =
        std::max<UINT>(static_cast<UINT>(height), static_cast<UINT>(std::ceil(source_h * scale)));
    ComPtr<IWICBitmapScaler> scaler;
    if (FAILED(factory->CreateBitmapScaler(&scaler)) ||
        FAILED(scaler->Initialize(frame.Get(), scaled_w, scaled_h,
                                  WICBitmapInterpolationModeHighQualityCubic))) {
        return false;
    }
    ComPtr<IWICBitmapClipper> clipper;
    if (FAILED(factory->CreateBitmapClipper(&clipper))) {
        return false;
    }
    const WICRect crop{static_cast<INT>((scaled_w - static_cast<UINT>(width)) / 2),
                       static_cast<INT>((scaled_h - static_cast<UINT>(height)) / 2), width, height};
    if (FAILED(clipper->Initialize(scaler.Get(), &crop))) {
        return false;
    }
    ComPtr<IWICFormatConverter> converter;
    if (FAILED(factory->CreateFormatConverter(&converter)) ||
        FAILED(converter->Initialize(clipper.Get(), GUID_WICPixelFormat32bppBGRA,
                                     WICBitmapDitherTypeNone, nullptr, 0.0,
                                     WICBitmapPaletteTypeCustom))) {
        return false;
    }
    out.resize(static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * 4);
    if (FAILED(converter->CopyPixels(nullptr, static_cast<UINT>(width) * 4,
                                     static_cast<UINT>(out.size()), out.data()))) {
        return false;
    }
    for (std::size_t i = 3; i < out.size(); i += 4) {
        out[i] = 255;
    }
    return true;
}

int lab_pad_px(const LabState& state) {
    return island::ui::glass_backdrop_pad_px(state.theme, island::core::GlassMode::Liquid,
                                             kLabMaxRadiusDip, state.dpi);
}

void build_background(LabState& state) {
    state.pixels.clear();
    const wchar_t* name = state.background == 0 ? L"wallpaper.jpg" : L"photo.jpg";
    const std::wstring file = (std::filesystem::path(state.dir) / name).wstring();
    if (!load_image_cover(file, state.width_px, state.height_px, state.pixels)) {
        make_procedural_background(state.width_px, state.height_px, state.background == 1,
                                   state.pixels);
    }
    state.backdrop_primed = false;
}

void draw_caption(island::ui::Renderer& renderer, const std::wstring& text, float x, float y) {
    const island::core::Color shadow{0.0f, 0.0f, 0.0f, 0.65f};
    const island::core::Color white{1.0f, 1.0f, 1.0f, 0.95f};
    renderer.draw_text(text, island::ui::RectF{x + 1.0f, y + 1.0f, x + 300.0f, y + 19.0f}, 12.0f,
                       600, shadow);
    renderer.draw_text(text, island::ui::RectF{x, y, x + 300.0f, y + 18.0f}, 12.0f, 600, white);
}

void paint_lab(LabState& state, island::ui::Renderer& renderer, float dpi) {
    state.dpi = dpi;
    const float scale = dpi / 96.0f;
    const float width_dip = static_cast<float>(state.width_px) / scale;
    const float height_dip = static_cast<float>(state.height_px) / scale;
    renderer.set_font_family(L"Segoe UI Variable Text");

    draw_caption(renderer,
                 L"dynamic-island glass lab  -  B: wallpaper/photo   D: light/dark   Esc: quit",
                 24.0f, 18.0f);

    const island::core::Theme& theme = state.theme;
    const island::core::ColorSet& colors = theme.colors(state.dark_variant);
    const float exponent = theme.squircle_exponent;
    const island::core::GlassMode mode = island::core::GlassMode::Liquid;

    // One stable cache key per background kind, so toggling does not grow the bitmap cache.
    const std::wstring bg_key = L"glass_lab_bg_" + std::to_wstring(state.background);
    renderer.draw_icon(bg_key, state.pixels.data(), state.width_px, state.height_px,
                       island::ui::RectF{0.0f, 0.0f, width_dip, height_dip});

    const TestShape tile{island::ui::RectF{500.0f, 112.0f, 588.0f, 200.0f}, 24.0f};
    const TestShape pill{island::ui::RectF{466.0f, 262.0f, 626.0f, 306.0f}, 22.0f};
    const TestShape panel{island::ui::RectF{48.0f, 108.0f, 408.0f, 528.0f}, 28.0f};

    renderer.draw_squircle_glass(panel.rect, panel.radius, exponent, theme, state.dark_variant,
                                 mode);
    renderer.draw_squircle_glass(tile.rect, tile.radius, exponent, theme, state.dark_variant, mode);
    renderer.draw_squircle_glass(pill.rect, pill.radius, exponent, theme, state.dark_variant, mode);

    const island::core::Color on_glass{1.0f, 1.0f, 1.0f, 0.96f};
    const island::core::Color on_glass_muted{1.0f, 1.0f, 1.0f, 0.72f};
    const island::core::Color tile_fill{1.0f, 1.0f, 1.0f, 0.16f};
    const island::core::Color tile_fill_dark{0.0f, 0.0f, 0.0f, 0.14f};

    // Tile content: glyph plus label (legibility check).
    renderer.draw_symbol(L"\uE701",
                         island::ui::RectF{tile.rect.left, tile.rect.top + 22.0f, tile.rect.right,
                                           tile.rect.top + 62.0f},
                         26.0f, on_glass);
    renderer.draw_text(L"Wi-Fi",
                       island::ui::RectF{tile.rect.left, tile.rect.top + 58.0f, tile.rect.right,
                                         tile.rect.top + 76.0f},
                       11.0f, 600, on_glass, island::ui::TextAlign::Center);

    // Pill content.
    renderer.draw_text(
        L"9:41",
        island::ui::RectF{pill.rect.left, pill.rect.top, pill.rect.right, pill.rect.bottom}, 14.0f,
        600, on_glass, island::ui::TextAlign::Center);
    renderer.draw_dot({pill.rect.right - 16.0f, pill.rect.top + 22.0f}, 3.0f,
                      island::core::Color{0.30f, 0.85f, 0.39f, 1.0f});

    // Panel content: header and two soft inner tiles (content layer, no glass).
    renderer.draw_text(L"Control Panel",
                       island::ui::RectF{panel.rect.left + 20.0f, panel.rect.top + 16.0f,
                                         panel.rect.right - 20.0f, panel.rect.top + 40.0f},
                       15.0f, 700, on_glass);
    const island::ui::RectF row_a{panel.rect.left + 16.0f, panel.rect.top + 52.0f,
                                  panel.rect.right - 16.0f, panel.rect.top + 104.0f};
    renderer.fill_squircle(row_a, island::ui::concentric_radius(panel.radius, 16.0f), exponent,
                           state.dark_variant ? tile_fill : tile_fill_dark);
    renderer.draw_symbol(
        L"\uE701",
        island::ui::RectF{row_a.left + 12.0f, row_a.top, row_a.left + 40.0f, row_a.bottom}, 16.0f,
        on_glass);
    renderer.draw_text(L"Wi-Fi",
                       island::ui::RectF{row_a.left + 46.0f, row_a.top + 6.0f, row_a.right - 12.0f,
                                         row_a.top + 26.0f},
                       13.0f, 600, on_glass);
    renderer.draw_text(L"Home",
                       island::ui::RectF{row_a.left + 46.0f, row_a.top + 24.0f, row_a.right - 12.0f,
                                         row_a.bottom - 4.0f},
                       11.0f, 400, on_glass_muted);

    const island::ui::RectF row_b{panel.rect.left + 16.0f, panel.rect.top + 112.0f,
                                  panel.rect.right - 16.0f, panel.rect.top + 164.0f};
    renderer.fill_squircle(row_b, island::ui::concentric_radius(panel.radius, 16.0f), exponent,
                           state.dark_variant ? tile_fill : tile_fill_dark);
    renderer.draw_text(L"Bluetooth",
                       island::ui::RectF{row_b.left + 46.0f, row_b.top + 6.0f, row_b.right - 12.0f,
                                         row_b.top + 26.0f},
                       13.0f, 600, on_glass);
    renderer.draw_text(L"On",
                       island::ui::RectF{row_b.left + 46.0f, row_b.top + 24.0f, row_b.right - 12.0f,
                                         row_b.bottom - 4.0f},
                       11.0f, 400, on_glass_muted);
    const island::ui::RectF slider{panel.rect.left + 18.0f, panel.rect.bottom - 76.0f,
                                   panel.rect.right - 18.0f, panel.rect.bottom - 60.0f};
    renderer.fill_squircle(slider, 8.0f, exponent, tile_fill);
    renderer.fill_squircle(island::ui::RectF{slider.left, slider.top,
                                             slider.left + slider.width() * 0.62f, slider.bottom},
                           8.0f, exponent, colors.accent);
    renderer.draw_dot({slider.left + slider.width() * 0.62f, (slider.top + slider.bottom) * 0.5f},
                      9.0f, on_glass);
    renderer.draw_text(L"Display",
                       island::ui::RectF{panel.rect.left + 18.0f, panel.rect.bottom - 50.0f,
                                         panel.rect.right - 18.0f, panel.rect.bottom - 28.0f},
                       12.0f, 400, on_glass_muted);

    draw_caption(renderer, L"panel 360 x 420", panel.rect.left, panel.rect.bottom + 8.0f);
    draw_caption(renderer, L"tile 88 x 88", tile.rect.left, tile.rect.bottom + 8.0f);
    draw_caption(renderer, L"pill 160 x 44", pill.rect.left, pill.rect.bottom + 8.0f);
}

int run_lab(HINSTANCE instance) {
    std::string error;
    auto gfx = island::platform::GfxDevice::create(error);
    if (gfx == nullptr) {
        MessageBoxW(nullptr, L"Graphics device failed.", L"glass lab", MB_OK);
        return 1;
    }
    auto window = island::ui::Window::create(instance, kGlassLabClass, L"dynamic-island glass lab",
                                             *gfx, error);
    if (window == nullptr) {
        MessageBoxW(nullptr, L"Window creation failed.", L"glass lab", MB_OK);
        return 1;
    }
    auto state = std::make_shared<LabState>();
    state->dir = glass_lab_dir();
    const UINT dpi_value = GetDpiForWindow(window->hwnd());
    const float dpi = dpi_value > 0 ? static_cast<float>(dpi_value) : window->dpi();
    state->dpi = dpi;
    state->width_px = static_cast<int>(std::lround(kLabWidthDip * dpi / 96.0f));
    state->height_px = static_cast<int>(std::lround(kLabHeightDip * dpi / 96.0f));
    state->pad_px = lab_pad_px(*state);
    build_background(*state);

    auto rebuild_background = [state]() {
        state->pad_px = lab_pad_px(*state);
        build_background(*state);
    };

    auto* window_ptr = window.get();
    island::ui::Window::Callbacks callbacks;
    callbacks.prepare = [state, window_ptr, rebuild_background]() {
        // Follow monitor DPI changes: the surface size changes with the window's DPI.
        if (window_ptr->surface() != nullptr) {
            const int width_px = window_ptr->surface()->width_px();
            const int height_px = window_ptr->surface()->height_px();
            const float dpi_now = window_ptr->dpi();
            if (width_px > 0 && height_px > 0 &&
                (width_px != state->width_px || height_px != state->height_px ||
                 std::fabs(dpi_now - state->dpi) > 0.01f)) {
                state->width_px = width_px;
                state->height_px = height_px;
                state->dpi = dpi_now;
                rebuild_background();
            }
        }
        if (state->backdrop_primed) {
            return;
        }
        island::platform::ScreenCapture raw;
        raw.width = state->width_px;
        raw.height = state->height_px;
        raw.bgra = state->pixels;
        const island::platform::ScreenCapture padded = island::platform::expand_screen_capture(
            raw, state->pad_px, state->pad_px, state->pad_px, state->pad_px);
        if (window_ptr->renderer() != nullptr &&
            window_ptr->renderer()->set_backdrop(padded, state->dpi, state->pad_px)) {
            state->backdrop_primed = true;
        }
    };
    callbacks.paint = [state](island::ui::Renderer& renderer, float paint_dpi) {
        paint_lab(*state, renderer, paint_dpi);
    };
    callbacks.key_down = [state, window_ptr, rebuild_background](UINT vk) {
        if (vk == VK_ESCAPE) {
            window_ptr->quit();
        } else if (vk == 'B') {
            state->background = state->background == 0 ? 1 : 0;
            rebuild_background();
            window_ptr->request_redraw();
        } else if (vk == 'D') {
            state->dark_variant = !state->dark_variant;
            state->backdrop_primed = false;
            window_ptr->request_redraw();
        }
    };
    window->set_callbacks(std::move(callbacks));
    window->renderer()->set_font_family(L"Segoe UI Variable Text");

    MONITORINFO monitor{};
    monitor.cbSize = sizeof(monitor);
    GetMonitorInfoW(MonitorFromPoint(POINT{0, 0}, MONITOR_DEFAULTTOPRIMARY), &monitor);
    const int monitor_w = monitor.rcMonitor.right - monitor.rcMonitor.left;
    const int monitor_h = monitor.rcMonitor.bottom - monitor.rcMonitor.top;
    const int x = monitor.rcMonitor.left + std::max(0, (monitor_w - state->width_px) / 2);
    const int y = monitor.rcMonitor.top + std::max(0, (monitor_h - state->height_px) / 2);
    window->show(x, y, state->width_px, state->height_px);
    window->focus();
    return window->run_message_loop();
}

} // namespace

int run_glass_lab(HINSTANCE instance) {
    return run_lab(instance);
}

} // namespace island::app
