#include "island/platform/screen_capture.hpp"

#include <algorithm>
#include <cstring>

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

ScreenCapture expand_screen_capture(const ScreenCapture& source, int left_pad, int top_pad,
                                    int right_pad, int bottom_pad) {
    ScreenCapture out;
    if (!source.valid() || left_pad < 0 || top_pad < 0 || right_pad < 0 || bottom_pad < 0) {
        return out;
    }
    out.width = source.width + left_pad + right_pad;
    out.height = source.height + top_pad + bottom_pad;
    out.bgra.resize(static_cast<std::size_t>(out.width) * static_cast<std::size_t>(out.height) * 4);
    const std::size_t src_row = static_cast<std::size_t>(source.width) * 4;
    const std::size_t dst_row = static_cast<std::size_t>(out.width) * 4;
    for (int y = 0; y < out.height; ++y) {
        const int sy = std::clamp(y - top_pad, 0, source.height - 1);
        std::uint8_t* dst = out.bgra.data() + static_cast<std::size_t>(y) * dst_row;
        const std::uint8_t* src = source.bgra.data() + static_cast<std::size_t>(sy) * src_row;
        const std::uint8_t* first = src;
        const std::uint8_t* last = src + (static_cast<std::size_t>(source.width) - 1) * 4;
        for (int x = 0; x < left_pad; ++x) {
            std::memcpy(dst + static_cast<std::size_t>(x) * 4, first, 4);
        }
        std::memcpy(dst + static_cast<std::size_t>(left_pad) * 4, src, src_row);
        for (int x = 0; x < right_pad; ++x) {
            std::memcpy(dst + (static_cast<std::size_t>(left_pad) + source.width + x) * 4, last, 4);
        }
    }
    return out;
}

bool exclude_window_from_capture(HWND hwnd) {
    if (hwnd == nullptr) {
        return false;
    }
    return SetWindowDisplayAffinity(hwnd, WDA_EXCLUDEFROMCAPTURE) != FALSE;
}

DesktopCapture::~DesktopCapture() {
    stop();
}

bool DesktopCapture::start(ID3D11Device* device, HMONITOR monitor, std::string& error) {
    stop();
    if (device == nullptr) {
        error = "no D3D device";
        return false;
    }
    Microsoft::WRL::ComPtr<IDXGIDevice> dxgi_device;
    HRESULT hr = device->QueryInterface(IID_PPV_ARGS(&dxgi_device));
    if (FAILED(hr) || dxgi_device == nullptr) {
        error = "IDXGIDevice query failed";
        return false;
    }
    Microsoft::WRL::ComPtr<IDXGIAdapter> adapter;
    hr = dxgi_device->GetAdapter(&adapter);
    if (FAILED(hr) || adapter == nullptr) {
        error = "IDXGIDevice::GetAdapter failed";
        return false;
    }
    Microsoft::WRL::ComPtr<IDXGIOutput> chosen;
    for (UINT i = 0;; ++i) {
        Microsoft::WRL::ComPtr<IDXGIOutput> output;
        if (adapter->EnumOutputs(i, &output) == DXGI_ERROR_NOT_FOUND) {
            break;
        }
        DXGI_OUTPUT_DESC desc{};
        if (SUCCEEDED(output->GetDesc(&desc))) {
            if (chosen == nullptr) {
                chosen = output;
            }
            if (desc.Monitor == monitor) {
                chosen = output;
                break;
            }
        }
    }
    if (chosen == nullptr) {
        error = "no DXGI output on the device adapter";
        return false;
    }
    Microsoft::WRL::ComPtr<IDXGIOutput1> output1;
    hr = chosen.As(&output1);
    if (FAILED(hr) || output1 == nullptr) {
        error = "IDXGIOutput1 query failed";
        return false;
    }
    DXGI_OUTPUT_DESC desc{};
    chosen->GetDesc(&desc);
    if (desc.AttachedToDesktop == FALSE) {
        error = "DXGI output is not attached to the desktop";
        return false;
    }
    hr = output1->DuplicateOutput(device, &duplication_);
    if (FAILED(hr) || duplication_ == nullptr) {
        error = "DuplicateOutput failed";
        return false;
    }
    DXGI_OUTDUPL_DESC duplication_desc{};
    duplication_->GetDesc(&duplication_desc);
    if (duplication_desc.ModeDesc.Format != DXGI_FORMAT_B8G8R8A8_UNORM) {
        stop();
        error = "desktop format is not BGRA8";
        return false;
    }
    device->GetImmediateContext(&context_);
    device_ = device;
    output_rect_ = desc.DesktopCoordinates;
    return true;
}

