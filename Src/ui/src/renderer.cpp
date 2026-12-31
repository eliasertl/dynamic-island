#include "island/ui/renderer.hpp"

#include <d2d1_1helper.h>
#include <d2d1effects.h>
#include <spdlog/spdlog.h>

#include <algorithm>
#include <cmath>
#include <cstring>

namespace island::ui {
namespace {

D2D1_COLOR_F to_d2d(const core::Color& color, float alpha_scale = 1.0f) {
    return D2D1::ColorF(color.r, color.g, color.b, color.a * alpha_scale);
}

int round_int(float value) {
    return static_cast<int>(std::lround(value));
}

// Glass tint follows the color variant: the tint token is multiplied by the variant surface
// color, so dark mode glass stays dark instead of turning milky white.
core::Color glass_tint_color(const core::GlassTokens& glass, const core::ColorSet& colors) {
    return core::Color{glass.tint.r * colors.surface.r, glass.tint.g * colors.surface.g,
                       glass.tint.b * colors.surface.b, glass.tint.a * glass.strength};
}

// Captures the visible ink bounds of a text layout's glyph runs, so a symbol can be centered
// by its shape instead of its advance box (D-051). Stack object: COM ref counting is inert.
class InkBoundsCapture final : public IDWriteTextRenderer {
public:
    explicit InkBoundsCapture(ID2D1Factory* factory) : factory_(factory) {}

    bool have_bounds() const {
        return have_bounds_;
    }
    D2D1_RECT_F bounds() const {
        return bounds_;
    }

    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** object) override {
        if (object == nullptr) {
            return E_POINTER;
        }
        if (riid == __uuidof(IUnknown) || riid == __uuidof(IDWriteTextRenderer)) {
            *object = static_cast<IDWriteTextRenderer*>(this);
            return S_OK;
        }
        *object = nullptr;
        return E_NOINTERFACE;
    }
    ULONG STDMETHODCALLTYPE AddRef() override {
        return 2;
    }
    ULONG STDMETHODCALLTYPE Release() override {
        return 1;
    }

