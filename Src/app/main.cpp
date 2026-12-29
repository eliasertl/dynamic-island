#include "island/core/config.hpp"
#include "island/core/log.hpp"
#include "island/core/paths.hpp"
#include "island/core/theme.hpp"
#include "island/core/version.hpp"
#include "island/platform/autostart.hpp"
#include "island/platform/file_watcher.hpp"
#include "island/platform/gfx.hpp"
#include "island/platform/perf.hpp"
#include "island/platform/screen_capture.hpp"
#include "island/platform/single_instance.hpp"
#include "island/platform/system.hpp"
#include "island/ui/renderer.hpp"
#include "island/ui/shapes.hpp"
#include "island/ui/window.hpp"

#include "perf_overlay.hpp"

#include <shellapi.h>
#include <spdlog/spdlog.h>
#include <windows.h>
#include <timeapi.h>

#include <cmath>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <string_view>

namespace {

constexpr wchar_t kWindowClass[] = L"DynamicIslandTestWindow";
constexpr wchar_t kMutexName[] = L"Local\\DynamicIsland.SingleInstance";
constexpr UINT kMessageReload = WM_APP + 2;
constexpr UINT_PTR kOverlayTimerId = 2;
constexpr UINT_PTR kExitTimerId = 3;
constexpr UINT_PTR kGlassTimerId = 4;
constexpr int kOverlayTimerMs = 500;
constexpr UINT kGlassFastTimerMs = 33;
constexpr UINT kGlassSlowTimerMs = 2000;
// After this long without a new desktop frame the glass refresh check slows to 2 s.
constexpr double kGlassStaticSeconds = 1.0;

// Layout in DIPs (px at 100 %).
constexpr float kPillWidth = 360.0f;
constexpr float kPillHeight = 64.0f;
constexpr float kOverlayTotalHeight = 116.0f;

std::wstring to_wide(std::string_view text) {
    if (text.empty()) {
        return {};
    }
    const int length =
        MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0);
    if (length <= 0) {
        return {};
    }
    std::wstring result(static_cast<std::size_t>(length), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), result.data(),
                        length);
    return result;
}

double now_seconds() {
    static const double frequency = [] {
        LARGE_INTEGER f{};
        QueryPerformanceFrequency(&f);
        return static_cast<double>(f.QuadPart);
    }();
    LARGE_INTEGER counter{};
    QueryPerformanceCounter(&counter);
    return static_cast<double>(counter.QuadPart) / frequency;
}

struct AppOptions {
    bool no_autostart = false;
    bool start_animating = false;
    bool force_overlay = false;
    std::optional<island::core::GlassMode> glass;
    int exit_after_ms = 0;
};

bool parse_options(int argc, wchar_t** argv, AppOptions& options, std::wstring& error) {
    for (int i = 1; i < argc; ++i) {
        const std::wstring_view arg(argv[i]);
        if (arg == L"--no-autostart") {
            options.no_autostart = true;
        } else if (arg == L"--animate") {
            options.start_animating = true;
        } else if (arg == L"--overlay") {
            options.force_overlay = true;
        } else if (arg == L"--glass") {
            if (i + 1 >= argc) {
                error = L"--glass needs off, blur or liquid";
                return false;
            }
            const std::wstring_view value(argv[++i]);
            if (value == L"off") {
                options.glass = island::core::GlassMode::Off;
            } else if (value == L"blur") {
                options.glass = island::core::GlassMode::Blur;
            } else if (value == L"liquid") {
                options.glass = island::core::GlassMode::Liquid;
            } else {
                error = L"unknown glass mode (use off, blur or liquid)";
                return false;
            }
        } else if (arg == L"--exit-after-ms") {
            if (i + 1 >= argc) {
                error = L"--exit-after-ms needs a number";
                return false;
            }
            options.exit_after_ms = _wtoi(argv[++i]);
            if (options.exit_after_ms < 0) {
                options.exit_after_ms = 0;
            }
        } else {
            error = L"unknown argument";
            return false;
        }
    }
    return true;
}

