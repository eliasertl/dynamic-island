#pragma once

#include "island/core/config.hpp"
#include "island/core/theme.hpp"
#include "island/platform/gfx.hpp"
#include "island/platform/screen_capture.hpp"
#include "island/ui/geometry.hpp"
#include "island/ui/liquid_glass.hpp"
#include "island/ui/shapes.hpp"

#include <d2d1_1.h>
#include <d2d1helper.h>
#include <dwrite.h>

#include <map>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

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

    /// Window open/close effect: scales the whole frame around a DIPs point and fades it.
    /// Push before drawing and pop after drawing, before the frame ends.
    void push_frame_effect(float scale, float center_x, float center_y, float opacity);
    void pop_frame_effect();
    /// Scale subsequent drawing around a DIPs point (press feedback on a tile or button).
    /// Pair every call with pop_transform(). Nested inside push_frame_effect() it keeps the
    /// frame transform.
    void push_scale(float scale, float center_x, float center_y);
    void pop_transform();

    void fill_squircle(const RectF& rect, float radius, float exponent, const core::Color& color);
    void draw_squircle_glass(const RectF& rect, float radius, float exponent,
                             const core::Theme& theme, bool dark_variant, core::GlassMode mode);
    /// Blur-only shadow used by the Control Center flyout: blurs the backdrop inside `rect`
    /// with no tint or rim, and fades its alpha to zero over `feather` DIP on every edge.
    /// Mode Off, or a missing backdrop, falls back to the solid theme surface.
    void draw_blur_shadow(const RectF& rect, float radius, float exponent, float feather,
                          const core::Theme& theme, bool dark_variant, core::GlassMode mode);
    void draw_dot(const PointF& center, float radius, const core::Color& color);
    void draw_text(const std::wstring& text, const RectF& layout_rect, float size, int weight,
                   const core::Color& color, TextAlign align = TextAlign::Left,
                   const std::wstring& family = {}, bool wrap = false);
    /// Clip subsequent draws to a rectangle (Settings window scrolling). Pair with pop_clip().
    void push_clip(const RectF& rect);
    void pop_clip();
    /// Width in DIPs of a single line of text at this size and weight.
    float measure_text(const std::wstring& text, float size, int weight,
                       const std::wstring& family = {});
    /// Draw an icon glyph from Segoe Fluent Icons (falls back to Segoe MDL2 Assets).
    void draw_symbol(const std::wstring& glyph, const RectF& layout_rect, float size,
                     const core::Color& color, TextAlign align = TextAlign::Center);
    /// Draw an icon glyph centered by its visible shape (ink bounds) inside layout_rect, so
    /// the empty space looks the same on the left, right, top and bottom (D-051).
    void draw_symbol_centered(const std::wstring& glyph, const RectF& layout_rect, float size,
                              const core::Color& color);
    /// Draw a premultiplied BGRA icon (from `island::launcher::IconImage`) scaled into
    /// dest_rect. The bitmap is cached by key until the cache is cleared.
    void draw_icon(const std::wstring& key, const uint8_t* bgra, int width, int height,
                   const RectF& dest_rect, float corner_radius = 0.0f, float exponent = 2.0f);
    /// Remove one cached icon bitmap by key, so the next draw uploads new pixels.
    void evict_icon(const std::wstring& key);

    void set_font_family(const std::wstring& family);
    void invalidate_text_cache();
    float dpi() const {
        return dpi_;
    }

private:
    ID2D1PathGeometry* get_squircle_geometry(const RectF& rect, float radius, float exponent);
    IDWriteTextFormat* get_text_format(float size, int weight, const std::wstring& family,
                                       bool wrap = false);
    IDWriteTextLayout* get_text_layout(const std::wstring& text, const RectF& layout_rect,
                                       float size, int weight, TextAlign align,
                                       const std::wstring& family, bool wrap = false);
    /// Offset from a centered symbol box's corner to the same box shifted so the visible glyph
    /// ink is centered. Cached per glyph and size; returns false when the glyph has no outline.
    bool symbol_ink_offset(const std::wstring& glyph, float size, float& dx, float& dy);
    ID2D1Effect* ensure_liquid_effect();
    ID2D1LinearGradientBrush* ensure_blur_shadow_mask(bool horizontal, float start, float end,
                                                      float fraction);
    void fail_liquid_shader(const std::string& reason);

    platform::GfxDevice* device_ = nullptr;
    Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> brush_;
    Microsoft::WRL::ComPtr<ID2D1Bitmap1> backdrop_;
    Microsoft::WRL::ComPtr<ID2D1Effect> blur_effect_;
    Microsoft::WRL::ComPtr<ID2D1Image> blur_image_;
    Microsoft::WRL::ComPtr<ID2D1Effect> liquid_effect_;
    Microsoft::WRL::ComPtr<ID2D1Image> liquid_image_;
    Microsoft::WRL::ComPtr<ID2D1LinearGradientBrush> blur_shadow_h_;
    Microsoft::WRL::ComPtr<ID2D1LinearGradientBrush> blur_shadow_v_;
    float blur_shadow_h_start_ = 0.0f;
    float blur_shadow_h_end_ = 0.0f;
    float blur_shadow_v_start_ = 0.0f;
    float blur_shadow_v_end_ = 0.0f;
    float blur_shadow_h_fraction_ = -1.0f;
    float blur_shadow_v_fraction_ = -1.0f;
    bool liquid_shader_failed_ = false;
    bool liquid_params_valid_ = false;
    bool frame_effect_active_ = false;
    std::vector<D2D1::Matrix3x2F> transform_stack_;
    std::map<std::pair<std::wstring, int>, std::pair<float, float>> symbol_offset_cache_;
    int clip_depth_ = 0;
    LiquidGlassParams liquid_params_{};
    std::wstring font_family_ = L"Segoe UI Variable Text";
    float dpi_ = 96.0f;
    float backdrop_dpi_ = 0.0f;
    int backdrop_pad_px_ = 0;
    std::map<std::tuple<int, int, int, int, int, float>, Microsoft::WRL::ComPtr<ID2D1PathGeometry>>
        geometry_cache_;
    std::map<std::tuple<int, int, std::wstring, int>, Microsoft::WRL::ComPtr<IDWriteTextFormat>>
        format_cache_;
    std::map<std::wstring, Microsoft::WRL::ComPtr<IDWriteTextLayout>> layout_cache_;
    std::map<std::wstring, Microsoft::WRL::ComPtr<ID2D1Bitmap1>> icon_cache_;
};

} // namespace island::ui
