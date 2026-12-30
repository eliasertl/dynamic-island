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
        std::function<void(float x, float y)> mouse_down;               // DIPs
        std::function<void(float x, float y)> mouse_move;               // DIPs
        std::function<void(float x, float y)> mouse_up;                 // DIPs
        std::function<void(float x, float y)> right_click;              // DIPs
        std::function<void(float delta, float x, float y)> mouse_wheel; // wheel notches, DIPs
        std::function<void()> focus_lost;
        std::function<void()> tick;
        std::function<void(UINT message, WPARAM wparam, LPARAM lparam)> message;
    };

    Window() = default;
    static std::unique_ptr<Window> create(HINSTANCE instance, const std::wstring& class_name,
                                          const std::wstring& title, platform::GfxDevice& gfx,
                                          std::string& error);
    ~Window();
    Window(const Window&) = delete;
    Window& operator=(const Window&) = delete;

    HWND hwnd() const {
        return hwnd_;
    }
    void set_callbacks(Callbacks callbacks) {
        callbacks_ = std::move(callbacks);
    }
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
};

} // namespace island::ui