bool load_active_theme(const island::core::Paths& paths, const std::string& name,
                       island::core::Theme& out, std::string& error) {
    const std::filesystem::path user_file = paths.themes_dir / (name + ".json");
    std::error_code ec;
    if (std::filesystem::exists(user_file, ec)) {
        return island::core::load_theme_file(user_file, out, error);
    }
    const std::filesystem::path asset_file = paths.assets_dir / "themes" / (name + ".json");
    if (std::filesystem::exists(asset_file, ec)) {
        return island::core::load_theme_file(asset_file, out, error);
    }
    if (name == "default") {
        out = island::core::default_theme();
        return true;
    }
    error = "theme '" + name + "' not found";
    return false;
}

class App {
public:
    ~App();
    int run(HINSTANCE instance, const AppOptions& options);

private:
    void refresh_presentation();
    void apply_capture_exclusion();
    void set_glass_timer_interval(UINT interval_ms);
    void update_glass_timer(bool restart_fast = false);
    void on_glass_tick();
    bool update_backdrop();
    int glass_pad_px(const island::core::Theme& theme) const;
    void on_key(UINT vk);
    void on_message(UINT message, WPARAM wparam, LPARAM lparam);
    void reload_from_disk();
    void apply_overlay_state();
    void update_geometry();
    void set_animating(bool animating);
    void render(island::ui::Renderer& renderer, float dpi);
    void save_settings();

    HINSTANCE instance_ = nullptr;
    AppOptions options_;
    island::core::Paths paths_;
    island::core::Settings settings_;
    island::core::Theme theme_ = island::core::default_theme();
    island::core::Theme effective_theme_ = island::core::default_theme();
    bool dark_variant_ = false;
    bool animations_on_ = true;
    bool capture_excluded_ = false;
    bool backdrop_primed_ = false;
    bool backdrop_fresh_ = false;
    bool timer_resolution_active_ = false;
    int glass_timer_ms_ = 0;
    double last_glass_frame_seconds_ = 0.0;
    island::platform::DesktopCapture desktop_capture_;

    island::platform::SingleInstance single_instance_;
    island::platform::DirectoryWatcher watcher_;
    island::platform::ResourceSampler sampler_;
    bool sampler_running_ = false;

    std::unique_ptr<island::platform::GfxDevice> gfx_;
    std::unique_ptr<island::ui::Window> window_;
    HWND hwnd_ = nullptr;

    float dpi_ = 96.0f;
    int window_x_ = 0;
    int window_y_ = 0;
    int window_width_px_ = 0;
    int pill_height_px_ = 0;
    int max_height_px_ = 0;

    double animation_start_seconds_ = 0.0;

    island::app::PerfOverlay overlay_;
    bool overlay_active_ = false;
};

App::~App() {
    if (timer_resolution_active_) {
        timeEndPeriod(1);
        timer_resolution_active_ = false;
    }
}