    HRESULT STDMETHODCALLTYPE IsPixelSnappingDisabled(void* client_drawing_context,
                                                      BOOL* is_disabled) override {
        (void)client_drawing_context;
        if (is_disabled != nullptr) {
            *is_disabled = TRUE;
        }
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetCurrentTransform(void* client_drawing_context,
                                                  DWRITE_MATRIX* transform) override {
        (void)client_drawing_context;
        if (transform != nullptr) {
            *transform = DWRITE_MATRIX{1.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f};
        }
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetPixelsPerDip(void* client_drawing_context,
                                              FLOAT* pixels_per_dip) override {
        (void)client_drawing_context;
        if (pixels_per_dip != nullptr) {
            *pixels_per_dip = 1.0f;
        }
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE
    DrawGlyphRun(void* client_drawing_context, FLOAT baseline_x, FLOAT baseline_y,
                 DWRITE_MEASURING_MODE measuring_mode, const DWRITE_GLYPH_RUN* glyph_run,
                 const DWRITE_GLYPH_RUN_DESCRIPTION* glyph_run_description,
                 IUnknown* client_drawing_effect) override {
        (void)client_drawing_context;
        (void)measuring_mode;
        (void)glyph_run_description;
        (void)client_drawing_effect;
        if (factory_ == nullptr || glyph_run == nullptr || glyph_run->glyphCount == 0 ||
            glyph_run->fontFace == nullptr) {
            return S_OK;
        }
        Microsoft::WRL::ComPtr<ID2D1PathGeometry> geometry;
        if (FAILED(factory_->CreatePathGeometry(&geometry)) || geometry == nullptr) {
            return S_OK;
        }
        Microsoft::WRL::ComPtr<ID2D1GeometrySink> sink;
        if (FAILED(geometry->Open(&sink)) || sink == nullptr) {
            return S_OK;
        }
        if (FAILED(glyph_run->fontFace->GetGlyphRunOutline(
                glyph_run->fontEmSize, glyph_run->glyphIndices, glyph_run->glyphAdvances,
                glyph_run->glyphOffsets, glyph_run->glyphCount, glyph_run->isSideways,
                (glyph_run->bidiLevel & 1) != 0, sink.Get()))) {
            return S_OK;
        }
        if (FAILED(sink->Close())) {
            return S_OK;
        }
        D2D1_RECT_F local{};
        if (FAILED(geometry->GetBounds(D2D1::IdentityMatrix(), &local))) {
            return S_OK;
        }
        if (local.right <= local.left || local.bottom <= local.top) {
            return S_OK; // empty outline (for example a space): no ink to measure
        }
        const D2D1_RECT_F placed{local.left + baseline_x, local.top + baseline_y,
                                 local.right + baseline_x, local.bottom + baseline_y};
        if (!have_bounds_) {
            bounds_ = placed;
            have_bounds_ = true;
        } else {
            bounds_.left = std::min(bounds_.left, placed.left);
            bounds_.top = std::min(bounds_.top, placed.top);
            bounds_.right = std::max(bounds_.right, placed.right);
            bounds_.bottom = std::max(bounds_.bottom, placed.bottom);
        }
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE DrawUnderline(void* client_drawing_context, FLOAT baseline_x,
                                            FLOAT baseline_y, const DWRITE_UNDERLINE* underline,
                                            IUnknown* client_drawing_effect) override {
        (void)client_drawing_context;
        (void)baseline_x;
        (void)baseline_y;
        (void)underline;
        (void)client_drawing_effect;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE DrawStrikethrough(void* client_drawing_context, FLOAT baseline_x,
                                                FLOAT baseline_y,
                                                const DWRITE_STRIKETHROUGH* strikethrough,
                                                IUnknown* client_drawing_effect) override {
        (void)client_drawing_context;
        (void)baseline_x;
        (void)baseline_y;
        (void)strikethrough;
        (void)client_drawing_effect;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE DrawInlineObject(void* client_drawing_context, FLOAT origin_x,
                                               FLOAT origin_y, IDWriteInlineObject* inline_object,
                                               BOOL is_sideways, BOOL is_right_to_left,
                                               IUnknown* client_drawing_effect) override {
        (void)client_drawing_context;
        (void)origin_x;
        (void)origin_y;
        (void)inline_object;
        (void)is_sideways;
        (void)is_right_to_left;
        (void)client_drawing_effect;
        return S_OK;
    }

private:
    ID2D1Factory* factory_ = nullptr;
    bool have_bounds_ = false;
    D2D1_RECT_F bounds_{};
};

} // namespace

Renderer::Renderer(platform::GfxDevice& device) : device_(&device) {
    ID2D1DeviceContext* context = device_->d2d_context();
    if (context != nullptr) {
        context->CreateSolidColorBrush(D2D1::ColorF(1.0f, 1.0f, 1.0f, 1.0f), &brush_);
    }
}

Renderer::~Renderer() = default;

bool Renderer::begin_frame(platform::CompositionSurface& surface) {
    ID2D1DeviceContext* context = device_->d2d_context();
    if (context == nullptr || surface.target_bitmap() == nullptr) {
        return false;
    }
    dpi_ = surface.dpi();
    context->SetTarget(surface.target_bitmap());
    context->SetDpi(dpi_, dpi_);
    context->SetTransform(D2D1::Matrix3x2F::Identity());
    frame_effect_active_ = false;
    transform_stack_.clear();
    context->BeginDraw();
    context->Clear(D2D1::ColorF(0.0f, 0.0f, 0.0f, 0.0f));
    return true;
}

bool Renderer::end_frame(platform::CompositionSurface& surface) {
    ID2D1DeviceContext* context = device_->d2d_context();
    if (context == nullptr) {
        return false;
    }
    const HRESULT hr = context->EndDraw();
    if (FAILED(hr)) {
        return false;
    }
    return surface.present();
}

bool Renderer::set_backdrop(const platform::ScreenCapture& capture, float dpi, int padding_px) {
    ID2D1DeviceContext* context = device_->d2d_context();
    if (context == nullptr || !capture.valid()) {
        return false;
    }
    const D2D1_SIZE_U pixel_size =
        D2D1::SizeU(static_cast<UINT32>(capture.width), static_cast<UINT32>(capture.height));
    const UINT32 pitch = static_cast<UINT32>(capture.width) * 4;
    if (backdrop_ != nullptr) {
        const D2D1_SIZE_U existing = backdrop_->GetPixelSize();
        if (existing.width == pixel_size.width && existing.height == pixel_size.height &&
            backdrop_dpi_ == dpi && backdrop_pad_px_ == padding_px) {
            return SUCCEEDED(backdrop_->CopyFromMemory(nullptr, capture.bgra.data(), pitch));
        }
        backdrop_.Reset();
    }
    const D2D1_BITMAP_PROPERTIES1 properties = D2D1::BitmapProperties1(
        D2D1_BITMAP_OPTIONS_NONE,
        D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED), dpi, dpi);
    const HRESULT hr =
        context->CreateBitmap(pixel_size, capture.bgra.data(), pitch, &properties, &backdrop_);
    if (FAILED(hr) || backdrop_ == nullptr) {
        backdrop_.Reset();
        return false;
    }
    backdrop_dpi_ = dpi;
    backdrop_pad_px_ = padding_px;
    return true;
}

void Renderer::clear_backdrop() {
    backdrop_.Reset();
    backdrop_pad_px_ = 0;
}

void Renderer::push_frame_effect(float scale, float center_x, float center_y, float opacity) {
    ID2D1DeviceContext* context = device_->d2d_context();
    if (context == nullptr || frame_effect_active_) {
        return;
    }
    context->SetTransform(D2D1::Matrix3x2F::Scale(scale, scale, D2D1::Point2F(center_x, center_y)));
    const D2D1_LAYER_PARAMETERS1 layer = D2D1::LayerParameters1(
        D2D1::InfiniteRect(), nullptr, D2D1_ANTIALIAS_MODE_PER_PRIMITIVE, D2D1::IdentityMatrix(),
        std::clamp(opacity, 0.0f, 1.0f), nullptr, D2D1_LAYER_OPTIONS1_NONE);
    context->PushLayer(&layer, nullptr);
    frame_effect_active_ = true;
}

void Renderer::pop_frame_effect() {
    ID2D1DeviceContext* context = device_->d2d_context();
    if (context == nullptr || !frame_effect_active_) {
        return;
    }
    context->PopLayer();
    context->SetTransform(D2D1::Matrix3x2F::Identity());
    frame_effect_active_ = false;
}

void Renderer::push_scale(float scale, float center_x, float center_y) {
    ID2D1DeviceContext* context = device_->d2d_context();
    if (context == nullptr) {
        transform_stack_.push_back(D2D1::Matrix3x2F::Identity());
        return;
    }
    D2D1::Matrix3x2F current = D2D1::Matrix3x2F::Identity();
    context->GetTransform(&current);
    transform_stack_.push_back(current);
    const D2D1::Matrix3x2F local =
        D2D1::Matrix3x2F::Scale(scale, scale, D2D1::Point2F(center_x, center_y));
    context->SetTransform(local * current);
}

void Renderer::pop_transform() {
    if (transform_stack_.empty()) {
        return;
    }
    const D2D1::Matrix3x2F previous = transform_stack_.back();
    transform_stack_.pop_back();
    if (ID2D1DeviceContext* context = device_->d2d_context()) {
        context->SetTransform(previous);
    }
}

ID2D1PathGeometry* Renderer::get_squircle_geometry(const RectF& rect, float radius,
                                                   float exponent) {
    const auto key = std::make_tuple(round_int(rect.left * 10.0f), round_int(rect.top * 10.0f),
                                     round_int(rect.right * 10.0f), round_int(rect.bottom * 10.0f),
                                     round_int(radius * 10.0f), exponent);
    auto it = geometry_cache_.find(key);
    if (it != geometry_cache_.end()) {
        return it->second.Get();
    }
    Microsoft::WRL::ComPtr<ID2D1PathGeometry> geometry =
        create_squircle_geometry(device_->d2d_factory(), rect, radius, exponent);
    if (geometry == nullptr) {
        return nullptr;
    }
    ID2D1PathGeometry* raw = geometry.Get();
    geometry_cache_.emplace(key, std::move(geometry));
    return raw;
}

IDWriteTextFormat* Renderer::get_text_format(float size, int weight, const std::wstring& family,
                                             bool wrap) {
    const std::wstring selected_family = family.empty() ? font_family_ : family;
    const auto key =
        std::make_tuple(round_int(size * 10.0f), weight, selected_family, wrap ? 1 : 0);
    auto it = format_cache_.find(key);
    if (it != format_cache_.end()) {
        return it->second.Get();
    }
    IDWriteFactory* factory = device_->dwrite_factory();
    if (factory == nullptr) {
        return nullptr;
    }
    Microsoft::WRL::ComPtr<IDWriteTextFormat> format;
    auto try_create = [&](const wchar_t* name) {
        return factory->CreateTextFormat(name, nullptr, static_cast<DWRITE_FONT_WEIGHT>(weight),
                                         DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, size,
                                         L"en-us", &format);
    };
    HRESULT hr = try_create(selected_family.c_str());
    if (FAILED(hr) && selected_family == L"Segoe Fluent Icons") {
        hr = try_create(L"Segoe MDL2 Assets");
    }
    if (FAILED(hr)) {
        hr = try_create(L"Segoe UI");
    }
    if (FAILED(hr) || format == nullptr) {
        return nullptr;
    }
    format->SetWordWrapping(wrap ? DWRITE_WORD_WRAPPING_WRAP : DWRITE_WORD_WRAPPING_NO_WRAP);
    format->SetParagraphAlignment(wrap ? DWRITE_PARAGRAPH_ALIGNMENT_NEAR
                                       : DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    IDWriteTextFormat* raw = format.Get();
    format_cache_.emplace(key, std::move(format));
    return raw;
}

IDWriteTextLayout* Renderer::get_text_layout(const std::wstring& text, const RectF& layout_rect,
                                             float size, int weight, TextAlign align,
                                             const std::wstring& family, bool wrap) {
    const int width_key = round_int(layout_rect.width() * 10.0f);
    std::wstring key = text;
    key.push_back(L'\x1f');
    key += std::to_wstring(round_int(size * 10.0f));
    key += L"\x1f";
    key += std::to_wstring(weight);
    key += L"\x1f";
    key += std::to_wstring(width_key);
    key += L"\x1f";
    key += std::to_wstring(static_cast<int>(align));
    key += L"\x1f";
    key += wrap ? L"w" : L"n";
    key += family;
    auto it = layout_cache_.find(key);
    if (it != layout_cache_.end()) {
        return it->second.Get();
    }
    if (layout_cache_.size() > 64) {
        layout_cache_.clear();
    }
    IDWriteTextFormat* format = get_text_format(size, weight, family, wrap);
    IDWriteFactory* factory = device_->dwrite_factory();
    if (format == nullptr || factory == nullptr) {
        return nullptr;
    }
    Microsoft::WRL::ComPtr<IDWriteTextLayout> layout;
    const HRESULT hr = factory->CreateTextLayout(
        text.c_str(), static_cast<UINT32>(text.size()), format,
        static_cast<float>(std::max(1, width_key)) / 10.0f, layout_rect.height(), &layout);
    if (FAILED(hr) || layout == nullptr) {
        return nullptr;
    }
    switch (align) {
    case TextAlign::Left:
        layout->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_LEADING);
        break;
    case TextAlign::Center:
        layout->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
        break;
    case TextAlign::Right:
        layout->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_TRAILING);
        break;
    }
    IDWriteTextLayout* raw = layout.Get();
    layout_cache_.emplace(std::move(key), std::move(layout));
    return raw;
}

void Renderer::fill_squircle(const RectF& rect, float radius, float exponent,
                             const core::Color& color) {
    ID2D1DeviceContext* context = device_->d2d_context();
    ID2D1PathGeometry* geometry = get_squircle_geometry(rect, radius, exponent);
    if (context == nullptr || geometry == nullptr || brush_ == nullptr) {
        return;
    }
    brush_->SetColor(to_d2d(color));
    context->FillGeometry(geometry, brush_.Get());
}

void Renderer::draw_dot(const PointF& center, float radius, const core::Color& color) {
    ID2D1DeviceContext* context = device_->d2d_context();
    if (context == nullptr || brush_ == nullptr) {
        return;
    }
    brush_->SetColor(to_d2d(color));
    const D2D1_ELLIPSE ellipse = D2D1::Ellipse(D2D1::Point2F(center.x, center.y), radius, radius);
    context->FillEllipse(ellipse, brush_.Get());
}

void Renderer::push_clip(const RectF& rect) {
    ID2D1DeviceContext* context = device_->d2d_context();
    if (context == nullptr) {
        return;
    }
    context->PushAxisAlignedClip(D2D1::RectF(rect.left, rect.top, rect.right, rect.bottom),
                                 D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
    ++clip_depth_;
}

void Renderer::pop_clip() {
    ID2D1DeviceContext* context = device_->d2d_context();
    if (context == nullptr || clip_depth_ <= 0) {
        return;
    }
    context->PopAxisAlignedClip();
    --clip_depth_;
}

void Renderer::draw_text(const std::wstring& text, const RectF& layout_rect, float size, int weight,
                         const core::Color& color, TextAlign align, const std::wstring& family,
                         bool wrap) {
    ID2D1DeviceContext* context = device_->d2d_context();
    IDWriteTextLayout* layout =
        get_text_layout(text, layout_rect, size, weight, align, family, wrap);
    if (context == nullptr || layout == nullptr || brush_ == nullptr) {
        return;
    }
    brush_->SetColor(to_d2d(color));
    context->DrawTextLayout(D2D1::Point2F(layout_rect.left, layout_rect.top), layout, brush_.Get());
}

float Renderer::measure_text(const std::wstring& text, float size, int weight,
                             const std::wstring& family) {
    if (text.empty()) {
        return 0.0f;
    }
    IDWriteTextLayout* layout = get_text_layout(text, RectF{0.0f, 0.0f, 4096.0f, 100.0f}, size,
                                                weight, TextAlign::Left, family);
    if (layout == nullptr) {
        return 0.0f;
    }
    DWRITE_TEXT_METRICS metrics{};
    if (FAILED(layout->GetMetrics(&metrics))) {
        return 0.0f;
    }
    return metrics.widthIncludingTrailingWhitespace;
}

void Renderer::draw_symbol(const std::wstring& glyph, const RectF& layout_rect, float size,
                           const core::Color& color, TextAlign align) {
    draw_text(glyph, layout_rect, size, 400, color, align, L"Segoe Fluent Icons");
}

bool Renderer::symbol_ink_offset(const std::wstring& glyph, float size, float& dx, float& dy) {
    const auto key = std::make_pair(glyph, round_int(size * 10.0f));
    const auto found = symbol_offset_cache_.find(key);
    if (found != symbol_offset_cache_.end()) {
        dx = found->second.first;
        dy = found->second.second;
        return found->second.first != 0.0f || found->second.second != 0.0f;
    }
    dx = 0.0f;
    dy = 0.0f;
    // A centered layout in a square reference box: alignment shifts linearly with the box, so
    // the offset between the box center and the ink center is the same for any square box.
    const RectF reference{0.0f, 0.0f, 1000.0f, 1000.0f};
    IDWriteTextLayout* layout =
        get_text_layout(glyph, reference, size, 400, TextAlign::Center, L"Segoe Fluent Icons");
    ID2D1Factory* factory = device_ != nullptr ? device_->d2d_factory() : nullptr;
    if (layout != nullptr && factory != nullptr) {
        InkBoundsCapture capture(factory);
        if (SUCCEEDED(layout->Draw(nullptr, &capture, 0.0f, 0.0f)) && capture.have_bounds()) {
            const D2D1_RECT_F bounds = capture.bounds();
            dx = reference.width() * 0.5f - (bounds.left + bounds.right) * 0.5f;
            dy = reference.height() * 0.5f - (bounds.top + bounds.bottom) * 0.5f;
        }
    }
    symbol_offset_cache_.emplace(key, std::make_pair(dx, dy));
    return dx != 0.0f || dy != 0.0f;
}

void Renderer::draw_symbol_centered(const std::wstring& glyph, const RectF& layout_rect, float size,
                                    const core::Color& color) {
    float dx = 0.0f;
    float dy = 0.0f;
    symbol_ink_offset(glyph, size, dx, dy);
    draw_text(glyph,
              RectF{layout_rect.left + dx, layout_rect.top + dy, layout_rect.right + dx,
                    layout_rect.bottom + dy},
              size, 400, color, TextAlign::Center, L"Segoe Fluent Icons");
}

void Renderer::draw_icon(const std::wstring& key, const uint8_t* bgra, int width, int height,
                         const RectF& dest_rect, float corner_radius, float exponent) {
    ID2D1DeviceContext* context = device_->d2d_context();
    if (context == nullptr || bgra == nullptr || width <= 0 || height <= 0 || key.empty()) {
        return;
    }
    auto it = icon_cache_.find(key);
    if (it == icon_cache_.end()) {
        if (icon_cache_.size() >= 2048) {
            icon_cache_.clear();
        }
        const D2D1_BITMAP_PROPERTIES1 properties = D2D1::BitmapProperties1(
            D2D1_BITMAP_OPTIONS_NONE,
            D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED), 96.0f,
            96.0f);
        Microsoft::WRL::ComPtr<ID2D1Bitmap1> bitmap;
        const HRESULT hr = context->CreateBitmap(
            D2D1::SizeU(static_cast<UINT32>(width), static_cast<UINT32>(height)), bgra,
            static_cast<UINT32>(width) * 4, &properties, &bitmap);
        if (FAILED(hr) || bitmap == nullptr) {
            return;
        }
        it = icon_cache_.emplace(key, std::move(bitmap)).first;
    }
    if (it->second == nullptr) {
        return;
    }
    ID2D1PathGeometry* geometry = nullptr;
    if (corner_radius > 0.0f) {
        geometry = get_squircle_geometry(dest_rect, corner_radius, exponent);
    }
    if (geometry != nullptr) {
        const D2D1_LAYER_PARAMETERS1 layer = D2D1::LayerParameters1(
            D2D1::InfiniteRect(), geometry, D2D1_ANTIALIAS_MODE_PER_PRIMITIVE,
            D2D1::IdentityMatrix(), 1.0f, nullptr, D2D1_LAYER_OPTIONS1_NONE);
        context->PushLayer(&layer, nullptr);
        context->DrawBitmap(
            it->second.Get(),
            D2D1::RectF(dest_rect.left, dest_rect.top, dest_rect.right, dest_rect.bottom), 1.0f,
            D2D1_BITMAP_INTERPOLATION_MODE_LINEAR);
        context->PopLayer();
        return;
    }
    context->DrawBitmap(
        it->second.Get(),
        D2D1::RectF(dest_rect.left, dest_rect.top, dest_rect.right, dest_rect.bottom), 1.0f,
        D2D1_BITMAP_INTERPOLATION_MODE_LINEAR);
}

void Renderer::evict_icon(const std::wstring& key) {
    icon_cache_.erase(key);
}

void Renderer::set_font_family(const std::wstring& family) {
    if (family == font_family_) {
        return;
    }
    font_family_ = family;
    invalidate_text_cache();
}

void Renderer::invalidate_text_cache() {
    format_cache_.clear();
    layout_cache_.clear();
    symbol_offset_cache_.clear();
}

void Renderer::fail_liquid_shader(const std::string& reason) {
    if (liquid_shader_failed_) {
        return;
    }
    liquid_shader_failed_ = true;
    spdlog::warn("liquid glass shader unavailable ({}); liquid falls back to blur", reason);
}

ID2D1Effect* Renderer::ensure_liquid_effect() {
    if (liquid_shader_failed_) {
        return nullptr;
    }
    if (liquid_effect_ != nullptr) {
        return liquid_effect_.Get();
    }
    if (device_ == nullptr || device_->d2d_context() == nullptr ||
        device_->d2d_factory() == nullptr) {
        fail_liquid_shader("graphics device unavailable");
        return nullptr;
    }
    std::string error;
    if (!register_liquid_glass_effect(device_->d2d_factory(), error)) {
        fail_liquid_shader(error);
        return nullptr;
    }
    Microsoft::WRL::ComPtr<ID2D1Effect> effect;
    if (!create_liquid_glass_effect(device_->d2d_context(), &effect, error)) {
        fail_liquid_shader(error);
        return nullptr;
    }
    Microsoft::WRL::ComPtr<ID2D1Image> image;
    effect->GetOutput(&image);
    if (image == nullptr) {
        fail_liquid_shader("reading the effect output failed");
        return nullptr;
    }
    liquid_effect_ = std::move(effect);
    liquid_image_ = std::move(image);
    return liquid_effect_.Get();
}

void Renderer::draw_squircle_glass(const RectF& rect, float radius, float exponent,
                                   const core::Theme& theme, bool dark_variant,
                                   core::GlassMode mode) {
    ID2D1DeviceContext* context = device_->d2d_context();
    ID2D1PathGeometry* geometry = get_squircle_geometry(rect, radius, exponent);
    if (context == nullptr || geometry == nullptr || brush_ == nullptr) {
        return;
    }
    const core::ColorSet& colors = theme.colors(dark_variant);

    if (mode == core::GlassMode::Off || backdrop_ == nullptr) {
        fill_squircle(rect, radius, exponent, colors.surface);
        if (mode != core::GlassMode::Off) {
            // No backdrop available (for example protected content): tint over the flat fill.
            fill_squircle(rect, radius, exponent, glass_tint_color(theme.glass, colors));
        }
        return;
    }

    const float pad_dip =
        static_cast<float>(backdrop_pad_px_) * 96.0f / std::max(1.0f, backdrop_dpi_);
    const D2D1_POINT_2F image_offset = D2D1::Point2F(-pad_dip, -pad_dip);
    const D2D1_LAYER_PARAMETERS1 layer =
        D2D1::LayerParameters1(D2D1::InfiniteRect(), geometry, D2D1_ANTIALIAS_MODE_PER_PRIMITIVE,
                               D2D1::IdentityMatrix(), 1.0f, nullptr, D2D1_LAYER_OPTIONS1_NONE);
    context->PushLayer(&layer, nullptr);

    if (blur_effect_ == nullptr) {
        if (SUCCEEDED(context->CreateEffect(CLSID_D2D1GaussianBlur, &blur_effect_)) &&
            blur_effect_ != nullptr) {
            blur_effect_.As(&blur_image_);
        }
    }
    bool drew_liquid = false;
    if (blur_effect_ != nullptr && blur_image_ != nullptr) {
        blur_effect_->SetInput(0, backdrop_.Get());
        blur_effect_->SetValue(D2D1_GAUSSIANBLUR_PROP_STANDARD_DEVIATION,
                               std::max(0.1f, theme.glass.blur_radius * 0.5f));
        blur_effect_->SetValue(D2D1_GAUSSIANBLUR_PROP_OPTIMIZATION,
                               D2D1_GAUSSIANBLUR_OPTIMIZATION_BALANCED);

        if (mode == core::GlassMode::Liquid) {
            ID2D1Effect* liquid = ensure_liquid_effect();
            const D2D1_SIZE_U image_size =
                backdrop_ != nullptr ? backdrop_->GetPixelSize() : D2D1::SizeU(0, 0);
            if (liquid != nullptr && liquid_image_ != nullptr && image_size.width > 0 &&
                image_size.height > 0 && backdrop_dpi_ > 0.0f) {
                const float to_px = backdrop_dpi_ / 96.0f;
                const float pad_px = static_cast<float>(backdrop_pad_px_);
                const float radius_px = radius * to_px;
                LiquidGlassParams params{};
                params.shape_rect[0] = rect.left * to_px + pad_px;
                params.shape_rect[1] = rect.top * to_px + pad_px;
                params.shape_rect[2] = rect.right * to_px + pad_px;
                params.shape_rect[3] = rect.bottom * to_px + pad_px;
                params.shape_data[0] = radius_px;
                params.shape_data[1] = exponent;
                // The bend lives in a bevel band along the rim, tied to the corner radius and
                // capped to the shape. The flat interior stays unbent.
                const float min_side_dip = std::min(rect.width(), rect.height());
                const float half_min_px = min_side_dip * 0.5f * to_px;
                const float band_dip = std::clamp(radius * 1.15f, 9.0f, 36.0f);
                params.shape_data[2] =
                    std::max(1.0f, std::min(band_dip * to_px, half_min_px * 0.9f));
                // Size factor: small tiles bend and shade lightly, large panels deeper.
                params.shape_data[3] =
                    std::clamp((min_side_dip - 88.0f) / (360.0f - 88.0f), 0.0f, 1.0f);
                params.edge_data[0] = theme.glass.edge_width * to_px;
                params.edge_data[1] = to_px;
                params.edge_data[2] =
                    std::min(theme.glass.refraction * radius_px * kLiquidLensDisplacement,
                             pad_px * kLiquidMaxDisplacementFraction);
                params.edge_data[3] = kLiquidDispersion;
                params.edge_color[0] = theme.glass.edge_highlight.r;
                params.edge_color[1] = theme.glass.edge_highlight.g;
                params.edge_color[2] = theme.glass.edge_highlight.b;
                params.edge_color[3] = theme.glass.edge_highlight.a;
                const core::Color tint = glass_tint_color(theme.glass, colors);
                params.tint_color[0] = tint.r;
                params.tint_color[1] = tint.g;
                params.tint_color[2] = tint.b;
                params.tint_color[3] = tint.a;
                params.image_data[0] = static_cast<float>(image_size.width);
                params.image_data[1] = static_cast<float>(image_size.height);

                liquid->SetInput(0, blur_image_.Get());
                // Sharp backdrop for the refracted bevel; the center stays frosted.
                liquid->SetInput(1, backdrop_.Get());
                // Send the constant blob only when it differs from the previous draw. Shape, DPI,
                // theme and backdrop size only change now and then.
                if (!liquid_params_valid_ ||
                    std::memcmp(&params, &liquid_params_, sizeof(params)) != 0) {
                    const HRESULT hr = set_liquid_glass_params(liquid, params);
                    if (SUCCEEDED(hr)) {
                        liquid_params_ = params;
                        liquid_params_valid_ = true;
                    } else {
                        fail_liquid_shader("setting shader constants failed");
                    }
                }
                if (liquid_params_valid_ && !liquid_shader_failed_) {
                    context->DrawImage(liquid_image_.Get(), image_offset);
                    drew_liquid = true;
                }
            }
        }
        if (!drew_liquid) {
            // Blur mode, or the blur fallback when the liquid shader is unavailable: the same
            // blurred backdrop plus theme tint.
            context->DrawImage(blur_image_.Get(), image_offset);
            brush_->SetColor(to_d2d(glass_tint_color(theme.glass, colors)));
            context->FillGeometry(geometry, brush_.Get());
        }
    } else {
        context->DrawImage(backdrop_.Get(), image_offset);
        brush_->SetColor(to_d2d(glass_tint_color(theme.glass, colors)));
        context->FillGeometry(geometry, brush_.Get());
    }

    context->PopLayer();
}

ID2D1LinearGradientBrush* Renderer::ensure_blur_shadow_mask(bool horizontal, float start, float end,
                                                            float fraction) {
    auto& brush = horizontal ? blur_shadow_h_ : blur_shadow_v_;
    auto& cached_start = horizontal ? blur_shadow_h_start_ : blur_shadow_v_start_;
    auto& cached_end = horizontal ? blur_shadow_h_end_ : blur_shadow_v_end_;
    auto& cached_fraction = horizontal ? blur_shadow_h_fraction_ : blur_shadow_v_fraction_;
    if (brush != nullptr && cached_start == start && cached_end == end &&
        std::fabs(cached_fraction - fraction) < 1e-4f) {
        return brush.Get();
    }
    brush.Reset();
    cached_fraction = -1.0f;
    ID2D1DeviceContext* context = device_->d2d_context();
    if (context == nullptr) {
        return nullptr;
    }
    const D2D1_GRADIENT_STOP stops[4] = {{0.0f, D2D1::ColorF(1.0f, 1.0f, 1.0f, 0.0f)},
                                         {fraction, D2D1::ColorF(1.0f, 1.0f, 1.0f, 1.0f)},
                                         {1.0f - fraction, D2D1::ColorF(1.0f, 1.0f, 1.0f, 1.0f)},
                                         {1.0f, D2D1::ColorF(1.0f, 1.0f, 1.0f, 0.0f)}};
    Microsoft::WRL::ComPtr<ID2D1GradientStopCollection> collection;
    if (FAILED(context->CreateGradientStopCollection(stops, 4, &collection)) ||
        collection == nullptr) {
        return nullptr;
    }
    // The gradient spans the panel in layer coordinates, so the layer mask transform stays
    // identity. A unit gradient with a scaled mask transform samples past the gradient end
    // and masks the whole panel away (D-047).
    const D2D1_POINT_2F start_point =
        horizontal ? D2D1::Point2F(start, 0.0f) : D2D1::Point2F(0.0f, start);
    const D2D1_POINT_2F end_point =
        horizontal ? D2D1::Point2F(end, 0.0f) : D2D1::Point2F(0.0f, end);
    if (FAILED(context->CreateLinearGradientBrush(
            D2D1::LinearGradientBrushProperties(start_point, end_point), collection.Get(),
            &brush)) ||
        brush == nullptr) {
        brush.Reset();
        return nullptr;
    }
    cached_start = start;
    cached_end = end;
    cached_fraction = fraction;
    return brush.Get();
}

void Renderer::draw_blur_shadow(const RectF& rect, float radius, float exponent, float feather,
                                const core::Theme& theme, bool dark_variant, core::GlassMode mode) {
    ID2D1DeviceContext* context = device_->d2d_context();
    if (context == nullptr || rect.width() <= 0.0f || rect.height() <= 0.0f) {
        return;
    }
    const core::ColorSet& colors = theme.colors(dark_variant);
    if (mode == core::GlassMode::Off || backdrop_ == nullptr) {
        fill_squircle(rect, radius, exponent, colors.surface);
        if (mode != core::GlassMode::Off) {
            fill_squircle(rect, radius, exponent, glass_tint_color(theme.glass, colors));
        }
        return;
    }
    if (blur_effect_ == nullptr) {
        if (SUCCEEDED(context->CreateEffect(CLSID_D2D1GaussianBlur, &blur_effect_)) &&
            blur_effect_ != nullptr) {
            blur_effect_.As(&blur_image_);
        }
    }
    if (blur_effect_ == nullptr || blur_image_ == nullptr) {
        fill_squircle(rect, radius, exponent, colors.surface);
        return;
    }
    blur_effect_->SetInput(0, backdrop_.Get());
    blur_effect_->SetValue(D2D1_GAUSSIANBLUR_PROP_STANDARD_DEVIATION,
                           std::max(0.1f, theme.glass.blur_radius * 0.5f));
    blur_effect_->SetValue(D2D1_GAUSSIANBLUR_PROP_OPTIMIZATION,
                           D2D1_GAUSSIANBLUR_OPTIMIZATION_BALANCED);
    const float pad_dip =
        static_cast<float>(backdrop_pad_px_) * 96.0f / std::max(1.0f, backdrop_dpi_);
    const D2D1_POINT_2F image_offset = D2D1::Point2F(-pad_dip, -pad_dip);
    const float width = rect.width();
    const float height = rect.height();
    const float fade = std::clamp(feather, 0.5f, std::min(width, height) * 0.5f - 0.01f);
    // One white-to-transparent linear gradient per axis, both spanning the panel rect in layer
    // coordinates and cached by start, end and fade fraction. Two nested opacity layers multiply
    // the fades, so all four edges fade softly.
    ID2D1LinearGradientBrush* horizontal =
        ensure_blur_shadow_mask(true, rect.left, rect.right, fade / width);
    ID2D1LinearGradientBrush* vertical =
        ensure_blur_shadow_mask(false, rect.top, rect.bottom, fade / height);
    if (horizontal == nullptr || vertical == nullptr) {
        fill_squircle(rect, radius, exponent, colors.surface);
        return;
    }
    const D2D1_RECT_F bounds = D2D1::RectF(rect.left, rect.top, rect.right, rect.bottom);
    const D2D1_LAYER_PARAMETERS1 horizontal_layer = D2D1::LayerParameters1(
        bounds, nullptr, D2D1_ANTIALIAS_MODE_PER_PRIMITIVE, D2D1::Matrix3x2F::Identity(), 1.0f,
        horizontal, D2D1_LAYER_OPTIONS1_NONE);
    const D2D1_LAYER_PARAMETERS1 vertical_layer = D2D1::LayerParameters1(
        bounds, nullptr, D2D1_ANTIALIAS_MODE_PER_PRIMITIVE, D2D1::Matrix3x2F::Identity(), 1.0f,
        vertical, D2D1_LAYER_OPTIONS1_NONE);
    context->PushLayer(&horizontal_layer, nullptr);
    context->PushLayer(&vertical_layer, nullptr);
    context->DrawImage(blur_image_.Get(), image_offset);
    context->PopLayer();
    context->PopLayer();
}

} // namespace island::ui
