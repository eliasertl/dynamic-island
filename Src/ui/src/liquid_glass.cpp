#include "island/ui/liquid_glass.hpp"

#include <d2d1effectauthor.h>
#include <d2d1effecthelpers.h>
#include <wrl/client.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <new>
#include <sstream>
#include <vector>

#include "liquid_glass_shader.hpp"

namespace island::ui {
namespace {

// {7D4F1C2A-9A53-4E8B-9F21-4C6A8E3751D2}
constexpr GUID kLiquidGlassEffectId = {
    0x7d4f1c2a, 0x9a53, 0x4e8b, {0x9f, 0x21, 0x4c, 0x6a, 0x8e, 0x37, 0x51, 0xd2}};
// {3B8E6F14-2C7D-4A90-B516-8D27F4639A0E}
constexpr GUID kLiquidGlassShaderId = {
    0x3b8e6f14, 0x2c7d, 0x4a90, {0xb5, 0x16, 0x8d, 0x27, 0xf4, 0x63, 0x9a, 0x0e}};

constexpr wchar_t kConstantsProperty[] = L"Constants";

std::string hr_text(const char* what, HRESULT hr) {
    std::ostringstream stream;
    stream << what << " failed (HRESULT 0x" << std::hex << static_cast<unsigned long>(hr) << ")";
    return stream.str();
}

// Single-pass pixel shader transform for the liquid glass material. D2D feeds it two inputs: the
// blurred padded backdrop (frosted center) and the sharp padded backdrop (bevel refraction). It
// outputs the refracted, tinted and rim-lit glass image.
class LiquidGlassEffect final : public ID2D1EffectImpl, public ID2D1DrawTransform {
public:
    static HRESULT CALLBACK CreateInstance(IUnknown** effect) {
        if (effect == nullptr) {
            return E_POINTER;
        }
        *effect = nullptr;
        auto* instance = new (std::nothrow) LiquidGlassEffect();
        if (instance == nullptr) {
            return E_OUTOFMEMORY;
        }
        *effect = static_cast<ID2D1EffectImpl*>(instance);
        return S_OK;
    }

    // IUnknown
    IFACEMETHODIMP_(ULONG) AddRef() override {
        return ++ref_count_;
    }
    IFACEMETHODIMP_(ULONG) Release() override {
        const ULONG count = --ref_count_;
        if (count == 0) {
            delete this;
        }
        return count;
    }
    IFACEMETHODIMP QueryInterface(REFIID iid, void** out) override {
        if (out == nullptr) {
            return E_POINTER;
        }
        *out = nullptr;
        if (iid == __uuidof(ID2D1EffectImpl)) {
            *out = static_cast<ID2D1EffectImpl*>(this);
        } else if (iid == __uuidof(ID2D1DrawTransform)) {
            *out = static_cast<ID2D1DrawTransform*>(this);
        } else if (iid == __uuidof(ID2D1Transform)) {
            *out = static_cast<ID2D1Transform*>(this);
        } else if (iid == __uuidof(ID2D1TransformNode)) {
            *out = static_cast<ID2D1TransformNode*>(this);
        } else if (iid == __uuidof(IUnknown)) {
            *out = static_cast<ID2D1EffectImpl*>(this);
        } else {
            return E_NOINTERFACE;
        }
        AddRef();
        return S_OK;
    }

    // ID2D1EffectImpl
    IFACEMETHODIMP Initialize(ID2D1EffectContext* context, ID2D1TransformGraph* graph) override {
        if (context == nullptr || graph == nullptr) {
            return E_INVALIDARG;
        }
        HRESULT hr = context->LoadPixelShader(kLiquidGlassShaderId, island_liquid_glass_ps,
                                              static_cast<UINT32>(sizeof(island_liquid_glass_ps)));
        if (SUCCEEDED(hr)) {
            hr = graph->SetSingleTransformNode(this);
        }
        return hr;
    }
    IFACEMETHODIMP PrepareForRender(D2D1_CHANGE_TYPE) override {
        if (draw_info_ == nullptr) {
            return E_FAIL;
        }
        if (!constants_dirty_) {
            return S_OK;
        }
        const HRESULT hr = draw_info_->SetPixelShaderConstantBuffer(
            reinterpret_cast<const BYTE*>(&params_), sizeof(params_));
        if (SUCCEEDED(hr)) {
            constants_dirty_ = false;
        }
        return hr;
    }
    IFACEMETHODIMP SetGraph(ID2D1TransformGraph*) override {
        return E_NOTIMPL;
    }