int App::run(HINSTANCE instance, const AppOptions& options) {
    instance_ = instance;
    options_ = options;
    paths_ = island::core::Paths::resolve();
    island::core::init_logging(paths_.log_dir);
    spdlog::info("dynamic-island {} starting", island::core::version());

    if (!single_instance_.acquire(kMutexName)) {
        spdlog::info("another instance is running; focusing it");
        island::platform::SingleInstance::focus_existing(kWindowClass, 1500);
        island::core::shutdown_logging();
        return 0;
    }

    std::string error;
    island::core::ensure_directory(paths_.data_dir, error);
    island::core::ensure_directory(paths_.themes_dir, error);

    // Seed the default theme so the user can edit it and hot reload works.
    const std::filesystem::path default_user_theme = paths_.themes_dir / "default.json";
    const std::filesystem::path default_asset_theme = paths_.assets_dir / "themes" / "default.json";
    std::error_code ec;
    if (!std::filesystem::exists(default_user_theme, ec) &&
        std::filesystem::exists(default_asset_theme, ec)) {
        std::filesystem::copy_file(default_asset_theme, default_user_theme,
                                   std::filesystem::copy_options::skip_existing, ec);
        if (ec) {
            spdlog::warn("could not seed default theme: {}", ec.message());
        }
    }

    if (std::filesystem::exists(paths_.settings_file, ec)) {
        if (!island::core::load_settings(paths_.settings_file, settings_, error)) {
            spdlog::error("settings load failed, using defaults: {}", error);
            settings_ = island::core::Settings{};
        }
    } else {
        spdlog::info("no settings file, writing defaults");
        save_settings();
    }

    if (options_.glass) {
        settings_.glass_mode = *options_.glass;
    }
    if (options_.force_overlay) {
        settings_.performance_overlay = true;
    }

    if (!load_active_theme(paths_, settings_.theme, theme_, error)) {
        spdlog::error("theme load failed, using default theme: {}", error);
        theme_ = island::core::default_theme();
    }
    refresh_presentation();

    if (!options_.no_autostart) {
        std::string autostart_error;
        if (island::platform::set_autostart(settings_.autostart, autostart_error)) {
            spdlog::info("autostart {}",
                         settings_.autostart ? "registered" : "not enabled in settings");
        } else {
            spdlog::error("autostart update failed: {}", autostart_error);
        }
    }

    gfx_ = island::platform::GfxDevice::create(error);
    if (gfx_ == nullptr) {
        spdlog::critical("graphics device failed: {}", error);
        island::core::shutdown_logging();
        return 1;
    }

    const std::wstring title = L"dynamic-island " + to_wide(island::core::version());
    window_ = island::ui::Window::create(instance_, kWindowClass, title, *gfx_, error);
    if (window_ == nullptr) {
        spdlog::critical("window creation failed: {}", error);
        island::core::shutdown_logging();
        return 1;
    }
    hwnd_ = window_->hwnd();

    const UINT dpi = GetDpiForWindow(hwnd_);
    dpi_ = dpi > 0 ? static_cast<float>(dpi) : 96.0f;
    update_geometry();

    window_->renderer()->set_font_family(to_wide(theme_.typography.family));
    apply_capture_exclusion();

    island::ui::Window::Callbacks callbacks;
    callbacks.prepare = [this] {
        if (backdrop_fresh_) {
            backdrop_fresh_ = false;
            return;
        }
        update_backdrop();
    };
    callbacks.paint = [this](island::ui::Renderer& renderer, float dpi) { render(renderer, dpi); };
    callbacks.key_down = [this](UINT vk) { on_key(vk); };
    callbacks.message = [this](UINT message, WPARAM wparam, LPARAM lparam) {
        on_message(message, wparam, lparam);
    };
    window_->set_callbacks(std::move(callbacks));

    const int initial_height = settings_.performance_overlay ? max_height_px_ : pill_height_px_;
    window_->configure_surface(window_width_px_, initial_height, dpi_);
    window_->show(window_x_, window_y_, window_width_px_, initial_height);
    window_->focus();

    if (settings_.performance_overlay) {
        apply_overlay_state();
    }
    if (options_.start_animating) {
        set_animating(true);
    }
    if (options_.exit_after_ms > 0) {
        SetTimer(hwnd_, kExitTimerId, static_cast<UINT>(options_.exit_after_ms), nullptr);
    }

    watcher_.start(paths_.data_dir, [this](const std::filesystem::path& changed) {
        const std::wstring name = changed.filename().wstring();
        if (name.size() < 5 || name.compare(name.size() - 5, 5, L".json") != 0) {
            return;
        }
        if (hwnd_ != nullptr) {
            PostMessageW(hwnd_, kMessageReload, 0, 0);
        }
    });

    spdlog::info("window shown ({}, {}) {}x{} at {:.0f} dpi, glass mode {}", window_x_, window_y_,
                 window_width_px_, initial_height, dpi_,
                 island::core::to_string(settings_.glass_mode));

    const int result = window_->run_message_loop();

    watcher_.stop();
    if (sampler_running_) {
        sampler_.stop();
        sampler_running_ = false;
    }
    window_.reset();
    hwnd_ = nullptr;
    gfx_.reset();
    spdlog::info("dynamic-island exiting");
    island::core::shutdown_logging();
    return result;
}

