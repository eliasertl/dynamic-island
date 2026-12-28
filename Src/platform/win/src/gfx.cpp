#include "island/platform/gfx.hpp"

#include <sstream>

namespace island::platform {
namespace {

std::string hr_error(const char* what, HRESULT hr) {
    std::ostringstream stream;
    stream << what << " failed (HRESULT 0x" << std::hex << static_cast<unsigned long>(hr) << ")";
    return stream.str();
}

} // namespace

std::unique_ptr<GfxDevice> GfxDevice::create(std::string& error) {
    auto device = std::unique_ptr<GfxDevice>(new GfxDevice());
    if (!device->init(error)) {
        return nullptr;
    }
    return device;
}

bool GfxDevice::init(std::string& error) {
    D3D_FEATURE_LEVEL feature_level{};
    const D3D_FEATURE_LEVEL requested[] = {D3D_FEATURE_LEVEL_11_1, D3D_FEATURE_LEVEL_11_0};
    const UINT flags = D3D11_CREATE_DEVICE_BGRA_SUPPORT;
    HRESULT hr = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, flags, requested,
                                   ARRAYSIZE(requested), D3D11_SDK_VERSION, &d3d_, &feature_level,
                                   &d3d_context_);
    if (FAILED(hr)) {
        // WARP fallback when no hardware device is available.
        hr = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, flags, requested,
                               ARRAYSIZE(requested), D3D11_SDK_VERSION, &d3d_, &feature_level,
                               &d3d_context_);
    }
    if (FAILED(hr)) {
        error = hr_error("D3D11CreateDevice", hr);
        return false;
    }

    ComPtr<IDXGIDevice> dxgi_device;
    hr = d3d_.As(&dxgi_device);
    if (FAILED(hr)) {
        error = hr_error("ID3D11Device::QueryInterface(IDXGIDevice)", hr);
        return false;
    }
    ComPtr<IDXGIAdapter> adapter;
    hr = dxgi_device->GetAdapter(&adapter);
    if (FAILED(hr)) {
        error = hr_error("IDXGIDevice::GetAdapter", hr);
        return false;
    }
    hr = adapter->GetParent(IID_PPV_ARGS(&dxgi_));
    if (FAILED(hr)) {
        error = hr_error("IDXGIAdapter::GetParent(IDXGIFactory2)", hr);
        return false;
    }

    D2D1_FACTORY_OPTIONS factory_options{};
#ifdef _DEBUG
    factory_options.debugLevel = D2D1_DEBUG_LEVEL_INFORMATION;
#endif
    hr = D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, __uuidof(ID2D1Factory1),
                           &factory_options, &d2d_factory_);
    if (FAILED(hr)) {
        error = hr_error("D2D1CreateFactory", hr);
        return false;
    }
    hr = d2d_factory_->CreateDevice(dxgi_device.Get(), &d2d_device_);
    if (FAILED(hr)) {
        error = hr_error("ID2D1Factory1::CreateDevice", hr);
        return false;
    }
    hr = d2d_device_->CreateDeviceContext(D2D1_DEVICE_CONTEXT_OPTIONS_NONE, &d2d_context_);
    if (FAILED(hr)) {
        error = hr_error("ID2D1Device::CreateDeviceContext", hr);
        return false;
    }
    hr =
        DCompositionCreateDevice2(dxgi_device.Get(), __uuidof(IDCompositionDesktopDevice), &dcomp_);
    if (FAILED(hr)) {
        ComPtr<IDCompositionDevice> base_device;
        hr = DCompositionCreateDevice(dxgi_device.Get(), IID_PPV_ARGS(&base_device));
        if (SUCCEEDED(hr)) {
            hr = base_device.As(&dcomp_);
        }
    }
    if (FAILED(hr) || dcomp_ == nullptr) {
        error = hr_error("DCompositionCreateDevice2", hr);
        return false;
    }
    hr = DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory),
                             reinterpret_cast<IUnknown**>(dwrite_.GetAddressOf()));
    if (FAILED(hr)) {
        error = hr_error("DWriteCreateFactory", hr);
        return false;
    }
    d2d_context_->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
    d2d_context_->SetAntialiasMode(D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
    return true;
}

ID2D1DeviceContext* CompositionSurface::context() const {
    return device_ != nullptr ? device_->d2d_context() : nullptr;
}