    // ID2D1DrawTransform
    IFACEMETHODIMP SetDrawInfo(ID2D1DrawInfo* draw_info) override {
        if (draw_info == nullptr) {
            return E_INVALIDARG;
        }
        draw_info_ = draw_info;
        HRESULT hr = draw_info_->SetPixelShader(kLiquidGlassShaderId);
        if (SUCCEEDED(hr)) {
            const D2D1_INPUT_DESCRIPTION description{D2D1_FILTER_MIN_MAG_MIP_LINEAR, 0};
            hr = draw_info_->SetInputDescription(0, description);
            if (SUCCEEDED(hr)) {
                hr = draw_info_->SetInputDescription(1, description);
            }
        }
        return hr;
    }

    // ID2D1Transform
    IFACEMETHODIMP MapOutputRectToInputRects(const D2D1_RECT_L* output_rect,
                                             D2D1_RECT_L* input_rects,
                                             UINT32 input_rect_count) const override {
        if (input_rect_count != 2 || output_rect == nullptr || input_rects == nullptr) {
            return E_INVALIDARG;
        }
        // The shader samples the backdrop up to the maximum lens displacement (and the slightly
        // wider chromatic samples) outside the rim. Ask Direct2D for that margin around the
        // output rect for both inputs (blurred and sharp backdrop), otherwise the input textures
        // are cropped to the shape and the rim samples hit the empty border. Transform rectangles
        // and the shader's pixel offsets are in pixels, so the margin is in pixels too (not DIPs).
        const float spread =
            std::max(0.0f, params_.edge_data[2]) * (1.0f + std::max(0.0f, params_.edge_data[3]));
        const long expansion = static_cast<long>(std::ceil(spread)) + 2;
        for (UINT32 i = 0; i < input_rect_count; ++i) {
            input_rects[i].left = output_rect->left - expansion;
            input_rects[i].top = output_rect->top - expansion;
            input_rects[i].right = output_rect->right + expansion;
            input_rects[i].bottom = output_rect->bottom + expansion;
        }
        return S_OK;
    }
    IFACEMETHODIMP MapInputRectsToOutputRect(const D2D1_RECT_L* input_rects,
                                             const D2D1_RECT_L* input_opaque_sub_rects,
                                             UINT32 input_rect_count, D2D1_RECT_L* output_rect,
                                             D2D1_RECT_L* output_opaque_sub_rect) override {
        (void)input_opaque_sub_rects;
        if (input_rect_count != 2 || input_rects == nullptr || output_rect == nullptr ||
            output_opaque_sub_rect == nullptr) {
            return E_INVALIDARG;
        }
        *output_rect = input_rects[0];
        input_rect_ = input_rects[0];
        *output_opaque_sub_rect = D2D1_RECT_L{0, 0, 0, 0};
        return S_OK;
    }
    IFACEMETHODIMP MapInvalidRect(UINT32 input_index, D2D1_RECT_L invalid_input_rect,
                                  D2D1_RECT_L* invalid_output_rect) const override {
        (void)input_index;
        (void)invalid_input_rect;
        if (invalid_output_rect == nullptr) {
            return E_INVALIDARG;
        }
        *invalid_output_rect = input_rect_;
        return S_OK;
    }

    // ID2D1TransformNode
    IFACEMETHODIMP_(UINT32) GetInputCount() const override {
        return 2;
    }

    // "Constants" blob property callbacks.
    HRESULT SetConstants(const BYTE* data, UINT32 data_size) {
        if (data == nullptr || data_size != sizeof(LiquidGlassParams)) {
            return E_INVALIDARG;
        }
        std::memcpy(&params_, data, sizeof(params_));
        constants_dirty_ = true;
        return S_OK;
    }
    HRESULT GetConstants(BYTE* data, UINT32 data_size, UINT32* actual_size) const {
        if (actual_size != nullptr) {
            *actual_size = static_cast<UINT32>(sizeof(params_));
        }
        if (data != nullptr && data_size >= sizeof(params_)) {
            std::memcpy(data, &params_, sizeof(params_));
        }
        return S_OK;
    }

private:
    LiquidGlassEffect() = default;
    ~LiquidGlassEffect() = default;