void App::refresh_presentation() {
    dark_variant_ = island::platform::is_dark_app_theme();
    animations_on_ = island::platform::animations_enabled();
    effective_theme_ = theme_;
    if (island::platform::high_contrast_enabled()) {
        auto system_color = [](int index) {
            const COLORREF color = GetSysColor(index);
            return island::core::Color{static_cast<float>(GetRValue(color)) / 255.0f,
                                       static_cast<float>(GetGValue(color)) / 255.0f,
                                       static_cast<float>(GetBValue(color)) / 255.0f, 1.0f};
        };
        island::core::ColorSet colors;
        colors.surface = system_color(COLOR_WINDOW);
        colors.surface_raised = system_color(COLOR_WINDOW);
        colors.text = system_color(COLOR_WINDOWTEXT);
        colors.text_muted = system_color(COLOR_GRAYTEXT);
        colors.accent = system_color(COLOR_HIGHLIGHT);
        colors.danger = system_color(COLOR_HIGHLIGHT);
        colors.on_tint = system_color(COLOR_HIGHLIGHTTEXT);
        colors.separator = system_color(COLOR_BTNFACE);
        effective_theme_.dark_colors = colors;
        effective_theme_.light_colors = colors;
    }
    if (window_ && window_->renderer()) {
        window_->renderer()->invalidate_text_cache();
    }
}

void App::apply_capture_exclusion() {
    if (hwnd_ == nullptr || gfx_ == nullptr) {
        return;
    }
    if (settings_.glass_mode == island::core::GlassMode::Off) {
        if (capture_excluded_ || desktop_capture_.active()) {
            SetWindowDisplayAffinity(hwnd_, WDA_NONE);
            desktop_capture_.stop();
            capture_excluded_ = false;
            backdrop_primed_ = false;
            backdrop_fresh_ = false;
            spdlog::info("window capture exclusion off");
        }
        update_glass_timer();
        return;
    }
    bool started = false;
    if (!capture_excluded_) {
        capture_excluded_ = island::platform::exclude_window_from_capture(hwnd_);
        if (!capture_excluded_) {
            desktop_capture_.stop();
            backdrop_primed_ = false;
            update_glass_timer();
            spdlog::warn("window capture exclusion failed; blur and liquid use a flat tint");
            return;
        }
        spdlog::info("window excluded from capture for live glass backdrop");
    }
    if (!desktop_capture_.active()) {
        std::string capture_error;
        if (desktop_capture_.start(gfx_->d3d_device(),
                                   MonitorFromWindow(hwnd_, MONITOR_DEFAULTTONEAREST),
                                   capture_error)) {
            backdrop_primed_ = false;
            started = true;
            spdlog::info("live glass backdrop capture active");
        } else {
            // Keep the window visible to screenshots while only a flat tint is shown.
            SetWindowDisplayAffinity(hwnd_, WDA_NONE);
            capture_excluded_ = false;
            backdrop_primed_ = false;
            spdlog::warn("live glass backdrop unavailable ({}); blur and liquid use a flat tint",
                         capture_error);
        }
    }
    update_glass_timer(started);
}

void App::set_glass_timer_interval(UINT interval_ms) {
    if (hwnd_ == nullptr || glass_timer_ms_ == static_cast<int>(interval_ms)) {
        return;
    }
    const bool need_resolution = interval_ms < 1000;
    if (need_resolution && !timer_resolution_active_) {
        // 1 ms timer resolution keeps the 33 ms glass check at 30 FPS or more.
        timeBeginPeriod(1);
        timer_resolution_active_ = true;
    } else if (!need_resolution && timer_resolution_active_) {
        timeEndPeriod(1);
        timer_resolution_active_ = false;
    }
    SetTimer(hwnd_, kGlassTimerId, interval_ms, nullptr);
    glass_timer_ms_ = static_cast<int>(interval_ms);
}

