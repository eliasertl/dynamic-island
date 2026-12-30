#pragma once

#include <d3d11.h>
#include <dxgi1_2.h>
#include <windows.h>
#include <wrl/client.h>

#include <cstdint>
#include <string>
#include <vector>

namespace island::platform {

/// BGRA snapshot of a desktop rectangle, top-down rows.
struct ScreenCapture {
    int width = 0;
    int height = 0;
    std::vector<std::uint8_t> bgra;

    bool valid() const {
        return width > 0 && height > 0 &&
               bgra.size() ==
                   static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * 4;
    }
};

/// Capture a screen rectangle (in physical pixels) with GDI BitBlt.
ScreenCapture capture_screen_rect(const RECT& rect);

/// Copy a capture into a larger canvas, repeating the edge pixels into the added borders.
ScreenCapture expand_screen_capture(const ScreenCapture& source, int left_pad, int top_pad,
                                    int right_pad, int bottom_pad);

/// Hide a window from screen capture (WDA_EXCLUDEFROMCAPTURE) so a live backdrop capture
/// does not include the surface itself.
bool exclude_window_from_capture(HWND hwnd);

/// Live desktop capture for the glass backdrop via DXGI Desktop Duplication.
/// capture_rect runs on the UI thread render path but copies only the small padded surface region,
/// with no full-screen readback, so it follows content that moves behind the surface. One instance
/// can own one output at a time.
class DesktopCapture {
public:
    DesktopCapture() = default;
    ~DesktopCapture();
    DesktopCapture(const DesktopCapture&) = delete;
    DesktopCapture& operator=(const DesktopCapture&) = delete;

    /// Start duplication on the output of the device's adapter that matches monitor.
    bool start(ID3D11Device* device, HMONITOR monitor, std::string& error);
    void stop();
    bool active() const {
        return duplication_ != nullptr;
    }

    /// Copy rects (physical screen pixels) from the next desktop frame with one acquire.
    /// out is resized to rects.size(); entries outside the output stay empty.
    /// Returns false when no new frame arrived since the last call or capture was lost.
    bool capture_rects(const std::vector<RECT>& rects, std::vector<ScreenCapture>& outs);

    /// Copy rect (physical screen pixels) from the next desktop frame.
    /// Returns false when no new frame arrived, the rect is outside the output or capture was lost.
    bool capture_rect(const RECT& rect, ScreenCapture& out);

private:
    bool ensure_staging(int width, int height);

    Microsoft::WRL::ComPtr<ID3D11Device> device_;
    Microsoft::WRL::ComPtr<ID3D11DeviceContext> context_;
    Microsoft::WRL::ComPtr<IDXGIOutputDuplication> duplication_;
    Microsoft::WRL::ComPtr<ID3D11Texture2D> staging_;
    RECT output_rect_{0, 0, 0, 0};
    int staging_width_ = 0;
    int staging_height_ = 0;
};

} // namespace island::platform
