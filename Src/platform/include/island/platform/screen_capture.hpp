#pragma once

#include <d3d11.h>
#include <dxgi1_2.h>
#include <windows.h>
#include <wrl/client.h>

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <mutex>
#include <string>
#include <thread>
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
/// One instance can own one output at a time. Use DesktopCaptureWorker so capture and readback
/// never run on the UI thread.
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

/// One finished desktop frame set captured for a list of rects. All frames in a batch come from
/// the same desktop frame and are complete before the batch is published to the UI thread.
struct DesktopCaptureBatch {
    std::uint64_t batch = 0;
    std::vector<RECT> rects;
    std::vector<ScreenCapture> frames;
};

/// Runs Desktop Duplication on its own thread with its own D3D11 device, so capture and readback
/// never run on the UI thread. The UI thread sets the rects, asks for a grab and takes the newest
/// finished batch; each batch holds one complete desktop frame, so a painted frame always reads a
/// complete backdrop (D-050). When the desktop is static, a prime request is answered with a GDI
/// snapshot taken on the capture thread.
class DesktopCaptureWorker {
public:
    DesktopCaptureWorker() = default;
    ~DesktopCaptureWorker();
    DesktopCaptureWorker(const DesktopCaptureWorker&) = delete;
    DesktopCaptureWorker& operator=(const DesktopCaptureWorker&) = delete;

    /// Start the capture thread. The thread creates its own D3D11 device on the adapter of
    /// render_device and duplicates the output of monitor. Blocks until the thread is ready.
    bool start(ID3D11Device* render_device, HMONITOR monitor, std::string& error);
    /// Stop the capture thread (joins it) and release the duplication.
    void stop();
    /// True while the capture thread holds a live duplication.
    bool active() const {
        return active_.load();
    }

    /// Replace the rects to capture from one desktop frame. Thread-safe; cheap when unchanged.
    /// Frames captured for older rects are dropped.
    void set_rects(const std::vector<RECT>& rects);
    /// Ask the capture thread to grab a desktop frame now (non-blocking).
    void request();
    /// Take the newest finished batch that was not taken before (non-blocking).
    bool take_latest(DesktopCaptureBatch& out);
    /// Capture rects on the capture thread and wait for the result. Used to prime a new window:
    /// the capture thread takes the next duplicated frame, or a GDI snapshot when the desktop is
    /// static. The UI thread only waits for the result. Returns false when capture is inactive or
    /// no result arrives within timeout_ms.
    bool capture_sync(const std::vector<RECT>& rects, std::vector<ScreenCapture>& out,
                      int timeout_ms);

private:
    void run(Microsoft::WRL::ComPtr<IDXGIAdapter> adapter, HMONITOR monitor);

    std::thread thread_;
    mutable std::mutex mutex_;
    std::condition_variable cv_;
    bool stop_requested_ = false;
    bool request_pending_ = false;
    bool init_done_ = false;
    bool init_ok_ = false;
    std::string init_error_;
    std::vector<RECT> rects_;
    bool sync_pending_ = false;
    std::uint64_t sync_request_ = 0;
    std::uint64_t sync_result_ = 0;
    bool sync_ok_ = false;
    std::vector<RECT> sync_rects_;
    std::vector<ScreenCapture> sync_out_;
    DesktopCaptureBatch pending_;
    std::uint64_t batch_counter_ = 0;
    std::uint64_t taken_batch_ = 0;
    std::atomic<bool> active_{false};

    // Only the capture thread touches capture_ while the thread runs.
    DesktopCapture capture_;
};

} // namespace island::platform