void App::update_glass_timer(bool restart_fast) {
    if (hwnd_ == nullptr) {
        return;
    }
    if (settings_.glass_mode == island::core::GlassMode::Off) {
        if (glass_timer_ms_ != 0) {
            KillTimer(hwnd_, kGlassTimerId);
            glass_timer_ms_ = 0;
        }
        if (timer_resolution_active_) {
            timeEndPeriod(1);
            timer_resolution_active_ = false;
        }
        return;
    }
    if (restart_fast) {
        last_glass_frame_seconds_ = now_seconds();
        if (glass_timer_ms_ != 0) {
            set_glass_timer_interval(kGlassFastTimerMs);
        }
    }
    if (glass_timer_ms_ == 0) {
        last_glass_frame_seconds_ = now_seconds();
        set_glass_timer_interval(desktop_capture_.active() ? kGlassFastTimerMs
                                                           : kGlassSlowTimerMs);
    }
}

int App::glass_pad_px(const island::core::Theme& theme) const {
    int pad = static_cast<int>(std::ceil(theme.glass.blur_radius * 1.5f * dpi_ / 96.0f));
    if (settings_.glass_mode == island::core::GlassMode::Liquid) {
        // The lens samples outside the shape, so it needs a ring even when the blur is small.
        const float max_radius = std::max(theme.radius.island, theme.radius.card);
        pad = std::max(pad,
                       island::ui::liquid_glass_pad_px(max_radius, theme.glass.refraction, dpi_));
    }
    return pad;
}

void App::on_glass_tick() {
    if (window_ == nullptr || hwnd_ == nullptr) {
        return;
    }
    if (settings_.glass_mode == island::core::GlassMode::Off) {
        return;
    }
    if (!desktop_capture_.active()) {
        // Capture was lost (lock screen, display change, driver reset): try again on the slow tick.
        apply_capture_exclusion();
        if (!desktop_capture_.active()) {
            set_glass_timer_interval(kGlassSlowTimerMs);
            return;
        }
    }
    // While the island animates, the frame timer already updates the backdrop every frame.
    if (!window_->animating()) {
        if (update_backdrop()) {
            backdrop_fresh_ = true;
            window_->request_redraw();
        }
    }
    const double now = now_seconds();
    const bool desktop_static = now - last_glass_frame_seconds_ > kGlassStaticSeconds;
    set_glass_timer_interval(desktop_static ? kGlassSlowTimerMs : kGlassFastTimerMs);
}

bool App::update_backdrop() {
    if (window_ == nullptr || window_->renderer() == nullptr || window_->surface() == nullptr) {
        return false;
    }
    if (settings_.glass_mode == island::core::GlassMode::Off) {
        return false;
    }
    if (!capture_excluded_ || !desktop_capture_.active()) {
        window_->renderer()->clear_backdrop();
        return false;
    }
    const island::platform::CompositionSurface* surface = window_->surface();
    const RECT rect{window_x_, window_y_, window_x_ + surface->width_px(),
                    window_y_ + surface->height_px()};
    // Pad the capture so the blur has real pixels beyond every surface edge. Without it the Gaussian
    // kernel is cut off at the edges and the blur looks weaker there.
    const int pad = glass_pad_px(effective_theme_);
    const RECT padded{rect.left - pad, rect.top - pad, rect.right + pad, rect.bottom + pad};
    RECT capture_rect = padded;
    MONITORINFO monitor{};
    monitor.cbSize = sizeof(monitor);
    if (GetMonitorInfoW(MonitorFromWindow(hwnd_, MONITOR_DEFAULTTONEAREST), &monitor)) {
        capture_rect.left = std::max(padded.left, monitor.rcMonitor.left);
        capture_rect.top = std::max(padded.top, monitor.rcMonitor.top);
        capture_rect.right = std::min(padded.right, monitor.rcMonitor.right);
        capture_rect.bottom = std::min(padded.bottom, monitor.rcMonitor.bottom);
    }
    if (capture_rect.right <= capture_rect.left || capture_rect.bottom <= capture_rect.top) {
        window_->renderer()->clear_backdrop();
        return false;
    }
    auto expand = [&](const island::platform::ScreenCapture& raw) {
        return island::platform::expand_screen_capture(raw, capture_rect.left - padded.left,
                                                       capture_rect.top - padded.top,
                                                       padded.right - capture_rect.right,
                                                       padded.bottom - capture_rect.bottom);
    };
    island::platform::ScreenCapture frame;
    if (desktop_capture_.capture_rect(capture_rect, frame) && frame.valid()) {
        last_glass_frame_seconds_ = now_seconds();
        const island::platform::ScreenCapture padded_frame = expand(frame);
        if (padded_frame.valid() && window_->renderer()->set_backdrop(padded_frame, dpi_, pad)) {
            backdrop_primed_ = true;
            return true;
        }
        return false;
    }
    if (!desktop_capture_.active()) {
        window_->renderer()->clear_backdrop();
        return false;
    }
    // No new desktop frame yet (static desktop): take one GDI snapshot to prime the backdrop.
    if (!backdrop_primed_) {
        const island::platform::ScreenCapture snapshot =
            island::platform::capture_screen_rect(capture_rect);
        const island::platform::ScreenCapture padded_snapshot = expand(snapshot);
        if (padded_snapshot.valid() &&
            window_->renderer()->set_backdrop(padded_snapshot, dpi_, pad)) {
            last_glass_frame_seconds_ = now_seconds();
            backdrop_primed_ = true;
            return true;
        }
    }
    return false;
}

