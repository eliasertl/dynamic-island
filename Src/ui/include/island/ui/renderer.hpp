#pragma once

#include "island/core/config.hpp"
#include "island/core/theme.hpp"
#include "island/platform/gfx.hpp"
#include "island/platform/screen_capture.hpp"
#include "island/ui/geometry.hpp"
#include "island/ui/shapes.hpp"

#include <d2d1_1.h>
#include <dwrite.h>

#include <map>
#include <string>
#include <tuple>

namespace island::ui {

enum class TextAlign {
    Left,
    Center,
    Right,
};

/// Direct2D renderer for an island_ui surface: squircles, glass, dots and text.
class Renderer {
public:
    explicit Renderer(platform::GfxDevice& device);
    ~Renderer();
    Renderer(const Renderer&) = delete;
    Renderer& operator=(const Renderer&) = delete;

    bool begin_frame(platform::CompositionSurface& surface);
    bool end_frame(platform::CompositionSurface& surface);

    /// Backdrop for the glass modes: the surface pixels plus a padding ring on every side, so the
    /// blur kernel has real pixels at the edges. Reuses the bitmap when the size matches and copies
    /// new pixels in, so live captures update every frame.
    bool set_backdrop(const platform::ScreenCapture& capture, float dpi, int padding_px);
    void clear_backdrop();

    void fill_squircle(const RectF& rect, float radius, float exponent, const core::Color& color);
    void draw_squircle_glass(const RectF& rect, float radius, float exponent,
                             const core::Theme& theme, bool dark_variant, core::GlassMode mode);
    void draw_dot(const PointF& center, float radius, const core::Color& color);
    void draw_text(const std::wstring& text, const RectF& layout_rect, float size, int weight,
                   const core::Color& color, TextAlign align = TextAlign::Left);

    void set_font_family(const std::wstring& family);
    void invalidate_text_cache();
    float dpi() const {
        return dpi_;
    }

private:
    ID2D1PathGeometry* get_squircle_geometry(const RectF& rect, float radius, float exponent);
    IDWriteTextFormat* get_text_format(float size, int weight);
    IDWriteTextLayout* get_text_layout(const std::wstring& text, const RectF& layout_rect,
                                       float size, int weight, TextAlign align);
    ID2D1Bitmap1* ensure_displacement_map(const RectF& rect, float radius, float exponent,
                                          float dpi, int padding_px);

    platform::GfxDevice* device_ = nullptr;
    Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> brush_;
    Microsoft::WRL::ComPtr<ID2D1Bitmap1> backdrop_;
    Microsoft::WRL::ComPtr<ID2D1Effect> blur_effect_;
    Microsoft::WRL::ComPtr<ID2D1Image> blur_image_;
    Microsoft::WRL::ComPtr<ID2D1Effect> displace_effect_;
    Microsoft::WRL::ComPtr<ID2D1Image> displace_image_;
    std::map<std::tuple<int, int, int, int, int, float, float, UINT32, UINT32, int>,
             Microsoft::WRL::ComPtr<ID2D1Bitmap1>>
        displacement_maps_;
    std::wstring font_family_ = L"Segoe UI Variable Text";
    float dpi_ = 96.0f;
    float backdrop_dpi_ = 0.0f;
    int backdrop_pad_px_ = 0;
    std::map<std::tuple<int, int, int, int, int, float>, Microsoft::WRL::ComPtr<ID2D1PathGeometry>>
        geometry_cache_;
    std::map<std::pair<int, int>, Microsoft::WRL::ComPtr<IDWriteTextFormat>> format_cache_;
    std::map<std::wstring, Microsoft::WRL::ComPtr<IDWriteTextLayout>> layout_cache_;
};

} // namespace island::ui
