#pragma once

#include <d2d1_1.h>
#include <d3d11.h>
#include <dcomp.h>
#include <dwrite.h>
#include <dxgi1_2.h>
#include <windows.h>
#include <wrl/client.h>

#include <memory>
#include <string>

namespace island::platform {

using Microsoft::WRL::ComPtr;

/// Shared Direct3D 11, Direct2D 1.3, DirectComposition and DirectWrite device stack.
class GfxDevice {
public:
    static std::unique_ptr<GfxDevice> create(std::string& error);

    ID3D11Device* d3d_device() const {
        return d3d_.Get();
    }
    ID2D1Factory1* d2d_factory() const {
        return d2d_factory_.Get();
    }
    ID2D1Device* d2d_device() const {
        return d2d_device_.Get();
    }
    ID2D1DeviceContext* d2d_context() const {
        return d2d_context_.Get();
    }
    IDCompositionDesktopDevice* dcomp_device() const {
        return dcomp_.Get();
    }
    IDWriteFactory* dwrite_factory() const {
        return dwrite_.Get();
    }
    IDXGIFactory2* dxgi_factory() const {
        return dxgi_.Get();
    }

private:
    bool init(std::string& error);

    ComPtr<ID3D11Device> d3d_;
    ComPtr<ID3D11DeviceContext> d3d_context_;
    ComPtr<IDXGIFactory2> dxgi_;
    ComPtr<ID2D1Factory1> d2d_factory_;
    ComPtr<ID2D1Device> d2d_device_;
    ComPtr<ID2D1DeviceContext> d2d_context_;
    ComPtr<IDCompositionDesktopDevice> dcomp_;
    ComPtr<IDWriteFactory> dwrite_;
};

/// Per-window composition swap chain surface. Hosts a D2D target bitmap on the device context.
class CompositionSurface {
public:
    static std::unique_ptr<CompositionSurface> create(GfxDevice& device, HWND hwnd, int width_px,
                                                      int height_px, float dpi, std::string& error);

    bool resize(int width_px, int height_px, float dpi, std::string& error);
    bool present();

    ID2D1Bitmap1* target_bitmap() const {
        return target_.Get();
    }
    ID2D1DeviceContext* context() const;
    int width_px() const {
        return width_px_;
    }
    int height_px() const {
        return height_px_;
    }
    float dpi() const {
        return dpi_;
    }

private:
    bool create_target(std::string& error);

    GfxDevice* device_ = nullptr;
    HWND hwnd_ = nullptr;
    ComPtr<IDCompositionTarget> comp_target_;
    ComPtr<IDCompositionVisual2> visual_;
    ComPtr<IDXGISwapChain1> swap_chain_;
    ComPtr<ID2D1Bitmap1> target_;
    int width_px_ = 0;
    int height_px_ = 0;
    float dpi_ = 96.0f;
};

} // namespace island::platform