void App::update_geometry() {
    const float scale = dpi_ / 96.0f;
    window_width_px_ = static_cast<int>(std::lround(kPillWidth * scale));
    pill_height_px_ = static_cast<int>(std::lround(kPillHeight * scale));
    max_height_px_ = static_cast<int>(std::lround(kOverlayTotalHeight * scale));

    MONITORINFO monitor{};
    monitor.cbSize = sizeof(monitor);
    if (GetMonitorInfoW(MonitorFromPoint(POINT{0, 0}, MONITOR_DEFAULTTOPRIMARY), &monitor)) {
        const RECT& work = monitor.rcMonitor;
        window_x_ = work.left + (work.right - work.left - window_width_px_) / 2;
        window_y_ = work.top + static_cast<int>(std::lround(8.0f * scale));
    } else {
        window_x_ = (GetSystemMetrics(SM_CXSCREEN) - window_width_px_) / 2;
        window_y_ = 8;
    }
}

void App::save_settings() {
    std::string error;
    if (!island::core::save_settings(paths_.settings_file, settings_, error)) {
        spdlog::error("settings save failed: {}", error);
    }
}

void App::apply_overlay_state() {
    const bool show = settings_.performance_overlay;
    if (window_ != nullptr && hwnd_ != nullptr) {
        const int height = show ? max_height_px_ : pill_height_px_;
        if (window_->surface() != nullptr && window_->surface()->height_px() != height) {
            backdrop_primed_ = false;
            backdrop_fresh_ = false;
        }
        SetWindowPos(hwnd_, nullptr, window_x_, window_y_, window_width_px_, height,
                     SWP_NOZORDER | SWP_NOACTIVATE);
        window_->configure_surface(window_width_px_, height, dpi_);
    }
    if (show) {
        if (!overlay_active_) {
            overlay_.reset();
            overlay_active_ = true;
        }
        if (!sampler_running_) {
            sampler_.start();
            sampler_running_ = true;
        }
        if (hwnd_ != nullptr) {
            SetTimer(hwnd_, kOverlayTimerId, kOverlayTimerMs, nullptr);
        }
    } else {
        if (hwnd_ != nullptr) {
            KillTimer(hwnd_, kOverlayTimerId);
        }
        if (sampler_running_) {
            sampler_.stop();
            sampler_running_ = false;
        }
        if (overlay_active_) {
            overlay_active_ = false;
            overlay_.reset();
        }
    }
    if (window_ != nullptr) {
        window_->request_redraw();
    }
}

void App::set_animating(bool animating) {
    if (window_ == nullptr || window_->animating() == animating) {
        return;
    }
    if (animating && !animations_on_) {
        spdlog::info("animation off: Windows animations are disabled");
        return;
    }
    if (animating) {
        animation_start_seconds_ = now_seconds();
    }
    window_->set_animating(animating);
    if (!animating) {
        overlay_.reset_frames();
    }
}

