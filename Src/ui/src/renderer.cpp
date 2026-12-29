#include "island/ui/renderer.hpp"

#include <d2d1_1helper.h>
#include <d2d1effects.h>

#include <algorithm>
#include <cmath>
#include <vector>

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
    displacement_maps_.clear();
    return true;
}

void Renderer::clear_backdrop() {
    backdrop_.Reset();
    backdrop_pad_px_ = 0;
    displacement_maps_.clear();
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

IDWriteTextFormat* Renderer::get_text_format(float size, int weight) {
    const auto key = std::make_pair(round_int(size * 10.0f), weight);
    auto it = format_cache_.find(key);
    if (it != format_cache_.end()) {
        return it->second.Get();
    }
    IDWriteFactory* factory = device_->dwrite_factory();
    if (factory == nullptr) {
        return nullptr;
    }
    Microsoft::WRL::ComPtr<IDWriteTextFormat> format;
    HRESULT hr = factory->CreateTextFormat(
        font_family_.c_str(), nullptr, static_cast<DWRITE_FONT_WEIGHT>(weight),
        DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, size, L"en-us", &format);
    if (FAILED(hr)) {
        hr = factory->CreateTextFormat(
            L"Segoe UI", nullptr, static_cast<DWRITE_FONT_WEIGHT>(weight), DWRITE_FONT_STYLE_NORMAL,
            DWRITE_FONT_STRETCH_NORMAL, size, L"en-us", &format);
    }
    if (FAILED(hr) || format == nullptr) {
        return nullptr;
    }
    format->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
    format->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    IDWriteTextFormat* raw = format.Get();
    format_cache_.emplace(key, std::move(format));
    return raw;
}

IDWriteTextLayout* Renderer::get_text_layout(const std::wstring& text, const RectF& layout_rect,
                                             float size, int weight, TextAlign align) {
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
    auto it = layout_cache_.find(key);
    if (it != layout_cache_.end()) {
        return it->second.Get();
    }
    if (layout_cache_.size() > 64) {
        layout_cache_.clear();
    }
    IDWriteTextFormat* format = get_text_format(size, weight);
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

void Renderer::draw_text(const std::wstring& text, const RectF& layout_rect, float size, int weight,
                         const core::Color& color, TextAlign align) {
    ID2D1DeviceContext* context = device_->d2d_context();
    IDWriteTextLayout* layout = get_text_layout(text, layout_rect, size, weight, align);
    if (context == nullptr || layout == nullptr || brush_ == nullptr) {
        return;
    }
    brush_->SetColor(to_d2d(color));
    context->DrawTextLayout(D2D1::Point2F(layout_rect.left, layout_rect.top), layout, brush_.Get());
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
}

ID2D1Bitmap1* Renderer::ensure_displacement_map(const RectF& rect, float radius, float exponent,
                                                float dpi, int padding_px) {
    ID2D1DeviceContext* context = device_->d2d_context();
    if (context == nullptr || backdrop_ == nullptr) {
        return nullptr;
    }
    const D2D1_SIZE_U pixel_size = backdrop_->GetPixelSize();
    if (pixel_size.width == 0 || pixel_size.height == 0) {
        return nullptr;
    }
    const auto key = std::make_tuple(round_int(rect.left * 10.0f), round_int(rect.top * 10.0f),
                                     round_int(rect.right * 10.0f), round_int(rect.bottom * 10.0f),
                                     round_int(radius * 10.0f), exponent, dpi, pixel_size.width,
                                     pixel_size.height, padding_px);
    const auto cached = displacement_maps_.find(key);
    if (cached != displacement_maps_.end()) {
        return cached->second.Get();
    }
    const float dip_scale = 96.0f / std::max(1.0f, dpi);
    const float pad_dip = static_cast<float>(padding_px) * dip_scale;
    const float band = std::max(4.0f, radius * 0.5f);
    std::vector<std::uint8_t> data(static_cast<std::size_t>(pixel_size.width) *
                                       static_cast<std::size_t>(pixel_size.height) * 4,
                                   128);
    for (UINT32 py = 0; py < pixel_size.height; ++py) {
        const float y = (static_cast<float>(py) + 0.5f) * dip_scale - pad_dip;
        for (UINT32 px = 0; px < pixel_size.width; ++px) {
            const float x = (static_cast<float>(px) + 0.5f) * dip_scale - pad_dip;
            const float sdf = squircle_sdf(rect, radius, exponent, x, y);
            const float falloff = std::clamp(1.0f - std::fabs(sdf) / band, 0.0f, 1.0f);
            const PointF gradient = squircle_gradient(rect, radius, exponent, x, y);
            const float dx = std::clamp(-gradient.x * falloff, -1.0f, 1.0f);
            const float dy = std::clamp(-gradient.y * falloff, -1.0f, 1.0f);
            const std::size_t offset =
                (static_cast<std::size_t>(py) * static_cast<std::size_t>(pixel_size.width) +
                 static_cast<std::size_t>(px)) *
                4;
            data[offset + 0] = 128;
            data[offset + 1] =
                static_cast<std::uint8_t>(std::clamp(128 + dy * 127.0f, 0.0f, 255.0f));
            data[offset + 2] =
                static_cast<std::uint8_t>(std::clamp(128 + dx * 127.0f, 0.0f, 255.0f));
            data[offset + 3] = 255;
        }
    }
    const D2D1_BITMAP_PROPERTIES1 properties = D2D1::BitmapProperties1(
        D2D1_BITMAP_OPTIONS_NONE,
        D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED), dpi, dpi);
    Microsoft::WRL::ComPtr<ID2D1Bitmap1> map;
    const HRESULT hr =
        context->CreateBitmap(pixel_size, data.data(), static_cast<UINT32>(pixel_size.width) * 4,
                              &properties, &map);
    if (FAILED(hr) || map == nullptr) {
        return nullptr;
    }
    ID2D1Bitmap1* raw = map.Get();
    displacement_maps_.emplace(key, std::move(map));
    return raw;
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
    if (blur_effect_ != nullptr && blur_image_ != nullptr) {
        blur_effect_->SetInput(0, backdrop_.Get());
        blur_effect_->SetValue(D2D1_GAUSSIANBLUR_PROP_STANDARD_DEVIATION,
                               std::max(0.1f, theme.glass.blur_radius * 0.5f));
        blur_effect_->SetValue(D2D1_GAUSSIANBLUR_PROP_OPTIMIZATION,
                               D2D1_GAUSSIANBLUR_OPTIMIZATION_BALANCED);

        const float pad_dip =
            static_cast<float>(backdrop_pad_px_) * 96.0f / std::max(1.0f, backdrop_dpi_);
        const D2D1_POINT_2F image_offset = D2D1::Point2F(-pad_dip, -pad_dip);
        ID2D1Bitmap1* displacement = nullptr;
        if (mode == core::GlassMode::Liquid && theme.glass.refraction > 0.0f) {
            displacement =
                ensure_displacement_map(rect, radius, exponent, dpi_, backdrop_pad_px_);
        }
        if (displacement != nullptr) {
            if (displace_effect_ == nullptr) {
                if (SUCCEEDED(
                        context->CreateEffect(CLSID_D2D1DisplacementMap, &displace_effect_)) &&
                    displace_effect_ != nullptr) {
                    displace_effect_.As(&displace_image_);
                }
            }
            if (displace_effect_ != nullptr && displace_image_ != nullptr) {
                displace_effect_->SetInput(0, blur_image_.Get());
                displace_effect_->SetInput(1, displacement);
                displace_effect_->SetValue(D2D1_DISPLACEMENTMAP_PROP_SCALE,
                                           std::max(0.0f, theme.glass.refraction * radius * 0.6f));
                context->DrawImage(displace_image_.Get(), image_offset);
            } else {
                context->DrawImage(blur_image_.Get(), image_offset);
            }
        } else {
            context->DrawImage(blur_image_.Get(), image_offset);
        }
    } else {
        context->DrawImage(backdrop_.Get(),
                           D2D1::Point2F(
                               -static_cast<float>(backdrop_pad_px_) * 96.0f /
                                   std::max(1.0f, backdrop_dpi_),
                               -static_cast<float>(backdrop_pad_px_) * 96.0f /
                                   std::max(1.0f, backdrop_dpi_)));
    }

    // Tint.
    brush_->SetColor(to_d2d(glass_tint_color(theme.glass, colors)));
    context->FillGeometry(geometry, brush_.Get());

    // Edge highlight, clipped inside the squircle.
    if (mode == core::GlassMode::Liquid && theme.glass.edge_width > 0.0f) {
        const core::Color edge = theme.glass.edge_highlight;
        D2D1_GRADIENT_STOP stops[2]{};
        stops[0].position = 0.0f;
        stops[0].color = D2D1::ColorF(edge.r, edge.g, edge.b, edge.a * 0.50f);
        stops[1].position = 1.0f;
        stops[1].color = D2D1::ColorF(edge.r, edge.g, edge.b, edge.a * 0.06f);
        Microsoft::WRL::ComPtr<ID2D1GradientStopCollection> collection;
        if (SUCCEEDED(context->CreateGradientStopCollection(stops, 2, &collection)) &&
            collection != nullptr) {
            Microsoft::WRL::ComPtr<ID2D1LinearGradientBrush> gradient;
            const D2D1_LINEAR_GRADIENT_BRUSH_PROPERTIES gradient_properties =
                D2D1::LinearGradientBrushProperties(D2D1::Point2F(rect.left, rect.top),
                                                    D2D1::Point2F(rect.left, rect.bottom));
            if (SUCCEEDED(context->CreateLinearGradientBrush(gradient_properties, collection.Get(),
                                                             &gradient)) &&
                gradient != nullptr) {
                context->DrawGeometry(geometry, gradient.Get(),
                                      std::max(0.5f, theme.glass.edge_width));
            }
        }
    }

    context->PopLayer();
}

} // namespace island::ui