    LiquidGlassParams params_{};
    bool constants_dirty_ = true;
    Microsoft::WRL::ComPtr<ID2D1DrawInfo> draw_info_;
    D2D1_RECT_L input_rect_{0, 0, 0, 0};
    ULONG ref_count_ = 1;
};

} // namespace

int liquid_glass_pad_px(float radius_dip, float refraction, float dpi) {
    const float to_px = std::max(0.0f, dpi) / 96.0f;
    const float max_disp =
        std::max(0.0f, refraction) * std::max(0.0f, radius_dip) * to_px * kLiquidLensDisplacement;
    const float ring = max_disp * (1.0f + kLiquidDispersion) / kLiquidMaxDisplacementFraction;
    return static_cast<int>(std::ceil(ring));
}

float liquid_glass_max_radius_dip(const island::core::Theme& theme) {
    return std::max({theme.radius.island, theme.radius.card, theme.radius.panel});
}

int glass_backdrop_pad_px(const island::core::Theme& theme, island::core::GlassMode mode,
                          float max_radius_dip, float dpi) {
    const float to_px = std::max(0.0f, dpi) / 96.0f;
    int pad = static_cast<int>(std::ceil(std::max(0.0f, theme.glass.blur_radius) * 1.5f * to_px));
    if (mode == island::core::GlassMode::Liquid) {
        pad = std::max(pad, liquid_glass_pad_px(max_radius_dip, theme.glass.refraction, dpi));
    }
    return pad;
}

bool register_liquid_glass_effect(ID2D1Factory1* factory, std::string& error) {
    if (factory == nullptr) {
        error = "no Direct2D factory";
        return false;
    }
    UINT32 effect_count = 0;
    if (SUCCEEDED(factory->GetRegisteredEffects(nullptr, 0, &effect_count, nullptr)) &&
        effect_count > 0) {
        std::vector<GUID> registered(effect_count);
        UINT32 returned = 0;
        if (SUCCEEDED(factory->GetRegisteredEffects(registered.data(), effect_count, &returned,
                                                    nullptr))) {
            for (UINT32 i = 0; i < returned; ++i) {
                if (IsEqualGUID(registered[i], kLiquidGlassEffectId)) {
                    return true;
                }
            }
        }
    }
    static const wchar_t kXml[] = LR"(<?xml version='1.0'?>
<Effect>
    <Property name='DisplayName' type='string' value='Island Liquid Glass'/>
    <Property name='Author' type='string' value='dynamic-island contributors'/>
    <Property name='Category' type='string' value='Stylize'/>
    <Property name='Description' type='string' value='Liquid glass refraction for squircles'/>
    <Inputs>
        <Input name='Source'/>
        <Input name='Backdrop'/>
    </Inputs>
    <Property name='Constants' type='blob'>
        <Property name='DisplayName' type='string' value='Constants'/>
    </Property>
</Effect>)";
    const D2D1_PROPERTY_BINDING bindings[] = {
        D2D1_BLOB_TYPE_BINDING(kConstantsProperty, &LiquidGlassEffect::SetConstants,
                               &LiquidGlassEffect::GetConstants),
    };
    const HRESULT hr =
        factory->RegisterEffectFromString(kLiquidGlassEffectId, kXml, bindings, ARRAYSIZE(bindings),
                                          &LiquidGlassEffect::CreateInstance);
    if (FAILED(hr)) {
        error = hr_text("RegisterEffectFromString", hr);
        return false;
    }
    return true;
}

bool create_liquid_glass_effect(ID2D1DeviceContext* context, ID2D1Effect** effect,
                                std::string& error) {
    if (context == nullptr) {
        error = "no Direct2D device context";
        return false;
    }
    if (effect == nullptr) {
        error = "no effect output";
        return false;
    }
    *effect = nullptr;
    Microsoft::WRL::ComPtr<ID2D1Effect> created;
    const HRESULT hr = context->CreateEffect(kLiquidGlassEffectId, &created);
    if (FAILED(hr) || created == nullptr) {
        error = hr_text("CreateEffect(Island Liquid Glass)", hr);
        return false;
    }
    *effect = created.Detach();
    return true;
}

HRESULT set_liquid_glass_params(ID2D1Effect* effect, const LiquidGlassParams& params) {
    if (effect == nullptr) {
        return E_INVALIDARG;
    }
    return effect->SetValueByName(kConstantsProperty, D2D1_PROPERTY_TYPE_BLOB,
                                  reinterpret_cast<const BYTE*>(&params), sizeof(params));
}

} // namespace island::ui