void App::render(island::ui::Renderer& renderer, float dpi) {
    (void)dpi;
    const double now = now_seconds();
    overlay_.note_frame(now);

    const island::core::ColorSet& colors = effective_theme_.colors(dark_variant_);
    const island::ui::RectF pill{0.0f, 0.0f, kPillWidth, kPillHeight};
    renderer.draw_squircle_glass(pill, effective_theme_.radius.island,
                                 effective_theme_.squircle_exponent, effective_theme_,
                                 dark_variant_, settings_.glass_mode);

    const float padding = effective_theme_.spacing.lg;
    const island::ui::RectF title_rect{padding, 9.0f, 292.0f, 33.0f};
    renderer.draw_text(L"dynamic-island", title_rect, effective_theme_.typography.title_size,
                       effective_theme_.typography.title_weight, colors.text);

    const std::wstring caption = L"v" + to_wide(island::core::version()) + L"  \u00B7  Glass: " +
                                 to_wide(island::core::to_string(settings_.glass_mode)) +
                                 L"  \u00B7  Theme: " + to_wide(theme_.name);
    const island::ui::RectF caption_rect{padding, 32.0f, 296.0f, 53.0f};
    renderer.draw_text(caption, caption_rect, effective_theme_.typography.caption_size,
                       effective_theme_.typography.weight, colors.text_muted);

    // Small accent dot. It moves only while the test animation runs.
    float dot_x = 322.0f;
    if (window_ != nullptr && window_->animating()) {
        const float seconds = static_cast<float>(now - animation_start_seconds_);
        float phase = std::fmod(seconds * 0.6f, 1.0f);
        float triangle = phase < 0.5f ? phase * 2.0f : 2.0f - phase * 2.0f;
        dot_x = 304.0f + triangle * 32.0f;
    }
    renderer.draw_dot(island::ui::PointF{dot_x, 32.0f}, 4.0f, colors.accent);

    if (settings_.performance_overlay) {
        const island::ui::RectF panel{8.0f, 68.0f, 352.0f, 112.0f};
        renderer.draw_squircle_glass(panel, effective_theme_.radius.card,
                                     effective_theme_.squircle_exponent, effective_theme_,
                                     dark_variant_, settings_.glass_mode);
        renderer.draw_text(overlay_.line1(), island::ui::RectF{20.0f, 71.0f, 340.0f, 91.0f},
                           effective_theme_.typography.body_size,
                           effective_theme_.typography.title_weight, colors.text);
        renderer.draw_text(overlay_.line2(), island::ui::RectF{20.0f, 91.0f, 340.0f, 109.0f},
                           effective_theme_.typography.caption_size,
                           effective_theme_.typography.weight, colors.text_muted);
    }
}

void App::on_key(UINT vk) {
    switch (vk) {
    case '1':
    case '2':
    case '3': {
        const island::core::GlassMode mode = vk == '1'   ? island::core::GlassMode::Off
                                             : vk == '2' ? island::core::GlassMode::Blur
                                                         : island::core::GlassMode::Liquid;
        if (settings_.glass_mode != mode) {
            settings_.glass_mode = mode;
            save_settings();
            backdrop_primed_ = false;
            backdrop_fresh_ = false;
            apply_capture_exclusion();
            spdlog::info("glass mode -> {}", island::core::to_string(mode));
            window_->request_redraw();
        }
        break;
    }
    case 'O': {
        settings_.performance_overlay = !settings_.performance_overlay;
        save_settings();
        spdlog::info("performance overlay -> {}", settings_.performance_overlay ? "on" : "off");
        apply_overlay_state();
        break;
    }
    case VK_SPACE: {
        const bool next = !(window_ != nullptr && window_->animating());
        set_animating(next);
        spdlog::info("animation -> {}",
                     (window_ != nullptr && window_->animating()) ? "on" : "off");
        break;
    }
    case VK_ESCAPE:
        window_->quit();
        break;
    default:
        break;
    }
}

