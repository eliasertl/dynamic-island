#pragma once

#include "island/platform/gfx.hpp"
#include "island/ui/frame_scheduler.hpp"
#include "island/ui/renderer.hpp"

#include <windows.h>

#include <functional>
#include <memory>
#include <string>

namespace island::ui {

/// Top-level transparent composition window. Renders on demand and only runs the frame timer
/// while a visible animation is active.
class Window {
public:
    struct Callbacks {
        std::function<void()> prepare;
        std::function<void(Renderer&, float dpi)> paint;
        std::function<void(UINT vk)> key_down;
        std::function<void(wchar_t ch)> character;
        std::function<void(float x, float y)> mouse_down;  // DIPs
        std::function<void(float x, float y)> mouse_move;  // DIPs, also without a button
        std::function<void()> mouse_leave;                 // pointer left the window
        std::function<void(float x, float y)> mouse_up;    // DIPs
        std::function<void(float x, float y)> right_click; // DIPs
        std::function<void(float delta, float x, float y)> mouse_wheel; // wheel notches, DIPs
        std::function<void()> focus_lost;
        /// Called on WM_CLOSE instead of destroying the window (Settings hides on close).
        std::function<void()> close_requested;
        std::function<void()> tick;
        std::function<void(UINT message, WPARAM wparam, LPARAM lparam)> message;
    };

    Window() = default;
    /// resizable adds a sizing border (the Settings window): the client area covers the whole
    /// window and the edges resize it.
    /// native_frame adds a standard Windows title bar and frame, puts the window in the taskbar
    /// and Alt+Tab, and keeps it out of the always-on-top band (the Settings window).
    static std::unique_ptr<Window> create(HINSTANCE instance, const std::wstring& class_name,
                                          const std::wstring& title, platform::GfxDevice& gfx,
                                          std::string& error, bool resizable = false,
                                          bool native_frame = false);
    ~Window();
    Window(const Window&) = delete;
    Window& operator=(const Window&) = delete;

    HWND hwnd() const {
        return hwnd_;
    }
    void set_callbacks(Callbacks callbacks) {
        callbacks_ = std::move(callbacks);
    }
    /// Resizable windows only: the top band drags the window, except for the right reserve
    /// (close button). DIPs.
    void set_drag_area(float height_dip, float right_reserve_dip);
    /// Native frame only: dark or light window title bar.
    void set_title_bar_dark(bool dark);
    /// Native frame only: outer window size that gives a client area of client_w x client_h px.
    void window_size_for_client(int client_w, int client_h, int& out_w, int& out_h) const;
    void configure_surface(int width_px, int height_px, float dpi);
    void show(int x, int y, int width_px, int height_px);
    void hide();
    void focus();
    void request_redraw();
    void set_animating(bool animating);
    bool animating() const {
        return scheduler_.animating();
    }
    void quit();
    int run_message_loop();
    float dpi() const {
        return dpi_;
    }
    platform::CompositionSurface* surface() {
        return surface_.get();
    }
    Renderer* renderer() {
        return renderer_.get();
    }

private:
    static LRESULT CALLBACK wnd_proc(HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam);
    LRESULT handle_message(UINT message, WPARAM wparam, LPARAM lparam);
    void do_render();

    HINSTANCE instance_ = nullptr;
    HWND hwnd_ = nullptr;
    platform::GfxDevice* gfx_ = nullptr;
    std::unique_ptr<platform::CompositionSurface> surface_;
    std::unique_ptr<Renderer> renderer_;
    FrameScheduler scheduler_;
    Callbacks callbacks_;
    float dpi_ = 96.0f;
    bool resizable_ = false;
    bool native_frame_ = false;
    float drag_height_dip_ = 0.0f;
    float drag_right_reserve_dip_ = 0.0f;
};

} // namespace island::ui
