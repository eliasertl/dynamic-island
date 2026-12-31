#include "island/ui/window.hpp"

#include <dwmapi.h>
#include <spdlog/spdlog.h>
#include <windowsx.h>

#include <timeapi.h>

#include <algorithm>
#include <cstdlib>

namespace island::ui {
namespace {

constexpr UINT kMessageRender = WM_APP + 1;
constexpr UINT_PTR kFrameTimerId = 1;
constexpr int kFrameTimerMs = 15;

} // namespace

std::unique_ptr<Window> Window::create(HINSTANCE instance, const std::wstring& class_name,
                                       const std::wstring& title, platform::GfxDevice& gfx,
                                       std::string& error, bool resizable, bool native_frame) {
    auto window = std::unique_ptr<Window>(new Window());
    window->instance_ = instance;
    window->gfx_ = &gfx;
    window->resizable_ = resizable;
    window->native_frame_ = native_frame;

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = &Window::wnd_proc;
    wc.hInstance = instance;
    wc.lpszClassName = class_name.c_str();
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    if (RegisterClassExW(&wc) == 0 && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) {
        error = "RegisterClassExW failed";
        return nullptr;
    }

    const DWORD style =
        native_frame ? (WS_OVERLAPPEDWINDOW) : (WS_POPUP | (resizable ? WS_THICKFRAME : 0));
    const DWORD ex_style = native_frame
                               ? (WS_EX_NOREDIRECTIONBITMAP | WS_EX_APPWINDOW)
                               : (WS_EX_NOREDIRECTIONBITMAP | WS_EX_TOOLWINDOW | WS_EX_TOPMOST);
    HWND hwnd = CreateWindowExW(ex_style, class_name.c_str(), title.c_str(), style, 0, 0, 1, 1,
                                nullptr, nullptr, instance, window.get());
    if (hwnd == nullptr) {
        error = "CreateWindowExW failed";
        return nullptr;
    }
    window->hwnd_ = hwnd;

    UINT dpi = GetDpiForWindow(hwnd);
    window->dpi_ = dpi > 0 ? static_cast<float>(dpi) : 96.0f;
    window->surface_ = platform::CompositionSurface::create(gfx, hwnd, 1, 1, window->dpi_, error);
    if (window->surface_ == nullptr) {
        DestroyWindow(hwnd);
        return nullptr;
    }
    window->renderer_ = std::make_unique<Renderer>(gfx);
    return window;
}

Window::~Window() {
    if (scheduler_.animating()) {
        timeEndPeriod(1);
    }
    if (hwnd_ != nullptr && IsWindow(hwnd_)) {
        DestroyWindow(hwnd_);
    }
    hwnd_ = nullptr;
}

void Window::set_drag_area(float height_dip, float right_reserve_dip) {
    drag_height_dip_ = height_dip;
    drag_right_reserve_dip_ = right_reserve_dip;
}

void Window::set_title_bar_dark(bool dark) {
    if (hwnd_ == nullptr || !native_frame_) {
        return;
    }
    const BOOL value = dark ? TRUE : FALSE;
    // 20 is DWMWA_USE_IMMERSIVE_DARK_MODE on current Windows 11 builds (19 on older ones).
    if (FAILED(DwmSetWindowAttribute(hwnd_, 20, &value, sizeof(value)))) {
        DwmSetWindowAttribute(hwnd_, 19, &value, sizeof(value));
    }
}

void Window::window_size_for_client(int client_w, int client_h, int& out_w, int& out_h) const {
    out_w = client_w;
    out_h = client_h;
    if (hwnd_ == nullptr || !native_frame_) {
        return;
    }
    RECT rect{0, 0, client_w, client_h};
    const DWORD style = static_cast<DWORD>(GetWindowLongPtrW(hwnd_, GWL_STYLE));
    const DWORD ex_style = static_cast<DWORD>(GetWindowLongPtrW(hwnd_, GWL_EXSTYLE));
    AdjustWindowRectExForDpi(&rect, style, FALSE, ex_style, static_cast<UINT>(dpi_));
    out_w = rect.right - rect.left;
    out_h = rect.bottom - rect.top;
}

void Window::configure_surface(int width_px, int height_px, float dpi) {
    if (surface_ == nullptr || width_px <= 0 || height_px <= 0) {
        return;
    }
    if (surface_->width_px() == width_px && surface_->height_px() == height_px &&
        surface_->dpi() == dpi) {
        dpi_ = dpi;
        return;
    }
    dpi_ = dpi;
    std::string error;
    if (!surface_->resize(width_px, height_px, dpi, error)) {
        spdlog::error("surface resize failed: {}", error);
    }
}

void Window::show(int x, int y, int width_px, int height_px) {
    if (hwnd_ == nullptr) {
        return;
    }
    if (native_frame_) {
        SetWindowPos(hwnd_, nullptr, x, y, width_px, height_px,
                     SWP_NOZORDER | SWP_NOACTIVATE | SWP_SHOWWINDOW);
    } else {
        SetWindowPos(hwnd_, HWND_TOPMOST, x, y, width_px, height_px, SWP_SHOWWINDOW);
    }
    request_redraw();
}

void Window::hide() {
    if (hwnd_ != nullptr) {
        ShowWindow(hwnd_, SW_HIDE);
    }
}

void Window::focus() {
    if (hwnd_ == nullptr) {
        return;
    }
    ShowWindow(hwnd_, SW_SHOW);
    // A background process may not take the foreground on its own (for example when the
    // launcher opens from the keyboard hook). Attach to the foreground thread for the switch.
    const HWND foreground = GetForegroundWindow();
    const DWORD foreground_thread =
        foreground != nullptr ? GetWindowThreadProcessId(foreground, nullptr) : 0;
    const DWORD own_thread = GetCurrentThreadId();
    bool attached = false;
    if (foreground_thread != 0 && foreground_thread != own_thread) {
        attached = AttachThreadInput(own_thread, foreground_thread, TRUE) != FALSE;
    }
    BringWindowToTop(hwnd_);
    SetForegroundWindow(hwnd_);
    SetFocus(hwnd_);
    if (attached) {
        AttachThreadInput(own_thread, foreground_thread, FALSE);
    }
}

void Window::request_redraw() {
    if (hwnd_ == nullptr) {
        return;
    }
    scheduler_.invalidate();
    PostMessageW(hwnd_, kMessageRender, 0, 0);
}

void Window::set_animating(bool animating) {
    if (scheduler_.animating() == animating) {
        return;
    }
    scheduler_.set_animating(animating);
    if (hwnd_ == nullptr) {
        return;
    }
    if (animating) {
        // 1 ms timer resolution keeps the 15 ms frame timer at 60 FPS or more.
        timeBeginPeriod(1);
        SetTimer(hwnd_, kFrameTimerId, kFrameTimerMs, nullptr);
    } else {
        KillTimer(hwnd_, kFrameTimerId);
        timeEndPeriod(1);
        request_redraw();
    }
}

void Window::quit() {
    if (hwnd_ != nullptr) {
        PostMessageW(hwnd_, WM_CLOSE, 0, 0);
    }
}

int Window::run_message_loop() {
    MSG msg{};
    BOOL result = FALSE;
    while ((result = GetMessageW(&msg, nullptr, 0, 0)) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    return result == -1 ? 1 : static_cast<int>(msg.wParam);
}

void Window::do_render() {
    if (hwnd_ == nullptr || !IsWindowVisible(hwnd_) || surface_ == nullptr ||
        renderer_ == nullptr) {
        return;
    }
    if (!scheduler_.needs_frame()) {
        return;
    }
    scheduler_.begin_frame();
    if (callbacks_.prepare) {
        callbacks_.prepare();
    }
    if (!renderer_->begin_frame(*surface_)) {
        return;
    }
    if (callbacks_.paint) {
        callbacks_.paint(*renderer_, dpi_);
    }
    renderer_->end_frame(*surface_);
}

LRESULT CALLBACK Window::wnd_proc(HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam) {
    Window* window = nullptr;
    if (message == WM_NCCREATE) {
        const auto* create = reinterpret_cast<const CREATESTRUCTW*>(lparam);
        window = static_cast<Window*>(create->lpCreateParams);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(window));
        if (window != nullptr) {
            window->hwnd_ = hwnd;
        }
    } else {
        window = reinterpret_cast<Window*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    }
    if (window == nullptr) {
        return DefWindowProcW(hwnd, message, wparam, lparam);
    }
    return window->handle_message(message, wparam, lparam);
}

LRESULT Window::handle_message(UINT message, WPARAM wparam, LPARAM lparam) {
    switch (message) {
    case kMessageRender:
        do_render();
        return 0;
    case WM_TIMER:
        if (static_cast<UINT_PTR>(wparam) == kFrameTimerId) {
            if (scheduler_.animating()) {
                if (callbacks_.tick) {
                    callbacks_.tick();
                }
                do_render();
            }
            return 0;
        }
        if (callbacks_.message) {
            callbacks_.message(message, wparam, lparam);
        }
        return 0;
    case WM_NCCALCSIZE:
        if (resizable_ && !native_frame_) {
            return 0; // the client area is the whole window; the edges resize it
        }
        break;
    case WM_NCHITTEST:
        if (resizable_ && !native_frame_) {
            RECT rect{};
            GetWindowRect(hwnd_, &rect);
            const int x = GET_X_LPARAM(lparam);
            const int y = GET_Y_LPARAM(lparam);
            const int border = 6;
            const bool left = x < rect.left + border && x >= rect.left - border;
            const bool right = x < rect.right + border && x >= rect.right - border;
            const bool top = y < rect.top + border && y >= rect.top - border;
            const bool bottom = y < rect.bottom + border && y >= rect.bottom - border;
            if (bottom && right) {
                return HTBOTTOMRIGHT;
            }
            if (bottom && left) {
                return HTBOTTOMLEFT;
            }
            if (top && right) {
                return HTTOPRIGHT;
            }
            if (top && left) {
                return HTTOPLEFT;
            }
            if (left) {
                return HTLEFT;
            }
            if (right) {
                return HTRIGHT;
            }
            if (top) {
                return HTTOP;
            }
            if (bottom) {
                return HTBOTTOM;
            }
            if (drag_height_dip_ > 0.0f) {
                const float scale = dpi_ / 96.0f;
                if (y < rect.top + static_cast<int>(drag_height_dip_ * scale) &&
                    x < rect.right - static_cast<int>(drag_right_reserve_dip_ * scale)) {
                    return HTCAPTION;
                }
            }
            return HTCLIENT;
        }
        break;
    case WM_HOTKEY:
        if (callbacks_.message) {
            callbacks_.message(message, wparam, lparam);
            return 0;
        }
        break;
    case WM_SIZE:
        if (wparam != SIZE_MINIMIZED) {
            configure_surface(LOWORD(lparam), HIWORD(lparam), dpi_);
            if (callbacks_.message) {
                callbacks_.message(message, wparam, lparam);
            }
        }
        return 0;
    case WM_DPICHANGED: {
        const float dpi = static_cast<float>(HIWORD(wparam));
        const auto* suggested = reinterpret_cast<const RECT*>(lparam);
        if (suggested != nullptr) {
            SetWindowPos(hwnd_, nullptr, suggested->left, suggested->top,
                         suggested->right - suggested->left, suggested->bottom - suggested->top,
                         SWP_NOZORDER | SWP_NOACTIVATE);
        }
        if (native_frame_ && hwnd_ != nullptr) {
            RECT client{};
            GetClientRect(hwnd_, &client);
            configure_surface(std::max(1L, client.right - client.left),
                              std::max(1L, client.bottom - client.top), dpi);
        } else {
            configure_surface(
                suggested != nullptr ? suggested->right - suggested->left : surface_->width_px(),
                suggested != nullptr ? suggested->bottom - suggested->top : surface_->height_px(),
                dpi);
        }
        if (callbacks_.message) {
            callbacks_.message(message, wparam, lparam);
        }
        return 0;
    }
    case WM_KEYDOWN:
        if (callbacks_.key_down) {
            callbacks_.key_down(static_cast<UINT>(wparam));
        }
        return 0;
    case WM_CHAR:
        if (callbacks_.character) {
            callbacks_.character(static_cast<wchar_t>(wparam));
        }
        return 0;
    case WM_LBUTTONDOWN: {
        SetFocus(hwnd_);
        SetCapture(hwnd_);
        const float scale = 96.0f / std::max(1.0f, dpi_);
        if (callbacks_.mouse_down) {
            callbacks_.mouse_down(static_cast<float>(GET_X_LPARAM(lparam)) * scale,
                                  static_cast<float>(GET_Y_LPARAM(lparam)) * scale);
        }
        return 0;
    }
    case WM_RBUTTONUP: {
        SetFocus(hwnd_);
        const float scale = 96.0f / std::max(1.0f, dpi_);
        if (callbacks_.right_click) {
            callbacks_.right_click(static_cast<float>(GET_X_LPARAM(lparam)) * scale,
                                   static_cast<float>(GET_Y_LPARAM(lparam)) * scale);
        }
        return 0;
    }
    case WM_MOUSEWHEEL: {
        if (callbacks_.mouse_wheel) {
            POINT point{GET_X_LPARAM(lparam), GET_Y_LPARAM(lparam)};
            ScreenToClient(hwnd_, &point);
            const float scale = 96.0f / std::max(1.0f, dpi_);
            callbacks_.mouse_wheel(static_cast<float>(GET_WHEEL_DELTA_WPARAM(wparam)) / WHEEL_DELTA,
                                   static_cast<float>(point.x) * scale,
                                   static_cast<float>(point.y) * scale);
        }
        return 0;
    }
    case WM_MOUSEMOVE: {
        // Track the leave so hover feedback clears when the pointer exits the window. Hover
        // moves go to the callback even without a pressed button (D-051).
        if (callbacks_.mouse_move != nullptr) {
            TRACKMOUSEEVENT track{};
            track.cbSize = sizeof(track);
            track.dwFlags = TME_LEAVE;
            track.hwndTrack = hwnd_;
            TrackMouseEvent(&track);
            const float scale = 96.0f / std::max(1.0f, dpi_);
            callbacks_.mouse_move(static_cast<float>(GET_X_LPARAM(lparam)) * scale,
                                  static_cast<float>(GET_Y_LPARAM(lparam)) * scale);
        }
        return 0;
    }
    case WM_MOUSELEAVE:
        if (callbacks_.mouse_leave) {
            callbacks_.mouse_leave();
        }
        return 0;
    case WM_LBUTTONUP: {
        ReleaseCapture();
        const float scale = 96.0f / std::max(1.0f, dpi_);
        if (callbacks_.mouse_up) {
            callbacks_.mouse_up(static_cast<float>(GET_X_LPARAM(lparam)) * scale,
                                static_cast<float>(GET_Y_LPARAM(lparam)) * scale);
        }
        return 0;
    }
    case WM_ACTIVATE:
        if (LOWORD(wparam) == WA_INACTIVE && callbacks_.focus_lost) {
            callbacks_.focus_lost();
        }
        return 0;
    case WM_CLOSE:
        if (callbacks_.close_requested) {
            callbacks_.close_requested();
            return 0;
        }
        DestroyWindow(hwnd_);
        return 0;
    case WM_DESTROY:
        hwnd_ = nullptr;
        PostQuitMessage(0);
        return 0;
    default:
        if (callbacks_.message && message >= WM_APP) {
            callbacks_.message(message, wparam, lparam);
            return 0;
        }
        return DefWindowProcW(hwnd_, message, wparam, lparam);
    }
    return DefWindowProcW(hwnd_, message, wparam, lparam);
}

} // namespace island::ui