void App::on_message(UINT message, WPARAM wparam, LPARAM lparam) {
    (void)lparam;
    if (message == WM_TIMER) {
        if (wparam == kOverlayTimerId) {
            const island::platform::ResourceSample sample = sampler_.sample();
            overlay_.sample_resources(sample, now_seconds());
            spdlog::debug("perf: {:.0f} fps, {:.1f} ms, cpu {:.2f}%, ram {:.0f} MB, gpu {:.2f}%",
                          overlay_.fps(), overlay_.frame_ms(), sample.cpu_percent, sample.ram_mb,
                          sample.gpu_percent);
            if (window_ != nullptr) {
                window_->request_redraw();
            }
        } else if (wparam == kExitTimerId) {
            if (window_ != nullptr) {
                window_->quit();
            }
        } else if (wparam == kGlassTimerId) {
            on_glass_tick();
        }
        return;
    }
    if (message == kMessageReload) {
        reload_from_disk();
        return;
    }
    if (message == WM_SETTINGCHANGE) {
        refresh_presentation();
        if (!animations_on_ && window_ != nullptr && window_->animating()) {
            set_animating(false);
        }
        if (window_ != nullptr) {
            window_->request_redraw();
        }
        return;
    }
    if (message == WM_DPICHANGED) {
        const UINT dpi = HIWORD(wparam);
        if (dpi > 0) {
            dpi_ = static_cast<float>(dpi);
        }
        if (window_ != nullptr && window_->renderer() != nullptr) {
            // The old backdrop has the old DPI. Drop it; the next frame captures at the new DPI.
            window_->renderer()->clear_backdrop();
            window_->renderer()->invalidate_text_cache();
        }
        backdrop_primed_ = false;
        spdlog::info("dpi changed to {:.0f}", dpi_);
        update_geometry();
        desktop_capture_.stop();
        apply_capture_exclusion();
        apply_overlay_state();
        return;
    }
    if (message == WM_DISPLAYCHANGE) {
        update_geometry();
        desktop_capture_.stop();
        backdrop_primed_ = false;
        apply_capture_exclusion();
        if (window_ != nullptr) {
            window_->request_redraw();
        }
    }
}

void App::reload_from_disk() {
    std::string error;
    std::error_code ec;
    const int old_pad = glass_pad_px(effective_theme_);

    if (std::filesystem::exists(paths_.settings_file, ec)) {
        island::core::Settings loaded;
        if (island::core::load_settings(paths_.settings_file, loaded, error)) {
            if (loaded.autostart != settings_.autostart && !options_.no_autostart) {
                std::string autostart_error;
                if (!island::platform::set_autostart(loaded.autostart, autostart_error)) {
                    spdlog::error("autostart update failed: {}", autostart_error);
                }
            }
            settings_ = loaded;
            spdlog::info("settings reloaded");
        } else {
            spdlog::error("settings reload failed, keeping current settings: {}", error);
        }
    }

    island::core::Theme loaded_theme;
    if (load_active_theme(paths_, settings_.theme, loaded_theme, error)) {
        if (!island::core::themes_equal(loaded_theme, theme_)) {
            theme_ = loaded_theme;
            refresh_presentation();
            if (window_ != nullptr && window_->renderer() != nullptr) {
                window_->renderer()->set_font_family(to_wide(theme_.typography.family));
            }
            spdlog::info("theme reloaded: {}", theme_.name);
        }
    } else {
        spdlog::error("theme reload failed, keeping last good theme: {}", error);
    }

    apply_capture_exclusion();
    if (window_ != nullptr && glass_pad_px(effective_theme_) != old_pad) {
        backdrop_primed_ = false;
        backdrop_fresh_ = false;
        if (window_->renderer() != nullptr) {
            window_->renderer()->clear_backdrop();
        }
        window_->request_redraw();
    }
    if (window_ != nullptr) {
        apply_overlay_state();
    }
}

} // namespace

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int) {
    int argc = 0;
    wchar_t** argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    AppOptions options;
    std::wstring error;
    bool parsed = true;
    if (argv != nullptr) {
        parsed = parse_options(argc, argv, options, error);
        LocalFree(argv);
    }
    if (!parsed) {
        MessageBoxW(nullptr, error.c_str(), L"dynamic-island", MB_OK | MB_ICONERROR);
        return 2;
    }
    App app;
    return app.run(instance, options);
}