std::unique_ptr<CompositionSurface> CompositionSurface::create(GfxDevice& device, HWND hwnd,
                                                               int width_px, int height_px,
                                                               float dpi, std::string& error) {
    auto surface = std::unique_ptr<CompositionSurface>(new CompositionSurface());
    surface->device_ = &device;
    surface->hwnd_ = hwnd;
    surface->width_px_ = width_px;
    surface->height_px_ = height_px;
    surface->dpi_ = dpi;

    DXGI_SWAP_CHAIN_DESC1 desc{};
    desc.Width = static_cast<UINT>(width_px);
    desc.Height = static_cast<UINT>(height_px);
    desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    desc.Stereo = FALSE;
    desc.SampleDesc.Count = 1;
    desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    desc.BufferCount = 2;
    desc.Scaling = DXGI_SCALING_STRETCH;
    desc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL;
    desc.AlphaMode = DXGI_ALPHA_MODE_PREMULTIPLIED;

    HRESULT hr = device.dxgi_factory()->CreateSwapChainForComposition(
        device.d3d_device(), &desc, nullptr, &surface->swap_chain_);
    if (FAILED(hr)) {
        error = hr_error("CreateSwapChainForComposition", hr);
        return nullptr;
    }
    if (!surface->create_target(error)) {
        return nullptr;
    }

    hr = device.dcomp_device()->CreateTargetForHwnd(hwnd, TRUE, &surface->comp_target_);
    if (FAILED(hr)) {
        error = hr_error("IDCompositionDesktopDevice::CreateTargetForHwnd", hr);
        return nullptr;
    }
    hr = device.dcomp_device()->CreateVisual(&surface->visual_);
    if (FAILED(hr)) {
        error = hr_error("IDCompositionDesktopDevice::CreateVisual", hr);
        return nullptr;
    }
    hr = surface->visual_->SetContent(surface->swap_chain_.Get());
    if (FAILED(hr)) {
        error = hr_error("IDCompositionVisual::SetContent", hr);
        return nullptr;
    }
    hr = surface->comp_target_->SetRoot(surface->visual_.Get());
    if (FAILED(hr)) {
        error = hr_error("IDCompositionTarget::SetRoot", hr);
        return nullptr;
    }
    hr = device.dcomp_device()->Commit();
    if (FAILED(hr)) {
        error = hr_error("IDCompositionDesktopDevice::Commit", hr);
        return nullptr;
    }
    return surface;
}

bool CompositionSurface::create_target(std::string& error) {
    ComPtr<IDXGISurface> dxgi_surface;
    HRESULT hr = swap_chain_->GetBuffer(0, IID_PPV_ARGS(&dxgi_surface));
    if (FAILED(hr)) {
        error = hr_error("IDXGISwapChain1::GetBuffer", hr);
        return false;
    }
    const D2D1_BITMAP_PROPERTIES1 properties = D2D1::BitmapProperties1(
        D2D1_BITMAP_OPTIONS_TARGET | D2D1_BITMAP_OPTIONS_CANNOT_DRAW,
        D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED), dpi_, dpi_);
    hr = device_->d2d_context()->CreateBitmapFromDxgiSurface(dxgi_surface.Get(), &properties,
                                                             &target_);
    if (FAILED(hr)) {
        error = hr_error("ID2D1DeviceContext::CreateBitmapFromDxgiSurface", hr);
        return false;
    }
    return true;
}

bool CompositionSurface::resize(int width_px, int height_px, float dpi, std::string& error) {
    if (width_px <= 0 || height_px <= 0) {
        return true;
    }
    if (width_px == width_px_ && height_px == height_px_ && dpi == dpi_) {
        return true;
    }
    if (device_ != nullptr && device_->d2d_context() != nullptr) {
        device_->d2d_context()->SetTarget(nullptr);
    }
    target_.Reset();
    const HRESULT hr = swap_chain_->ResizeBuffers(
        0, static_cast<UINT>(width_px), static_cast<UINT>(height_px), DXGI_FORMAT_UNKNOWN, 0);
    if (FAILED(hr)) {
        error = hr_error("IDXGISwapChain1::ResizeBuffers", hr);
        return false;
    }
    width_px_ = width_px;
    height_px_ = height_px;
    dpi_ = dpi;
    return create_target(error);
}

bool CompositionSurface::present() {
    if (swap_chain_ == nullptr) {
        return false;
    }
    // Composition swap chains are paced by DWM. Present without blocking so the frame timer
    // keeps a steady 60 FPS cadence.
    const HRESULT hr = swap_chain_->Present(0, 0);
    if (device_ != nullptr && device_->dcomp_device() != nullptr) {
        device_->dcomp_device()->Commit();
    }
    return SUCCEEDED(hr);
}

} // namespace island::platform