void DesktopCapture::stop() {
    staging_.Reset();
    duplication_.Reset();
    context_.Reset();
    device_.Reset();
    staging_width_ = 0;
    staging_height_ = 0;
    output_rect_ = RECT{0, 0, 0, 0};
}

bool DesktopCapture::ensure_staging(int width, int height) {
    if (staging_ != nullptr && staging_width_ == width && staging_height_ == height) {
        return true;
    }
    staging_.Reset();
    D3D11_TEXTURE2D_DESC desc{};
    desc.Width = static_cast<UINT>(width);
    desc.Height = static_cast<UINT>(height);
    desc.MipLevels = 1;
    desc.ArraySize = 1;
    desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    desc.SampleDesc.Count = 1;
    desc.Usage = D3D11_USAGE_STAGING;
    desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    const HRESULT hr = device_->CreateTexture2D(&desc, nullptr, &staging_);
    if (FAILED(hr) || staging_ == nullptr) {
        staging_.Reset();
        return false;
    }
    staging_width_ = width;
    staging_height_ = height;
    return true;
}

bool DesktopCapture::capture_rects(const std::vector<RECT>& rects,
                                   std::vector<ScreenCapture>& outs) {
    outs.clear();
    outs.resize(rects.size());
    if (duplication_ == nullptr || context_ == nullptr) {
        return false;
    }
    DXGI_OUTDUPL_FRAME_INFO info{};
    Microsoft::WRL::ComPtr<IDXGIResource> resource;
    HRESULT hr = duplication_->AcquireNextFrame(0, &info, &resource);
    if (hr == DXGI_ERROR_WAIT_TIMEOUT) {
        return false;
    }
    if (FAILED(hr)) {
        // Access lost (display change, lock screen): stop; the app restarts the capture.
        stop();
        return false;
    }
    Microsoft::WRL::ComPtr<ID3D11Texture2D> frame;
    if (SUCCEEDED(resource.As(&frame)) && frame != nullptr) {
        D3D11_TEXTURE2D_DESC frame_desc{};
        frame->GetDesc(&frame_desc);
        for (std::size_t index = 0; index < rects.size(); ++index) {
            const RECT& rect = rects[index];
            const int width = rect.right - rect.left;
            const int height = rect.bottom - rect.top;
            if (width <= 0 || height <= 0) {
                continue;
            }
            const int x0 = rect.left - output_rect_.left;
            const int y0 = rect.top - output_rect_.top;
            if (x0 < 0 || y0 < 0 || x0 + width > static_cast<int>(frame_desc.Width) ||
                y0 + height > static_cast<int>(frame_desc.Height) ||
                !ensure_staging(width, height)) {
                continue;
            }
            D3D11_BOX box{};
            box.left = static_cast<UINT>(x0);
            box.top = static_cast<UINT>(y0);
            box.front = 0;
            box.right = static_cast<UINT>(x0 + width);
            box.bottom = static_cast<UINT>(y0 + height);
            box.back = 1;
            context_->CopySubresourceRegion(staging_.Get(), 0, 0, 0, 0, frame.Get(), 0, &box);
            D3D11_MAPPED_SUBRESOURCE mapped{};
            if (SUCCEEDED(context_->Map(staging_.Get(), 0, D3D11_MAP_READ, 0, &mapped))) {
                ScreenCapture& out = outs[index];
                const std::size_t row_bytes = static_cast<std::size_t>(width) * 4;
                out.width = width;
                out.height = height;
                out.bgra.resize(row_bytes * static_cast<std::size_t>(height));
                const auto* source = static_cast<const std::uint8_t*>(mapped.pData);
                for (int row = 0; row < height; ++row) {
                    std::uint8_t* dest =
                        out.bgra.data() + static_cast<std::size_t>(row) * row_bytes;
                    std::memcpy(dest, source + static_cast<std::size_t>(row) * mapped.RowPitch,
                                row_bytes);
                    for (std::size_t i = 3; i < row_bytes; i += 4) {
                        dest[i] = 255;
                    }
                }
                context_->Unmap(staging_.Get(), 0);
            }
        }
    }
    duplication_->ReleaseFrame();
    return true;
}

bool DesktopCapture::capture_rect(const RECT& rect, ScreenCapture& out) {
    const std::vector<RECT> rects{rect};
    std::vector<ScreenCapture> outs;
    if (!capture_rects(rects, outs) || outs.empty() || !outs[0].valid()) {
        return false;
    }
    out = std::move(outs[0]);
    return true;
}

} // namespace island::platform
