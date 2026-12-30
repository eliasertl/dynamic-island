#include "island/core/config.hpp"
#include "island/core/layout.hpp"
#include "island/core/log.hpp"
#include "island/core/paths.hpp"
#include "island/core/text.hpp"
#include "island/core/theme.hpp"
#include "island/core/version.hpp"
#include "island/launcher/action_registry.hpp"
#include "island/launcher/history.hpp"
#include "island/launcher/icons.hpp"
#include "island/launcher/key_hook.hpp"
#include "island/launcher/providers.hpp"
#include "island/launcher/search.hpp"
#include "island/launcher/trigger.hpp"
#include "island/platform/autostart.hpp"
#include "island/platform/file_watcher.hpp"
#include "island/platform/gfx.hpp"
#include "island/platform/perf.hpp"
#include "island/platform/screen_capture.hpp"
#include "island/platform/single_instance.hpp"
#include "island/platform/system.hpp"
#include "island/shell/surface.hpp"
#include "island/ui/renderer.hpp"
#include "island/ui/shapes.hpp"
#include "island/ui/window.hpp"

#include "island/components/render_chip.hpp"

#include "battery/battery.hpp"
#include "clock/clock.hpp"
#include "launcher/launcher.hpp"
#include "layout/layout.hpp"
#include "media/media.hpp"
#include "notes/notes.hpp"
#include "sysmon/sysmon.hpp"
#include "timers/timers.hpp"
#include "volume/volume.hpp"
#include "weather/weather.hpp"
#include "worldclock/worldclock.hpp"

#include "perf_overlay.hpp"

#include <objbase.h>
#include <shellapi.h>
#include <spdlog/spdlog.h>
#include <timeapi.h>
#include <windows.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <filesystem>
#include <iterator>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

namespace {

constexpr wchar_t kWindowClass[] = L"DynamicIslandTestWindow";
constexpr wchar_t kMutexName[] = L"Local\\DynamicIsland.SingleInstance";
constexpr UINT kMessageReload = WM_APP + 2;
constexpr UINT kMessageRedraw = WM_APP + 3;
constexpr UINT kMessageLauncherOpen = WM_APP + 7;
constexpr UINT kMessageLauncherFiles = WM_APP + 8;
constexpr UINT kMessageLauncherApps = WM_APP + 9;
constexpr UINT kMessageLauncherIcons = WM_APP + 10;
constexpr UINT_PTR kOverlayTimerId = 2;
constexpr UINT_PTR kExitTimerId = 3;
constexpr UINT_PTR kGlassTimerId = 4;
constexpr UINT_PTR kComponentTimerId = 5;
constexpr int kOverlayTimerMs = 500;
constexpr UINT kGlassFastTimerMs = 33;
constexpr UINT kGlassSlowTimerMs = 2000;
constexpr double kGlassStaticSeconds = 1.0;
constexpr float kOverlayExtraHeight = 52.0f;

std::wstring to_wide(std::string_view text) {
    return island::core::utf8_to_wide(text);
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

island::core::Color with_alpha(island::core::Color color, float alpha) {
    color.a = alpha;
    return color;
}

bool rect_contains(const island::ui::RectF& rect, float x, float y) {
    return x >= rect.left && x <= rect.right && y >= rect.top && y <= rect.bottom;
}

struct AppOptions {
    bool no_autostart = false;
    bool start_animating = false;
    bool force_overlay = false;
    bool show_notification = false;
    bool start_edit = false;
    bool start_launcher = false;
    std::wstring launcher_query;
    std::optional<island::core::GlassMode> glass;
    std::optional<island::core::AppMode> mode;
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
        } else if (arg == L"--notification") {
            options.show_notification = true;
        } else if (arg == L"--edit") {
            options.start_edit = true;
        } else if (arg == L"--launcher") {
            options.start_launcher = true;
        } else if (arg == L"--launcher-query") {
            if (i + 1 >= argc) {
                error = L"--launcher-query needs text";
                return false;
            }
            options.start_launcher = true;
            options.launcher_query = argv[++i];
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
        } else if (arg == L"--mode") {
            if (i + 1 >= argc) {
                error = L"--mode needs island, pill or bar";
                return false;
            }
            const std::wstring_view value(argv[++i]);
            if (value == L"island") {
                options.mode = island::core::AppMode::Island;
            } else if (value == L"pill") {
                options.mode = island::core::AppMode::Pill;
            } else if (value == L"bar") {
                options.mode = island::core::AppMode::Bar;
            } else {
                error = L"unknown mode (use island, pill or bar)";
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

std::filesystem::path layout_file(const island::core::Paths& paths, island::core::AppMode mode) {
    return paths.layouts_dir / (std::string(island::core::to_string(mode)) + ".json");
}

bool is_island_like(island::core::AppMode mode) {
    return mode != island::core::AppMode::Bar;
}

bool surface_equal(const island::shell::SurfaceLayout& a, const island::shell::SurfaceLayout& b) {
    auto rects_differ = [](const island::ui::RectF& x, const island::ui::RectF& y) {
        return std::fabs(x.left - y.left) > 0.01f || std::fabs(x.top - y.top) > 0.01f ||
               std::fabs(x.right - y.right) > 0.01f || std::fabs(x.bottom - y.bottom) > 0.01f;
    };
    return std::fabs(a.width - b.width) <= 0.01f && std::fabs(a.height - b.height) <= 0.01f &&
           !rects_differ(a.main, b.main) && !rects_differ(a.notification, b.notification) &&
           a.show_notification == b.show_notification && a.main_radius == b.main_radius &&
           a.notification_radius == b.notification_radius;
}

class App {
public:
    ~App();
    int run(HINSTANCE instance, const AppOptions& options);

private:
    struct ComponentEntry {
        std::string id;
        std::unique_ptr<island::components::Component> component;
        bool started = false;
        uint64_t due_ms = 0;
    };

    island::core::Layout& layout_for(island::core::AppMode mode) {
        switch (mode) {
        case island::core::AppMode::Island:
            return layout_island_;
        case island::core::AppMode::Pill:
            return layout_pill_;
        case island::core::AppMode::Bar:
        default:
            return layout_bar_;
        }
    }

    void refresh_presentation();
    void apply_capture_exclusion();
    void set_glass_timer_interval(UINT interval_ms);
    void update_glass_timer(bool restart_fast = false);
    void on_glass_tick();
    bool update_backdrop();
    int glass_pad_px(const island::core::Theme& theme) const;
    void on_message(UINT message, WPARAM wparam, LPARAM lparam);
    void on_key(UINT vk);
    void on_char(wchar_t ch);
    void on_mouse_down(float x, float y);
    void on_mouse_move(float x, float y);
    void on_mouse_up(float x, float y);
    void reload_from_disk();
    void apply_overlay_state();
    void render(island::ui::Renderer& renderer, float dpi);
    void save_settings();

    void create_components();
    void sync_components();
    void update_due(ComponentEntry& entry);
    void arm_component_timer();
    void on_component_tick();
    island::components::Component* component(const std::string& id);
    std::vector<std::string> visible_component_ids();

    island::shell::SurfaceInput make_surface_input();
    void refresh_surface(bool allow_animation);
    void update_window_geometry(const island::shell::SurfaceLayout& surface);
    void on_frame();
    float monitor_width_dip() const;

    void set_edit_mode(bool edit);
    void toggle_mode();
    void update_app_bar();
    void remove_app_bar();
    void show_notification(const std::wstring& title, const std::wstring& body, int duration_ms);
    void hide_notification();
    void open_launcher();
    void close_launcher();
    void init_launcher();
    void apply_launcher_trigger();
    void refresh_launcher_entries();
    void start_launcher_file_scan();
    void on_launcher_files_ready(uint64_t generation);
    void start_launcher_app_scan();
    void on_launcher_apps_ready();
    void start_launcher_icon_loader();
    void stop_launcher_icon_loader();
    void request_launcher_icon(const std::wstring& key, const std::wstring& source);
    void on_launcher_icons_ready();
    void update_launcher_matches();
    void run_launcher_row(int row, bool secondary);
    void run_launcher_quick(const island::launcher::QuickAction& action,
                            const std::wstring& entry_id);
    void clear_launcher_history();
    void handle_launcher_click(float x, float y);
    void save_launcher_history();
    void save_layout(island::core::AppMode mode);
    void apply_settings_changes(const island::core::Settings& previous);

    void update_hit_region();
    island::ui::RectF overlay_panel_rect(const island::shell::SurfaceLayout& surface);
    void render_edit_slots(island::ui::Renderer& renderer,
                           const island::shell::SurfaceLayout& surface,
                           const island::components::ViewStyle& style);
    void render_notification(island::ui::Renderer& renderer, const island::ui::RectF& content,
                             const island::components::ViewStyle& style);
    void render_launcher(island::ui::Renderer& renderer, const island::ui::RectF& content,
                         const island::components::ViewStyle& style);
    void render_notes(island::ui::Renderer& renderer, const island::ui::RectF& content,
                      const island::components::ViewStyle& style);
    void open_notes();
    void close_notes();

    struct RowSlot {
        std::string id;
        island::components::Component* component = nullptr;
        island::ui::RectF rect;
    };
    /// One-line row of enabled components, packed to their content width with equal gaps.
    std::vector<RowSlot> row_slots(const island::shell::SurfaceLayout& surface);
    float row_content_width();

    // Card below the line: notification, launcher or notes flyout. closing_card_ keeps the
    // last card's content drawn while its close animation shrinks the card into the line.
    enum class CardKind {
        None,
        Notification,
        Launcher,
        Notes,
    };
    CardKind card_kind() const;
    /// Horizontal center of the widget a flyout card opens under, in line-local DIPs.
    float card_anchor_x(CardKind kind);

    HINSTANCE instance_ = nullptr;
    AppOptions options_;
    island::core::Paths paths_;
    island::core::Settings settings_;
    island::core::Theme theme_ = island::core::default_theme();
    island::core::Theme effective_theme_ = island::core::default_theme();
    island::core::Layout layout_island_;
    island::core::Layout layout_pill_;
    island::core::Layout layout_bar_;
    bool app_bar_registered_ = false;
    bool app_bar_ok_ = true;
    int app_bar_thickness_ = -1;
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
    bool window_shown_ = false;

    float dpi_ = 96.0f;
    int window_x_ = 0;
    int window_y_ = 0;
    int window_width_px_ = 0;
    int window_height_px_ = 0;

    std::shared_ptr<std::atomic<bool>> alive_;
    std::vector<ComponentEntry> components_;
    std::string focused_id_;

    bool edit_mode_ = false;
    bool notification_active_ = false;
    uint64_t notification_until_ms_ = 0;
    std::wstring notification_title_;
    std::wstring notification_body_;

    bool launcher_open_ = false;
    bool notes_open_ = false;
    CardKind closing_card_ = CardKind::None;
    std::wstring launcher_query_;
    std::wstring launcher_scope_ = L"All";
    std::wstring launcher_error_;
    struct LauncherRow {
        bool recent = false;
        std::wstring recent_text;
        std::size_t entry = 0;
    };
    std::vector<LauncherRow> launcher_rows_;
    std::vector<island::launcher::LauncherEntry> launcher_entries_;
    island::launcher::AppProvider launcher_apps_;
    island::launcher::SettingsProvider launcher_settings_;
    island::launcher::ActionRegistry launcher_registry_;
    island::launcher::LauncherHistory launcher_history_;
    std::vector<island::launcher::LauncherEntry> launcher_files_;
    struct LauncherScanState {
        std::mutex mutex;
        std::vector<island::launcher::LauncherEntry> entries;
    };
    std::shared_ptr<LauncherScanState> launcher_scan_state_;
    std::thread launcher_scan_thread_;
    uint64_t launcher_scan_generation_ = 0;
    struct LauncherAppsState {
        std::mutex mutex;
        std::vector<island::launcher::LauncherEntry> entries;
    };
    std::shared_ptr<LauncherAppsState> launcher_apps_state_;
    std::thread launcher_apps_thread_;
    uint64_t launcher_apps_refreshed_ms_ = 0;
    struct LauncherIconState {
        std::mutex mutex;
        std::condition_variable condition;
        std::deque<std::pair<std::wstring, std::wstring>> pending; // icon key, parsing name
        std::vector<std::pair<std::wstring, island::launcher::IconImage>> ready;
        bool stop = false;
    };
    std::shared_ptr<LauncherIconState> launcher_icon_state_;
    std::thread launcher_icon_thread_;
    std::set<std::wstring> launcher_icons_requested_;
    std::map<std::wstring, island::launcher::IconImage> launcher_icons_;
    island::launcher::KeyTriggerHook launcher_hook_;
    int launcher_selected_ = 0;
    struct LauncherRowHit {
        island::ui::RectF rect;
        int row = 0;
    };
    struct LauncherQuickHit {
        island::ui::RectF rect;
        int row = 0;
        std::size_t action = 0;
    };
    std::vector<LauncherRowHit> launcher_row_hits_;
    std::vector<LauncherQuickHit> launcher_quick_hits_;
    island::ui::RectF launcher_clear_rect_{};
    bool launcher_clear_valid_ = false;

    enum class DragMode {
        None,
        Move,
        Resize,
    };
    DragMode drag_mode_ = DragMode::None;
    std::size_t drag_slot_ = 0;
    island::ui::PointF drag_start_{};
    island::core::LayoutSlot drag_initial_;

    island::shell::SurfaceAnimator animator_;
    bool animator_ready_ = false;
    std::vector<RECT> hit_region_rects_;

    island::app::PerfOverlay overlay_;
    bool overlay_active_ = false;
};

App::~App() {
    if (alive_) {
        alive_->store(false);
    }
    launcher_hook_.stop();
    if (launcher_scan_thread_.joinable()) {
        launcher_scan_thread_.join();
    }
    if (launcher_apps_thread_.joinable()) {
        launcher_apps_thread_.join();
    }
    stop_launcher_icon_loader();
    for (ComponentEntry& entry : components_) {
        if (entry.started && entry.component) {
            entry.component->stop();
        }
        entry.started = false;
    }
    if (timer_resolution_active_) {
        timeEndPeriod(1);
        timer_resolution_active_ = false;
    }
}

int App::run(HINSTANCE instance, const AppOptions& options) {
    instance_ = instance;
    options_ = options;
    alive_ = std::make_shared<std::atomic<bool>>(true);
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
    island::core::ensure_directory(paths_.layouts_dir, error);
    island::core::ensure_directory(paths_.notes_dir, error);
    island::core::ensure_directory(paths_.cache_dir, error);

    // Seed the default theme so the user can edit it and hot reload works.
    const std::filesystem::path default_user_theme = paths_.themes_dir / "default.json";
    const std::filesystem::path default_asset_theme = paths_.assets_dir / "themes" / "default.json";
    std::error_code ec;
    const bool seed_theme = !std::filesystem::exists(default_user_theme, ec) ||
                            island::core::theme_needs_upgrade(default_user_theme);
    if (seed_theme && std::filesystem::exists(default_asset_theme, ec)) {
        std::filesystem::copy_file(default_asset_theme, default_user_theme,
                                   std::filesystem::copy_options::overwrite_existing, ec);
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
    if (options_.mode) {
        settings_.mode = *options_.mode;
    }
    if (options_.force_overlay) {
        settings_.performance_overlay = true;
    }

    if (!load_active_theme(paths_, settings_.theme, theme_, error)) {
        spdlog::error("theme load failed, using default theme: {}", error);
        theme_ = island::core::default_theme();
    }
    refresh_presentation();

    // Load or seed the layouts for all modes.
    for (const island::core::AppMode mode :
         {island::core::AppMode::Island, island::core::AppMode::Pill, island::core::AppMode::Bar}) {
        const std::filesystem::path file = layout_file(paths_, mode);
        island::core::Layout& target = layout_for(mode);
        if (std::filesystem::exists(file, ec)) {
            if (!island::core::load_layout_file(file, mode, target, error)) {
                spdlog::warn("layout load failed for {}: {}; writing defaults",
                             island::core::to_string(mode), error);
                target = island::core::default_layout(mode);
                save_layout(mode);
            }
        } else {
            target = island::core::default_layout(mode);
            if (!island::core::save_layout_file(file, target, error)) {
                spdlog::warn("could not seed layout: {}", error);
            }
        }
    }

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
    window_->renderer()->set_font_family(to_wide(theme_.typography.family));

    island::ui::Window::Callbacks callbacks;
    callbacks.prepare = [this] {
        if (backdrop_fresh_) {
            backdrop_fresh_ = false;
            return;
        }
        update_backdrop();
    };
    callbacks.paint = [this](island::ui::Renderer& renderer, float paint_dpi) {
        render(renderer, paint_dpi);
    };
    callbacks.key_down = [this](UINT vk) { on_key(vk); };
    callbacks.character = [this](wchar_t ch) { on_char(ch); };
    callbacks.mouse_down = [this](float x, float y) { on_mouse_down(x, y); };
    callbacks.mouse_move = [this](float x, float y) { on_mouse_move(x, y); };
    callbacks.mouse_up = [this](float x, float y) { on_mouse_up(x, y); };
    callbacks.tick = [this] { on_frame(); };
    callbacks.message = [this](UINT message, WPARAM wparam, LPARAM lparam) {
        on_message(message, wparam, lparam);
    };
    window_->set_callbacks(std::move(callbacks));

    create_components();
    sync_components();
    refresh_surface(false);
    window_->show(window_x_, window_y_, window_width_px_, window_height_px_);
    window_shown_ = true;
    update_app_bar();
    apply_capture_exclusion();
    if (settings_.performance_overlay) {
        apply_overlay_state();
        refresh_surface(false);
    }

    watcher_.start(paths_.data_dir, [this](const std::filesystem::path& changed) {
        const std::wstring name = changed.filename().wstring();
        if (name.size() < 5 || name.compare(name.size() - 5, 5, L".json") != 0) {
            return;
        }
        if (hwnd_ != nullptr && alive_ && alive_->load()) {
            PostMessageW(hwnd_, kMessageReload, 0, 0);
        }
    });

    window_->focus();
    init_launcher();

    if (options_.show_notification) {
        show_notification(L"dynamic-island", L"Sample notification from dynamic-island", 60000);
    }
    if (options_.start_edit) {
        set_edit_mode(true);
    }
    if (options_.start_launcher) {
        open_launcher();
        if (!options_.launcher_query.empty()) {
            launcher_query_ = options_.launcher_query;
            launcher_selected_ = 0;
            update_launcher_matches();
            if (window_ != nullptr) {
                window_->request_redraw();
            }
        }
    }
    if (options_.start_animating) {
        if (auto* timers = component("timers")) {
            timers->activate();
            for (ComponentEntry& entry : components_) {
                if (entry.id == "timers") {
                    update_due(entry);
                }
            }
            refresh_surface(true);
        }
    }
    if (options_.exit_after_ms > 0) {
        SetTimer(hwnd_, kExitTimerId, static_cast<UINT>(options_.exit_after_ms), nullptr);
    }

    spdlog::info("surface shown mode {} glass {} in {}x{} px at {:.0f} dpi",
                 island::core::to_string(settings_.mode),
                 island::core::to_string(settings_.glass_mode), window_width_px_, window_height_px_,
                 dpi_);

    const int result = window_->run_message_loop();

    watcher_.stop();
    if (sampler_running_) {
        sampler_.stop();
        sampler_running_ = false;
    }
    if (alive_) {
        alive_->store(false);
    }
    launcher_hook_.stop();
    if (launcher_scan_thread_.joinable()) {
        launcher_scan_thread_.join();
    }
    if (launcher_apps_thread_.joinable()) {
        launcher_apps_thread_.join();
    }
    stop_launcher_icon_loader();
    for (ComponentEntry& entry : components_) {
        if (entry.started && entry.component) {
            entry.component->stop();
        }
        entry.started = false;
    }
    components_.clear();
    remove_app_bar();
    window_.reset();
    hwnd_ = nullptr;
    gfx_.reset();
    spdlog::info("dynamic-island exiting");
    island::core::shutdown_logging();
    return result;
}

void App::create_components() {
    using namespace island::components;
    components_.clear();
    auto add = [this](std::unique_ptr<Component> instance) {
        ComponentEntry entry;
        entry.id = std::string(instance->id());
        entry.component = std::move(instance);
        components_.push_back(std::move(entry));
    };
    add(std::make_unique<ClockComponent>());
    add(std::make_unique<MediaComponent>());
    add(std::make_unique<SysmonComponent>());
    add(std::make_unique<VolumeComponent>());
    add(std::make_unique<BatteryComponent>());
    add(std::make_unique<NotesComponent>());
    add(std::make_unique<TimersComponent>());
    add(std::make_unique<WorldClockComponent>());
    add(std::make_unique<WeatherComponent>());
    add(std::make_unique<LayoutComponent>());
    add(std::make_unique<LauncherComponent>());
}

void App::sync_components() {
    for (ComponentEntry& entry : components_) {
        const bool enabled = settings_.component_enabled(entry.id);
        if (enabled && !entry.started && entry.component) {
            island::components::ComponentServices services;
            services.data_dir = paths_.data_dir;
            services.cache_dir = paths_.cache_dir;
            services.request_redraw = [alive = alive_, hwnd = hwnd_] {
                if (alive && alive->load() && hwnd != nullptr) {
                    PostMessageW(hwnd, kMessageRedraw, 0, 0);
                }
            };
            entry.component->start(std::move(services));
            entry.started = true;
            update_due(entry);
        } else if (!enabled && entry.started && entry.component) {
            entry.component->stop();
            entry.started = false;
            entry.due_ms = 0;
            if (focused_id_ == entry.id) {
                focused_id_.clear();
            }
        }
    }
    if (notes_open_ && !settings_.component_enabled("notes")) {
        closing_card_ = CardKind::Notes;
        notes_open_ = false;
    }
    if (launcher_open_ && !settings_.component_enabled("launcher")) {
        closing_card_ = CardKind::Launcher;
        launcher_open_ = false;
    }
    arm_component_timer();
}

void App::update_due(ComponentEntry& entry) {
    if (!entry.started || !entry.component) {
        entry.due_ms = 0;
        return;
    }
    const int delay = entry.component->next_tick_ms();
    entry.due_ms = delay > 0 ? GetTickCount64() + static_cast<uint64_t>(delay) : 0;
}

void App::arm_component_timer() {
    if (hwnd_ == nullptr) {
        return;
    }
    const uint64_t now = GetTickCount64();
    uint64_t delay = 0;
    bool has_delay = false;
    auto consider = [&](uint64_t due) {
        if (due == 0) {
            return;
        }
        const uint64_t candidate = due > now ? due - now : 1;
        if (!has_delay || candidate < delay) {
            delay = candidate;
            has_delay = true;
        }
    };
    for (const ComponentEntry& entry : components_) {
        if (entry.started) {
            consider(entry.due_ms);
        }
    }
    if (notification_active_) {
        consider(notification_until_ms_);
    }
    if (has_delay) {
        const UINT interval = static_cast<UINT>(std::clamp<uint64_t>(delay, 1, 3600000));
        SetTimer(hwnd_, kComponentTimerId, interval, nullptr);
    } else {
        KillTimer(hwnd_, kComponentTimerId);
    }
}

void App::on_component_tick() {
    const uint64_t now = GetTickCount64();
    bool changed = false;
    for (ComponentEntry& entry : components_) {
        if (entry.started && entry.due_ms != 0 && now >= entry.due_ms && entry.component) {
            entry.component->tick();
            update_due(entry);
            changed = true;
        }
    }
    if (notification_active_ && now >= notification_until_ms_) {
        notification_active_ = false;
        changed = true;
    }
    if (changed) {
        refresh_surface(true);
    } else {
        arm_component_timer();
    }
}

island::components::Component* App::component(const std::string& id) {
    for (ComponentEntry& entry : components_) {
        if (entry.id == id && entry.started && entry.component) {
            return entry.component.get();
        }
    }
    return nullptr;
}

std::vector<std::string> App::visible_component_ids() {
    std::vector<std::string> ids;
    const island::core::Layout& layout = layout_for(settings_.mode);
    for (const island::core::LayoutSlot& slot : layout.slots) {
        if (settings_.component_enabled(slot.id)) {
            for (const ComponentEntry& entry : components_) {
                if (entry.id == slot.id && entry.started) {
                    ids.push_back(slot.id);
                    break;
                }
            }
        }
    }
    return ids;
}

float App::monitor_width_dip() const {
    MONITORINFO monitor{};
    monitor.cbSize = sizeof(monitor);
    const HMONITOR handle = hwnd_ != nullptr
                                ? MonitorFromWindow(hwnd_, MONITOR_DEFAULTTONEAREST)
                                : MonitorFromPoint(POINT{0, 0}, MONITOR_DEFAULTTOPRIMARY);
    if (GetMonitorInfoW(handle, &monitor)) {
        const float width_px = static_cast<float>(monitor.rcMonitor.right - monitor.rcMonitor.left);
        return width_px * 96.0f / std::max(1.0f, dpi_);
    }
    return 1920.0f;
}

island::shell::SurfaceInput App::make_surface_input() {
    island::shell::SurfaceInput input;
    input.mode = settings_.mode;
    input.notification = notification_active_;
    input.bar_position = settings_.bar_notification_position;
    input.monitor_width = monitor_width_dip();
    const CardKind kind = card_kind();
    input.use_anchor = kind == CardKind::Launcher || kind == CardKind::Notes;
    if (input.use_anchor) {
        input.anchor_x = card_anchor_x(kind);
    }
    if (is_island_like(settings_.mode)) {
        input.content_width = row_content_width();
        if (edit_mode_) {
            // Edit mode draws the layout slot rects, so the pill must fit the whole layout.
            float layout_right = 0.0f;
            for (const island::core::LayoutSlot& slot : layout_for(settings_.mode).slots) {
                layout_right = std::max(layout_right, slot.right());
            }
            input.content_width =
                std::max(input.content_width, layout_right + island::shell::kIslandContentPad);
        }
    }
    input.launcher = launcher_open_;
    input.notes = notes_open_;
    input.island_radius = effective_theme_.radius.island;
    input.card_radius = effective_theme_.radius.card;
    input.panel_radius = effective_theme_.radius.panel;
    return input;
}

void App::refresh_surface(bool allow_animation) {
    if (window_ == nullptr) {
        return;
    }
    const island::shell::SurfaceLayout target =
        island::shell::compute_surface(make_surface_input());
    if (!animator_ready_) {
        animator_.snap(target);
        animator_ready_ = true;
        update_window_geometry(target);
    } else if (!surface_equal(animator_.target(), target)) {
        if (allow_animation && animations_on_) {
            const double duration = std::max(60, effective_theme_.motion.medium_ms) / 1000.0;
            // A card opening from the fully closed state starts collapsed at its own target
            // position. A card replacing another open card keeps the normal transition from the
            // current layout.
            const bool card_opening = target.show_notification &&
                                      !animator_.target().show_notification && !animator_.active();
            const island::shell::SurfaceLayout from =
                card_opening ? island::shell::collapsed_card_start(target) : animator_.current();
            animator_.begin(from, target, now_seconds(), duration);
            window_->set_animating(true);
        } else {
            animator_.snap(target);
            if (window_->animating()) {
                window_->set_animating(false);
            }
            update_window_geometry(animator_.current());
            if (!target.show_notification) {
                closing_card_ = CardKind::None;
            }
        }
    } else {
        update_window_geometry(animator_.current());
    }
    update_hit_region();
    window_->request_redraw();
    arm_component_timer();
}

void App::on_frame() {
    if (!animator_.active()) {
        if (window_ != nullptr && window_->animating()) {
            window_->set_animating(false);
        }
        return;
    }
    const island::shell::SurfaceLayout layout = animator_.sample(now_seconds());
    update_window_geometry(layout);
    update_hit_region();
    if (!animator_.active()) {
        if (window_ != nullptr && window_->animating()) {
            window_->set_animating(false);
        }
        if (!animator_.target().show_notification) {
            closing_card_ = CardKind::None;
            if (window_ != nullptr) {
                window_->request_redraw();
            }
        }
    }
}

void App::update_window_geometry(const island::shell::SurfaceLayout& surface) {
    if (window_ == nullptr) {
        return;
    }
    const float scale = dpi_ / 96.0f;
    const float extra = settings_.performance_overlay ? kOverlayExtraHeight : 0.0f;
    const int width_px = std::max(1, static_cast<int>(std::lround(surface.width * scale)));
    const int height_px =
        std::max(1, static_cast<int>(std::lround((surface.height + extra) * scale)));

    MONITORINFO monitor{};
    monitor.cbSize = sizeof(monitor);
    const HMONITOR handle = hwnd_ != nullptr
                                ? MonitorFromWindow(hwnd_, MONITOR_DEFAULTTONEAREST)
                                : MonitorFromPoint(POINT{0, 0}, MONITOR_DEFAULTTOPRIMARY);
    RECT monitor_rect{};
    if (GetMonitorInfoW(handle, &monitor)) {
        monitor_rect = monitor.rcMonitor;
    } else {
        monitor_rect = RECT{0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN)};
    }
    int x = monitor_rect.left;
    int y = monitor_rect.top;
    if (is_island_like(settings_.mode)) {
        const float monitor_width = static_cast<float>(monitor_rect.right - monitor_rect.left);
        x = monitor_rect.left +
            static_cast<int>(std::lround((monitor_width - surface.main.width() * scale) * 0.5f -
                                         surface.main.left * scale));
        y = monitor_rect.top +
            static_cast<int>(std::lround(island::shell::kIslandTopMargin * scale));
    }
    if (x == window_x_ && y == window_y_ && width_px == window_width_px_ &&
        height_px == window_height_px_ && window_shown_) {
        return;
    }
    const bool size_changed = width_px != window_width_px_ || height_px != window_height_px_;
    spdlog::debug("window geometry {}x{} px at ({}, {})", width_px, height_px, x, y);
    window_x_ = x;
    window_y_ = y;
    window_width_px_ = width_px;
    window_height_px_ = height_px;
    SetWindowPos(hwnd_, nullptr, x, y, width_px, height_px, SWP_NOZORDER | SWP_NOACTIVATE);
    window_->configure_surface(width_px, height_px, dpi_);
    if (size_changed) {
        backdrop_primed_ = false;
        backdrop_fresh_ = false;
    }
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
        set_glass_timer_interval(desktop_capture_.active() ? kGlassFastTimerMs : kGlassSlowTimerMs);
    }
}

int App::glass_pad_px(const island::core::Theme& theme) const {
    int pad = static_cast<int>(std::ceil(theme.glass.blur_radius * 1.5f * dpi_ / 96.0f));
    if (settings_.glass_mode == island::core::GlassMode::Liquid) {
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
        apply_capture_exclusion();
        if (!desktop_capture_.active()) {
            set_glass_timer_interval(kGlassSlowTimerMs);
            return;
        }
    }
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
        return island::platform::expand_screen_capture(
            raw, capture_rect.left - padded.left, capture_rect.top - padded.top,
            padded.right - capture_rect.right, padded.bottom - capture_rect.bottom);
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

void App::save_settings() {
    std::string error;
    if (!island::core::save_settings(paths_.settings_file, settings_, error)) {
        spdlog::error("settings save failed: {}", error);
    }
}

void App::save_layout(island::core::AppMode mode) {
    std::string error;
    if (!island::core::save_layout_file(layout_file(paths_, mode), layout_for(mode), error)) {
        spdlog::error("layout save failed: {}", error);
    } else {
        spdlog::info("layout saved for {}", island::core::to_string(mode));
    }
}

void App::apply_overlay_state() {
    const bool show = settings_.performance_overlay;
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
    refresh_surface(false);
}

void App::set_edit_mode(bool edit) {
    if (edit_mode_ == edit) {
        return;
    }
    edit_mode_ = edit;
    drag_mode_ = DragMode::None;
    if (edit_mode_) {
        notes_open_ = false;
        notification_active_ = false;
        if (launcher_open_) {
            close_launcher();
        }
    }
    refresh_surface(true);
}

void App::toggle_mode() {
    switch (settings_.mode) {
    case island::core::AppMode::Island:
        settings_.mode = island::core::AppMode::Pill;
        break;
    case island::core::AppMode::Pill:
        settings_.mode = island::core::AppMode::Bar;
        break;
    case island::core::AppMode::Bar:
    default:
        settings_.mode = island::core::AppMode::Island;
        break;
    }
    edit_mode_ = false;
    drag_mode_ = DragMode::None;
    notes_open_ = false;
    focused_id_.clear();
    save_settings();
    update_app_bar();
    refresh_surface(false);
    spdlog::info("mode -> {}", island::core::to_string(settings_.mode));
}

void App::remove_app_bar() {
    if (!app_bar_registered_ || hwnd_ == nullptr) {
        app_bar_registered_ = false;
        app_bar_thickness_ = -1;
        return;
    }
    APPBARDATA data{};
    data.cbSize = sizeof(data);
    data.hWnd = hwnd_;
    SHAppBarMessage(ABM_REMOVE, &data);
    app_bar_registered_ = false;
    app_bar_thickness_ = -1;
}

void App::update_app_bar() {
    if (hwnd_ == nullptr) {
        return;
    }
    if (settings_.mode == island::core::AppMode::Pill) {
        // Pill floats over windows and reserves no space.
        remove_app_bar();
        return;
    }
    // Island and bar reserve their strip at the top edge like the taskbar does, so
    // maximized windows stop below the surface. The island keeps the pill height;
    // the bar keeps its full height.
    const float strip_dip = settings_.mode == island::core::AppMode::Bar
                                ? island::shell::kBarHeight
                                : island::shell::kIslandCompactHeight;
    const int thickness_px = std::max(1, static_cast<int>(std::lround(strip_dip * dpi_ / 96.0f)));
    if (!app_bar_registered_) {
        APPBARDATA data{};
        data.cbSize = sizeof(data);
        data.hWnd = hwnd_;
        data.uCallbackMessage = WM_APP + 6;
        if (!SHAppBarMessage(ABM_NEW, &data)) {
            if (app_bar_ok_) {
                spdlog::warn("could not register the top app bar; work area unchanged");
                app_bar_ok_ = false;
            }
            return;
        }
        app_bar_registered_ = true;
        app_bar_thickness_ = -1;
    }
    if (app_bar_thickness_ == thickness_px) {
        return;
    }
    MONITORINFO monitor{};
    monitor.cbSize = sizeof(monitor);
    if (!GetMonitorInfoW(MonitorFromWindow(hwnd_, MONITOR_DEFAULTTONEAREST), &monitor)) {
        return;
    }
    APPBARDATA data{};
    data.cbSize = sizeof(data);
    data.hWnd = hwnd_;
    data.uEdge = ABE_TOP;
    data.rc = monitor.rcMonitor;
    data.rc.bottom = data.rc.top + thickness_px;
    SHAppBarMessage(ABM_QUERYPOS, &data);
    data.rc.bottom = data.rc.top + thickness_px;
    SHAppBarMessage(ABM_SETPOS, &data);
    app_bar_thickness_ = thickness_px;
    spdlog::info("top app bar reserves {} px for mode {}", thickness_px,
                 island::core::to_string(settings_.mode));
}

void App::show_notification(const std::wstring& title, const std::wstring& body, int duration_ms) {
    notification_title_ = title;
    notification_body_ = body;
    notification_active_ = true;
    notes_open_ = false;
    notification_until_ms_ = GetTickCount64() + static_cast<uint64_t>(std::max(1, duration_ms));
    if (edit_mode_) {
        edit_mode_ = false;
    }
    refresh_surface(true);
}

void App::hide_notification() {
    if (!notification_active_) {
        return;
    }
    closing_card_ = CardKind::Notification;
    notification_active_ = false;
    refresh_surface(true);
}

void App::init_launcher() {
    apply_launcher_trigger();
    const std::filesystem::path history_file = paths_.data_dir / "launcher.json";
    std::error_code ec;
    if (std::filesystem::exists(history_file, ec)) {
        std::string error;
        if (!launcher_history_.load(history_file, error)) {
            spdlog::warn("launcher history load failed, starting empty: {}", error);
            launcher_history_ = island::launcher::LauncherHistory{};
        }
    }
    start_launcher_app_scan();
    start_launcher_icon_loader();
    refresh_launcher_entries();
}

void App::apply_launcher_trigger() {
    island::launcher::TriggerCombo combo = island::launcher::default_trigger();
    if (const auto parsed = island::launcher::parse_trigger(to_wide(settings_.launcher_trigger))) {
        combo = *parsed;
    } else {
        spdlog::warn("launcher trigger '{}' is invalid; using Win", settings_.launcher_trigger);
    }
    if (launcher_hook_.running()) {
        launcher_hook_.set_combo(combo);
        return;
    }
    std::string error;
    const HWND hwnd = hwnd_;
    const auto alive = alive_;
    if (!launcher_hook_.start(
            combo,
            [alive, hwnd] {
                if (alive && alive->load() && hwnd != nullptr) {
                    PostMessageW(hwnd, kMessageLauncherOpen, 0, 0);
                }
            },
            error)) {
        spdlog::error("launcher trigger hook failed: {}", error);
    } else {
        spdlog::info("launcher trigger {} active",
                     island::core::wide_to_utf8(island::launcher::format_trigger(combo)));
    }
}

void App::save_launcher_history() {
    std::string error;
    if (!launcher_history_.save(paths_.data_dir / "launcher.json", error)) {
        spdlog::warn("launcher history save failed: {}", error);
    }
}

void App::refresh_launcher_entries() {
    launcher_registry_.clear();
    for (ComponentEntry& component_entry : components_) {
        if (!component_entry.started || !component_entry.component ||
            component_entry.id == "launcher") {
            continue;
        }
        for (const island::components::Action& action : component_entry.component->actions()) {
            const std::wstring title = action.title;
            const std::wstring subtitle =
                action.subtitle.empty() ? to_wide(component_entry.id) : action.subtitle;
            const std::wstring symbol = action.symbol;
            std::function<void()> run = action.run;
            island::launcher::RunFunction wrapped = [run](std::wstring& error) {
                if (!run) {
                    error = L"This action is not available";
                    return false;
                }
                run();
                return true;
            };
            launcher_registry_.register_action(component_entry.id, action.id, title, subtitle,
                                               symbol, std::move(wrapped));
        }
    }
    launcher_entries_.clear();
    std::set<std::wstring> seen;
    auto append = [&](const std::vector<island::launcher::LauncherEntry>& source) {
        for (const island::launcher::LauncherEntry& entry : source) {
            if (launcher_entries_.size() >= 1200) {
                break;
            }
            if (entry.id.empty() || !seen.insert(entry.id).second) {
                continue;
            }
            launcher_entries_.push_back(entry);
        }
    };
    append(launcher_apps_.entries());
    append(launcher_settings_.entries());
    append(launcher_registry_.entries());
    append(launcher_files_);
    update_launcher_matches();
}

void App::start_launcher_app_scan() {
    if (launcher_apps_thread_.joinable()) {
        launcher_apps_thread_.join();
    }
    auto state = std::make_shared<LauncherAppsState>();
    launcher_apps_state_ = state;
    launcher_apps_refreshed_ms_ = GetTickCount64();
    const HWND hwnd = hwnd_;
    const auto alive = alive_;
    launcher_apps_thread_ = std::thread([state, hwnd, alive] {
        island::launcher::AppProvider provider;
        provider.refresh();
        {
            std::lock_guard<std::mutex> lock(state->mutex);
            state->entries = provider.entries();
        }
        if (alive && alive->load() && hwnd != nullptr) {
            PostMessageW(hwnd, kMessageLauncherApps, 0, 0);
        }
    });
}

void App::on_launcher_apps_ready() {
    if (!launcher_apps_state_) {
        return;
    }
    std::vector<island::launcher::LauncherEntry> entries;
    {
        std::lock_guard<std::mutex> lock(launcher_apps_state_->mutex);
        entries = launcher_apps_state_->entries;
    }
    launcher_apps_.set_entries(std::move(entries));
    refresh_launcher_entries();
    if (launcher_open_ && window_ != nullptr) {
        window_->request_redraw();
    }
}

void App::start_launcher_icon_loader() {
    if (launcher_icon_thread_.joinable()) {
        return;
    }
    auto state = std::make_shared<LauncherIconState>();
    launcher_icon_state_ = state;
    const HWND hwnd = hwnd_;
    const auto alive = alive_;
    launcher_icon_thread_ = std::thread([state, hwnd, alive] {
        for (;;) {
            std::pair<std::wstring, std::wstring> job;
            {
                std::unique_lock<std::mutex> lock(state->mutex);
                state->condition.wait(lock, [&] { return state->stop || !state->pending.empty(); });
                if (state->stop) {
                    return;
                }
                job = std::move(state->pending.front());
                state->pending.pop_front();
            }
            island::launcher::IconImage icon;
            if (island::launcher::load_shell_icon(job.second, island::launcher::kLauncherIconSize,
                                                  icon)) {
                {
                    std::lock_guard<std::mutex> lock(state->mutex);
                    state->ready.emplace_back(job.first, std::move(icon));
                }
                if (alive && alive->load() && hwnd != nullptr) {
                    PostMessageW(hwnd, kMessageLauncherIcons, 0, 0);
                }
            }
        }
    });
}

void App::stop_launcher_icon_loader() {
    if (launcher_icon_state_ != nullptr) {
        {
            std::lock_guard<std::mutex> lock(launcher_icon_state_->mutex);
            launcher_icon_state_->stop = true;
        }
        launcher_icon_state_->condition.notify_all();
    }
    if (launcher_icon_thread_.joinable()) {
        launcher_icon_thread_.join();
    }
    launcher_icon_state_.reset();
}

void App::request_launcher_icon(const std::wstring& key, const std::wstring& source) {
    if (key.empty() || source.empty() || launcher_icon_state_ == nullptr ||
        launcher_icons_.find(key) != launcher_icons_.end()) {
        return;
    }
    if (!launcher_icons_requested_.insert(key).second) {
        return;
    }
    {
        std::lock_guard<std::mutex> lock(launcher_icon_state_->mutex);
        launcher_icon_state_->pending.emplace_back(key, source);
    }
    launcher_icon_state_->condition.notify_one();
}

void App::on_launcher_icons_ready() {
    if (launcher_icon_state_ == nullptr) {
        return;
    }
    std::vector<std::pair<std::wstring, island::launcher::IconImage>> ready;
    {
        std::lock_guard<std::mutex> lock(launcher_icon_state_->mutex);
        ready.swap(launcher_icon_state_->ready);
    }
    for (auto& [key, icon] : ready) {
        launcher_icons_.insert_or_assign(key, std::move(icon));
    }
    if (window_ != nullptr) {
        window_->request_redraw();
    }
}

void App::start_launcher_file_scan() {
    if (launcher_scan_thread_.joinable()) {
        launcher_scan_thread_.join();
    }
    auto state = std::make_shared<LauncherScanState>();
    launcher_scan_state_ = state;
    const uint64_t generation = ++launcher_scan_generation_;
    const HWND hwnd = hwnd_;
    const auto alive = alive_;
    launcher_scan_thread_ = std::thread([state, hwnd, alive, generation] {
        std::vector<island::launcher::LauncherEntry> entries =
            island::launcher::scan_recent_files();
        std::vector<island::launcher::LauncherEntry> folder = island::launcher::scan_user_folders();
        entries.insert(entries.end(), std::make_move_iterator(folder.begin()),
                       std::make_move_iterator(folder.end()));
        {
            std::lock_guard<std::mutex> lock(state->mutex);
            state->entries = std::move(entries);
        }
        if (alive && alive->load() && hwnd != nullptr) {
            PostMessageW(hwnd, kMessageLauncherFiles, static_cast<WPARAM>(generation), 0);
        }
    });
}

void App::on_launcher_files_ready(uint64_t generation) {
    if (generation != launcher_scan_generation_ || !launcher_scan_state_ || !launcher_open_) {
        return;
    }
    std::vector<island::launcher::LauncherEntry> entries;
    {
        std::lock_guard<std::mutex> lock(launcher_scan_state_->mutex);
        entries = launcher_scan_state_->entries;
    }
    launcher_files_ = std::move(entries);
    refresh_launcher_entries();
    if (window_ != nullptr) {
        window_->request_redraw();
    }
}

void App::update_launcher_matches() {
    launcher_rows_.clear();
    if (launcher_query_.empty()) {
        launcher_scope_ = L"All";
        for (const std::wstring& recent : launcher_history_.recent_searches) {
            LauncherRow row;
            row.recent = true;
            row.recent_text = recent;
            launcher_rows_.push_back(std::move(row));
        }
    } else {
        const std::vector<std::size_t> matches = island::launcher::rank_entries(
            launcher_entries_, launcher_query_, launcher_history_.usage);
        launcher_scope_ = island::launcher::scope_label(launcher_entries_, matches);
        for (std::size_t i = 0; i < matches.size() && i < 200; ++i) {
            LauncherRow row;
            row.recent = false;
            row.entry = matches[i];
            launcher_rows_.push_back(row);
        }
    }
    for (std::size_t i = 0; i < launcher_rows_.size() && i < 40; ++i) {
        const LauncherRow& row = launcher_rows_[i];
        if (row.recent || row.entry >= launcher_entries_.size()) {
            continue;
        }
        const island::launcher::LauncherEntry& entry = launcher_entries_[row.entry];
        if (!entry.icon_source.empty()) {
            request_launcher_icon(entry.icon_source, entry.icon_source);
        }
    }
    if (launcher_selected_ >= static_cast<int>(launcher_rows_.size())) {
        launcher_selected_ = std::max(0, static_cast<int>(launcher_rows_.size()) - 1);
    }
}

void App::run_launcher_row(int row, bool secondary) {
    if (row < 0 || row >= static_cast<int>(launcher_rows_.size())) {
        return;
    }
    const LauncherRow selected = launcher_rows_[static_cast<std::size_t>(row)];
    if (selected.recent) {
        launcher_query_ = selected.recent_text;
        launcher_error_.clear();
        launcher_selected_ = 0;
        update_launcher_matches();
        if (window_ != nullptr) {
            window_->request_redraw();
        }
        return;
    }
    if (selected.entry >= launcher_entries_.size()) {
        return;
    }
    const island::launcher::LauncherEntry& entry = launcher_entries_[selected.entry];
    const std::wstring title = entry.title;
    const std::wstring entry_id = entry.id;
    const island::launcher::RunFunction run =
        (secondary && entry.secondary) ? entry.secondary : entry.run;
    std::wstring run_error;
    const bool ok = run ? run(run_error) : false;
    if (ok) {
        if (!launcher_query_.empty()) {
            launcher_history_.record_search(launcher_query_);
        }
        launcher_history_.record_used(entry_id);
        save_launcher_history();
        close_launcher();
    } else {
        launcher_error_ = run_error.empty() ? L"Could not run '" + title + L"'" : run_error;
        if (window_ != nullptr) {
            window_->request_redraw();
        }
    }
}

void App::run_launcher_quick(const island::launcher::QuickAction& action,
                             const std::wstring& entry_id) {
    const std::wstring title = action.title;
    std::wstring run_error;
    const bool ok = action.run ? action.run(run_error) : false;
    if (ok) {
        if (!launcher_query_.empty()) {
            launcher_history_.record_search(launcher_query_);
        }
        launcher_history_.record_used(entry_id);
        save_launcher_history();
        close_launcher();
    } else {
        launcher_error_ = run_error.empty() ? L"Could not run '" + title + L"'" : run_error;
        if (window_ != nullptr) {
            window_->request_redraw();
        }
    }
}

void App::clear_launcher_history() {
    launcher_history_.clear();
    save_launcher_history();
    launcher_error_.clear();
    launcher_selected_ = 0;
    update_launcher_matches();
    if (window_ != nullptr) {
        window_->request_redraw();
    }
}

void App::handle_launcher_click(float x, float y) {
    if (launcher_clear_valid_ && rect_contains(launcher_clear_rect_, x, y)) {
        clear_launcher_history();
        return;
    }
    for (const LauncherQuickHit& hit : launcher_quick_hits_) {
        if (!rect_contains(hit.rect, x, y)) {
            continue;
        }
        if (hit.row < 0 || hit.row >= static_cast<int>(launcher_rows_.size())) {
            return;
        }
        const LauncherRow& row = launcher_rows_[static_cast<std::size_t>(hit.row)];
        if (row.recent || row.entry >= launcher_entries_.size()) {
            return;
        }
        const island::launcher::LauncherEntry& entry = launcher_entries_[row.entry];
        if (hit.action < entry.quick_actions.size()) {
            run_launcher_quick(entry.quick_actions[hit.action], entry.id);
        }
        return;
    }
    for (const LauncherRowHit& hit : launcher_row_hits_) {
        if (!rect_contains(hit.rect, x, y)) {
            continue;
        }
        run_launcher_row(hit.row, false);
        return;
    }
}

void App::open_launcher() {
    launcher_open_ = true;
    notes_open_ = false;
    launcher_query_.clear();
    launcher_error_.clear();
    launcher_selected_ = 0;
    notification_active_ = false;
    if (launcher_apps_refreshed_ms_ == 0 ||
        GetTickCount64() - launcher_apps_refreshed_ms_ > 60000) {
        start_launcher_app_scan();
    }
    refresh_launcher_entries();
    start_launcher_file_scan();
    refresh_surface(true);
    if (window_ != nullptr) {
        window_->focus();
    }
}

void App::close_launcher() {
    if (!launcher_open_) {
        return;
    }
    closing_card_ = CardKind::Launcher;
    launcher_open_ = false;
    // Keep the query until the close animation ends so the card shrinks with its content;
    // open_launcher clears it for the next open.
    refresh_surface(true);
}

App::CardKind App::card_kind() const {
    if (launcher_open_) {
        return CardKind::Launcher;
    }
    if (notes_open_) {
        return CardKind::Notes;
    }
    if (notification_active_) {
        return CardKind::Notification;
    }
    return closing_card_;
}

void App::open_notes() {
    notes_open_ = true;
    if (launcher_open_) {
        launcher_open_ = false;
        launcher_query_.clear();
    }
    notification_active_ = false;
    focused_id_.clear();
    refresh_surface(true);
}

void App::close_notes() {
    if (!notes_open_) {
        return;
    }
    closing_card_ = CardKind::Notes;
    notes_open_ = false;
    refresh_surface(true);
}

void App::update_hit_region() {
    if (hwnd_ == nullptr || window_width_px_ <= 0 || window_height_px_ <= 0) {
        return;
    }
    const island::shell::SurfaceLayout& surface = animator_.current();
    const float scale = dpi_ / 96.0f;
    std::vector<RECT> rects;
    auto add = [&](const island::ui::RectF& rect) {
        RECT px{};
        px.left = static_cast<LONG>(std::floor(rect.left * scale));
        px.top = static_cast<LONG>(std::floor(rect.top * scale));
        px.right = static_cast<LONG>(std::ceil(rect.right * scale));
        px.bottom = static_cast<LONG>(std::ceil(rect.bottom * scale));
        px.left = std::clamp<LONG>(px.left, 0, window_width_px_);
        px.top = std::clamp<LONG>(px.top, 0, window_height_px_);
        px.right = std::clamp<LONG>(px.right, 0, window_width_px_);
        px.bottom = std::clamp<LONG>(px.bottom, 0, window_height_px_);
        if (px.right > px.left && px.bottom > px.top) {
            rects.push_back(px);
        }
    };
    add(surface.main);
    if (surface.show_notification) {
        add(surface.notification);
    }
    if (settings_.performance_overlay) {
        add(overlay_panel_rect(surface));
    }
    if (rects == hit_region_rects_) {
        return;
    }
    hit_region_rects_ = rects;
    // The window region is the hit area for the mouse across processes: points outside
    // the drawn elements reach the window below instead of being swallowed.
    bool full_window = false;
    for (const RECT& r : rects) {
        if (r.left <= 0 && r.top <= 0 && r.right >= window_width_px_ &&
            r.bottom >= window_height_px_) {
            full_window = true;
            break;
        }
    }
    if (full_window) {
        SetWindowRgn(hwnd_, nullptr, TRUE);
        return;
    }
    HRGN region = CreateRectRgn(0, 0, 0, 0);
    if (region == nullptr) {
        return;
    }
    for (const RECT& r : rects) {
        HRGN piece = CreateRectRgn(r.left, r.top, r.right, r.bottom);
        if (piece != nullptr) {
            CombineRgn(region, region, piece, RGN_OR);
            DeleteObject(piece);
        }
    }
    if (SetWindowRgn(hwnd_, region, TRUE) == 0) {
        DeleteObject(region);
        spdlog::warn("window hit region update failed");
    }
}

island::ui::RectF App::overlay_panel_rect(const island::shell::SurfaceLayout& surface) {
    if (window_ == nullptr || window_->renderer() == nullptr) {
        return {};
    }
    island::ui::Renderer& renderer = *window_->renderer();
    const float body_size = effective_theme_.typography.body_size;
    const float caption_size = effective_theme_.typography.caption_size;
    const float text_width = std::max(
        renderer.measure_text(overlay_.line1(), body_size,
                              effective_theme_.typography.title_weight),
        renderer.measure_text(overlay_.line2(), caption_size, effective_theme_.typography.weight));
    const float max_width = std::max(120.0f, surface.width - 16.0f);
    const float panel_width = std::clamp(text_width + 24.0f, 120.0f, std::min(360.0f, max_width));
    float panel_left = is_island_like(settings_.mode) ? surface.main.left + 8.0f : 8.0f;
    panel_left = std::clamp(panel_left, 8.0f, std::max(8.0f, surface.width - 8.0f - panel_width));
    return island::ui::RectF{panel_left, surface.height + 6.0f, panel_left + panel_width,
                             surface.height + 48.0f};
}

void App::render_edit_slots(island::ui::Renderer& renderer,
                            const island::shell::SurfaceLayout& surface,
                            const island::components::ViewStyle& style) {
    const island::core::Layout& layout = layout_for(settings_.mode);
    const bool in_island = is_island_like(settings_.mode);
    const island::core::ColorSet& colors = effective_theme_.colors(dark_variant_);
    for (const island::core::LayoutSlot& slot : layout.slots) {
        island::components::Component* c = component(slot.id);
        if (c == nullptr || !settings_.component_enabled(slot.id)) {
            continue;
        }
        const island::ui::RectF rect =
            island::shell::slot_rect(slot, surface.width, in_island, surface.main);
        renderer.fill_squircle(rect, effective_theme_.radius.control,
                               effective_theme_.squircle_exponent,
                               with_alpha(colors.separator, 0.18f));
        c->render(renderer, rect, style);
        if (edit_mode_) {
            const float handle = 8.0f;
            const island::ui::RectF corner{rect.right - handle - 2.0f, rect.bottom - handle - 2.0f,
                                           rect.right - 2.0f, rect.bottom - 2.0f};
            renderer.fill_squircle(corner, 2.0f, effective_theme_.squircle_exponent, colors.accent);
        }
    }
}

void App::render_notification(island::ui::Renderer& renderer, const island::ui::RectF& content,
                              const island::components::ViewStyle& style) {
    const island::core::ColorSet& colors = effective_theme_.colors(dark_variant_);
    const float pad = effective_theme_.spacing.sm;
    const float icon_size = 18.0f;
    const island::ui::RectF icon_rect{content.left + pad, content.top + pad,
                                      content.left + pad + icon_size,
                                      content.top + pad + icon_size};
    renderer.draw_symbol(L"\uEA8F", icon_rect, 15.0f, colors.accent);
    const float text_left = icon_rect.right + effective_theme_.spacing.xs;
    const bool two_lines = content.height() >= 56.0f;
    if (two_lines) {
        const float half = content.height() * 0.5f;
        renderer.draw_text(notification_title_,
                           island::ui::RectF{text_left, content.top + pad - 2.0f,
                                             content.right - pad, content.top + half + 2.0f},
                           effective_theme_.typography.title_size,
                           effective_theme_.typography.title_weight, colors.text);
        renderer.draw_text(notification_body_,
                           island::ui::RectF{text_left, content.top + half - 2.0f,
                                             content.right - pad, content.bottom - pad},
                           effective_theme_.typography.caption_size,
                           effective_theme_.typography.weight, colors.text_muted);
    } else {
        renderer.draw_text(
            notification_title_,
            island::ui::RectF{text_left, content.top, content.right - pad, content.bottom},
            effective_theme_.typography.body_size, effective_theme_.typography.title_weight,
            colors.text);
    }
    (void)style;
}

std::vector<App::RowSlot> App::row_slots(const island::shell::SurfaceLayout& surface) {
    std::vector<RowSlot> items;
    if (window_ == nullptr || window_->renderer() == nullptr) {
        return items;
    }
    island::ui::Renderer& renderer = *window_->renderer();
    const island::components::ViewStyle style{effective_theme_, dark_variant_, dpi_};
    const island::core::Layout& layout = layout_for(settings_.mode);
    constexpr float kGap = island::shell::kRowGap;
    constexpr float kSide = island::shell::kRowSidePad;
    constexpr float kHeight = island::shell::kRowHeight;
    auto make = [&](const island::core::LayoutSlot& slot, float left, float top) {
        RowSlot item;
        item.id = slot.id;
        item.component = component(slot.id);
        item.rect = island::ui::RectF{left, top, left, top + kHeight};
        return item;
    };
    // Layout order sets the item order (edit mode reorders slots); min_width is a floor set
    // by edit-mode resize, otherwise the item fits its content.
    auto width_of = [&](const island::core::LayoutSlot& slot, island::components::Component* c) {
        return std::max(island::components::chip_width(renderer, c->snapshot(), true, style),
                        slot.min_width);
    };
    if (is_island_like(settings_.mode)) {
        float x = surface.main.left + kSide;
        const float top = surface.main.top + (island::shell::kIslandCompactHeight - kHeight) * 0.5f;
        for (const island::core::LayoutSlot& slot : layout.slots) {
            if (!settings_.component_enabled(slot.id)) {
                continue;
            }
            RowSlot item = make(slot, x, top);
            if (item.component == nullptr) {
                continue;
            }
            item.rect.right = x + width_of(slot, item.component);
            x = item.rect.right + kGap;
            items.push_back(item);
        }
    } else {
        float x = kSide;
        const float top = (island::shell::kBarHeight - kHeight) * 0.5f;
        for (const island::core::LayoutSlot& slot : layout.slots) {
            if (slot.anchor_right || !settings_.component_enabled(slot.id)) {
                continue;
            }
            RowSlot item = make(slot, x, top);
            if (item.component == nullptr) {
                continue;
            }
            item.rect.right = x + width_of(slot, item.component);
            x = item.rect.right + kGap;
            items.push_back(item);
        }
        float right = surface.width - kSide;
        for (const island::core::LayoutSlot& slot : layout.slots) {
            if (!slot.anchor_right || !settings_.component_enabled(slot.id)) {
                continue;
            }
            RowSlot item = make(slot, 0.0f, top);
            if (item.component == nullptr) {
                continue;
            }
            const float width = width_of(slot, item.component);
            right -= width;
            item.rect.left = right;
            item.rect.right = right + width;
            right -= kGap;
            items.push_back(item);
        }
    }
    return items;
}

float App::row_content_width() {
    if (window_ == nullptr || window_->renderer() == nullptr) {
        return island::shell::kIslandCompactWidth;
    }
    island::ui::Renderer& renderer = *window_->renderer();
    const island::components::ViewStyle style{effective_theme_, dark_variant_, dpi_};
    constexpr float kGap = island::shell::kRowGap;
    float total = 0.0f;
    int count = 0;
    for (const island::core::LayoutSlot& slot : layout_for(settings_.mode).slots) {
        if (!settings_.component_enabled(slot.id)) {
            continue;
        }
        island::components::Component* c = component(slot.id);
        if (c == nullptr) {
            continue;
        }
        total += std::max(island::components::chip_width(renderer, c->snapshot(), true, style),
                          slot.min_width);
        ++count;
    }
    if (count == 0) {
        return island::shell::kIslandCompactWidth;
    }
    const float width =
        2.0f * island::shell::kIslandContentPad + total + kGap * static_cast<float>(count - 1);
    return std::max(island::shell::kIslandCompactWidth, width);
}

float App::card_anchor_x(CardKind kind) {
    const char* id = kind == CardKind::Launcher ? "launcher" : "notes";
    island::shell::SurfaceLayout base;
    if (is_island_like(settings_.mode)) {
        base.width = row_content_width();
        base.main = island::ui::RectF{0.0f, 0.0f, base.width, island::shell::kIslandCompactHeight};
    } else {
        base.width = monitor_width_dip();
        base.main = island::ui::RectF{0.0f, 0.0f, base.width, island::shell::kBarHeight};
    }
    for (const RowSlot& item : row_slots(base)) {
        if (item.id == id) {
            return (item.rect.left + item.rect.right) * 0.5f;
        }
    }
    return base.width * 0.5f;
}

void App::render_launcher(island::ui::Renderer& renderer, const island::ui::RectF& content,
                          const island::components::ViewStyle& style) {
    (void)style;
    launcher_row_hits_.clear();
    launcher_quick_hits_.clear();
    launcher_clear_valid_ = false;
    const island::core::ColorSet& colors = effective_theme_.colors(dark_variant_);
    const float pad = effective_theme_.spacing.md;
    const float body = effective_theme_.typography.body_size;
    const float caption = effective_theme_.typography.caption_size;
    const int weight = effective_theme_.typography.weight;
    const float row_height = 28.0f;
    const island::ui::RectF query_rect{content.left + pad, content.top + 6.0f, content.right - pad,
                                       content.top + 32.0f};
    const bool empty_query = launcher_query_.empty();
    const std::wstring scope = empty_query ? L"All" : launcher_scope_;
    const float scope_width = renderer.measure_text(scope, caption, weight);
    renderer.draw_text(
        scope,
        island::ui::RectF{query_rect.left, query_rect.top, query_rect.right, query_rect.bottom},
        caption, weight, colors.text_muted, island::ui::TextAlign::Right);
    // The search field always shows focus: a caret after the text and an accent underline.
    // When empty, the placeholder is shifted right so the caret does not touch its first letter.
    const float text_left = query_rect.left + 4.0f;
    const float query_text_right =
        std::max(text_left + 24.0f, query_rect.right - scope_width - 10.0f);
    const float raw_caret_x =
        empty_query ? text_left : text_left + renderer.measure_text(launcher_query_, body, weight);
    const float caret_x = std::min(raw_caret_x, query_text_right - 2.0f);
    renderer.draw_text(empty_query ? L"Search apps, files, settings and actions" : launcher_query_,
                       island::ui::RectF{text_left + (empty_query ? 6.0f : 0.0f), query_rect.top,
                                         query_text_right, query_rect.bottom},
                       body, weight, empty_query ? colors.text_muted : colors.text);
    renderer.fill_squircle(island::ui::RectF{caret_x + 1.0f, query_rect.top + 5.0f, caret_x + 2.5f,
                                             query_rect.bottom - 3.0f},
                           0.75f, effective_theme_.squircle_exponent, colors.accent);
    renderer.fill_squircle(island::ui::RectF{content.left + pad, content.top + 34.0f,
                                             content.right - pad, content.top + 36.0f},
                           1.0f, effective_theme_.squircle_exponent, colors.accent);

    const float bottom_reserve = launcher_error_.empty() ? 0.0f : 18.0f;
    float rows_top = content.top + 42.0f;
    if (empty_query) {
        renderer.draw_text(L"Recent searches",
                           island::ui::RectF{content.left + pad, content.top + 41.0f,
                                             content.right - pad, content.top + 59.0f},
                           caption, weight, colors.text_muted);
        rows_top = content.top + 60.0f;
        if (launcher_history_.has_history()) {
            const std::wstring clear_label = L"Clear";
            const float clear_width = renderer.measure_text(clear_label, caption, weight);
            const island::ui::RectF clear_rect{content.right - pad - clear_width - 12.0f,
                                               content.top + 39.0f, content.right - pad,
                                               content.top + 59.0f};
            launcher_clear_rect_ = clear_rect;
            launcher_clear_valid_ = true;
            renderer.draw_text(clear_label, clear_rect, caption, weight, colors.accent,
                               island::ui::TextAlign::Right);
        }
    }
    const int max_rows = std::max(
        0, static_cast<int>((content.bottom - 6.0f - bottom_reserve - rows_top) / row_height));

    if (empty_query) {
        if (launcher_rows_.empty()) {
            renderer.draw_text(L"No recent searches",
                               island::ui::RectF{content.left + pad, rows_top, content.right - pad,
                                                 rows_top + 24.0f},
                               caption, weight, colors.text_muted);
        } else {
            for (int i = 0; i < max_rows && i < static_cast<int>(launcher_rows_.size()); ++i) {
                const LauncherRow& row = launcher_rows_[static_cast<std::size_t>(i)];
                const float top = rows_top + static_cast<float>(i) * row_height;
                const island::ui::RectF row_rect{content.left + 6.0f, top, content.right - 6.0f,
                                                 top + row_height - 2.0f};
                if (i == launcher_selected_) {
                    renderer.fill_squircle(row_rect, effective_theme_.radius.control,
                                           effective_theme_.squircle_exponent,
                                           with_alpha(colors.accent, 0.28f));
                }
                renderer.draw_symbol(L"\uE81C",
                                     island::ui::RectF{row_rect.left + 8.0f, row_rect.top + 5.0f,
                                                       row_rect.left + 24.0f, row_rect.top + 21.0f},
                                     14.0f, colors.text_muted);
                renderer.draw_text(row.recent_text,
                                   island::ui::RectF{row_rect.left + 30.0f, row_rect.top,
                                                     row_rect.right - 8.0f, row_rect.bottom},
                                   body, weight, colors.text);
                launcher_row_hits_.push_back({row_rect, i});
            }
        }
    } else if (launcher_rows_.empty()) {
        if (launcher_error_.empty()) {
            renderer.draw_text(L"No results",
                               island::ui::RectF{content.left + pad, rows_top, content.right - pad,
                                                 rows_top + 24.0f},
                               caption, weight, colors.text_muted);
        }
    } else {
        const int first =
            std::clamp(launcher_selected_ - max_rows + 1, 0,
                       std::max(0, static_cast<int>(launcher_rows_.size()) - max_rows));
        int drawn = 0;
        for (int i = first; i < static_cast<int>(launcher_rows_.size()) && drawn < max_rows;
             ++i, ++drawn) {
            const LauncherRow& row = launcher_rows_[static_cast<std::size_t>(i)];
            if (row.entry >= launcher_entries_.size()) {
                continue;
            }
            const island::launcher::LauncherEntry& entry = launcher_entries_[row.entry];
            const float top = rows_top + static_cast<float>(drawn) * row_height;
            const island::ui::RectF row_rect{content.left + 6.0f, top, content.right - 6.0f,
                                             top + row_height - 2.0f};
            const bool selected = i == launcher_selected_;
            if (selected) {
                renderer.fill_squircle(row_rect, effective_theme_.radius.control,
                                       effective_theme_.squircle_exponent,
                                       with_alpha(colors.accent, 0.28f));
            }
            launcher_row_hits_.push_back({row_rect, i});
            const island::ui::RectF icon_rect{row_rect.left + 8.0f, row_rect.top + 5.0f,
                                              row_rect.left + 24.0f, row_rect.top + 21.0f};
            const auto icon = entry.icon_source.empty() ? launcher_icons_.end()
                                                        : launcher_icons_.find(entry.icon_source);
            if (icon != launcher_icons_.end() && icon->second.valid()) {
                renderer.draw_icon(entry.icon_source, icon->second.bgra.data(), icon->second.width,
                                   icon->second.height, icon_rect);
            } else {
                renderer.draw_symbol(entry.symbol, icon_rect, 14.0f, colors.text_muted);
                if (!entry.icon_source.empty()) {
                    request_launcher_icon(entry.icon_source, entry.icon_source);
                }
            }
            float title_right = row_rect.right - 8.0f;
            const bool show_quick = selected && !entry.quick_actions.empty();
            if (show_quick) {
                float chip_right = row_rect.right - 6.0f;
                const std::size_t count =
                    std::min(entry.quick_actions.size(), island::launcher::kMaxQuickActions);
                for (std::size_t a = 0; a < count; ++a) {
                    const island::launcher::QuickAction& quick = entry.quick_actions[a];
                    const float width = renderer.measure_text(quick.title, caption, weight) + 12.0f;
                    const float left = chip_right - width;
                    if (left < row_rect.left + 76.0f) {
                        break;
                    }
                    const island::ui::RectF chip{left, row_rect.top + 2.0f, chip_right,
                                                 row_rect.bottom - 2.0f};
                    renderer.fill_squircle(chip, effective_theme_.radius.control,
                                           effective_theme_.squircle_exponent,
                                           with_alpha(colors.accent, 0.22f));
                    renderer.draw_text(quick.title,
                                       island::ui::RectF{chip.left + 6.0f, chip.top,
                                                         chip.right - 6.0f, chip.bottom},
                                       caption, weight, colors.text, island::ui::TextAlign::Center);
                    launcher_quick_hits_.push_back({chip, i, a});
                    chip_right = left - 4.0f;
                }
                title_right = std::min(title_right, chip_right - 6.0f);
            } else {
                const std::wstring label = island::launcher::result_type_label(entry.type);
                renderer.draw_text(label,
                                   island::ui::RectF{row_rect.left, row_rect.top,
                                                     row_rect.right - 8.0f, row_rect.bottom},
                                   caption, weight, colors.text_muted,
                                   island::ui::TextAlign::Right);
                title_right =
                    row_rect.right - 8.0f - renderer.measure_text(label, caption, weight) - 8.0f;
            }
            const float title_left = row_rect.left + 30.0f;
            const float title_limit = std::max(title_left + 20.0f, title_right);
            renderer.draw_text(
                entry.title,
                island::ui::RectF{title_left, row_rect.top, title_limit, row_rect.bottom}, body,
                weight, colors.text);
            const float subtitle_left =
                title_left + renderer.measure_text(entry.title, body, weight) + 8.0f;
            if (!entry.subtitle.empty() && subtitle_left + 20.0f < title_limit) {
                renderer.draw_text(
                    entry.subtitle,
                    island::ui::RectF{subtitle_left, row_rect.top, title_limit, row_rect.bottom},
                    caption, weight, colors.text_muted);
            }
        }
    }
    if (!launcher_error_.empty()) {
        renderer.draw_text(launcher_error_,
                           island::ui::RectF{content.left + pad, content.bottom - 20.0f,
                                             content.right - pad, content.bottom - 4.0f},
                           caption, weight, colors.danger);
    }
}

void App::render_notes(island::ui::Renderer& renderer, const island::ui::RectF& content,
                       const island::components::ViewStyle& style) {
    (void)style;
    const island::core::ColorSet& colors = effective_theme_.colors(dark_variant_);
    const float pad = effective_theme_.spacing.md;
    const float body = effective_theme_.typography.body_size;
    const int weight = effective_theme_.typography.weight;
    const float line_height = body + 6.0f;
    renderer.draw_text(L"Notes",
                       island::ui::RectF{content.left + pad, content.top + 8.0f,
                                         content.right - pad, content.top + 26.0f},
                       effective_theme_.typography.caption_size, weight, colors.text_muted);
    const island::ui::RectF field{content.left + pad, content.top + 30.0f, content.right - pad,
                                  content.bottom - pad};
    renderer.fill_squircle(field, effective_theme_.radius.control,
                           effective_theme_.squircle_exponent, with_alpha(colors.separator, 0.3f));
    // Focused field: accent line along the bottom edge.
    renderer.fill_squircle(
        island::ui::RectF{field.left + 8.0f, field.bottom - 1.5f, field.right - 8.0f, field.bottom},
        0.75f, effective_theme_.squircle_exponent, colors.accent);

    std::wstring note;
    if (auto* notes = dynamic_cast<island::components::NotesComponent*>(component("notes"))) {
        note = notes->text();
    }
    std::vector<std::wstring> lines;
    std::wstring current;
    for (const wchar_t ch : note) {
        if (ch == L'\n') {
            lines.push_back(current);
            current.clear();
        } else {
            current.push_back(ch);
        }
    }
    lines.push_back(current);
    const float text_left = field.left + 10.0f;
    const float text_right = field.right - 10.0f;
    const float text_top = field.top + 8.0f;
    const float usable = std::max(line_height, field.bottom - pad * 0.5f - text_top);
    const int max_lines = std::max(1, static_cast<int>(usable / line_height));
    const int first = std::max(0, static_cast<int>(lines.size()) -
                                      std::min<int>(max_lines, static_cast<int>(lines.size())));
    float y = text_top;
    float caret_x = text_left;
    for (std::size_t i = static_cast<std::size_t>(first); i < lines.size(); ++i) {
        renderer.draw_text(lines[i], island::ui::RectF{text_left, y, text_right, y + line_height},
                           body, weight, colors.text);
        caret_x = text_left + renderer.measure_text(lines[i], body, weight);
        y += line_height;
    }
    if (note.empty()) {
        // Shift the placeholder so the caret at the left edge does not touch its first letter.
        renderer.draw_text(
            L"Type a note\u2026",
            island::ui::RectF{text_left + 6.0f, text_top, text_right, text_top + line_height}, body,
            weight, colors.text_muted);
    }
    const float caret_top =
        text_top + static_cast<float>(static_cast<int>(lines.size()) - first - 1) * line_height;
    renderer.fill_squircle(island::ui::RectF{caret_x + 1.0f, caret_top + 3.0f, caret_x + 2.5f,
                                             caret_top + line_height - 2.0f},
                           0.75f, effective_theme_.squircle_exponent, colors.accent);
}

void App::render(island::ui::Renderer& renderer, float dpi) {
    const double now = now_seconds();
    overlay_.note_frame(now);

    const island::shell::SurfaceLayout& surface = animator_.current();
    const island::core::ColorSet& colors = effective_theme_.colors(dark_variant_);
    const float exponent = effective_theme_.squircle_exponent;
    const bool island_mode = is_island_like(settings_.mode);

    // The pill hangs from the top edge: the shape starts one radius above the window top,
    // so its top corners are clipped by the window and only the bottom corners stay round.
    auto top_attached = [](const island::ui::RectF& rect, float radius) {
        return island::ui::RectF{rect.left, rect.top - radius, rect.right, rect.bottom};
    };
    const island::ui::RectF main_shape =
        island_mode ? top_attached(surface.main, surface.main_radius) : surface.main;
    renderer.draw_squircle_glass(main_shape, surface.main_radius, exponent, effective_theme_,
                                 dark_variant_, settings_.glass_mode);
    if (surface.show_notification) {
        renderer.draw_squircle_glass(surface.notification, surface.notification_radius, exponent,
                                     effective_theme_, dark_variant_, settings_.glass_mode);
    }

    island::components::ViewStyle style{effective_theme_, dark_variant_, dpi};

    // Every mode shows the same one line of components: the bar across the full width,
    // the island and pill inside the pill shape. Items are packed to their content width
    // with equal gaps (edit mode shows the layout slots instead).
    if (edit_mode_) {
        render_edit_slots(renderer, surface, style);
    } else {
        for (const RowSlot& item : row_slots(surface)) {
            item.component->render(renderer, item.rect, style);
        }
    }
    if (surface.show_notification) {
        switch (card_kind()) {
        case CardKind::Launcher:
            render_launcher(renderer, surface.notification, style);
            break;
        case CardKind::Notes:
            render_notes(renderer, surface.notification, style);
            break;
        case CardKind::Notification:
            render_notification(renderer, surface.notification, style);
            break;
        case CardKind::None:
        default:
            break;
        }
    }

    if (settings_.performance_overlay) {
        // Compact debug card under the line, sized to its two text lines instead of spanning
        // the full surface width.
        const float body_size = effective_theme_.typography.body_size;
        const float caption_size = effective_theme_.typography.caption_size;
        const island::ui::RectF panel = overlay_panel_rect(surface);
        renderer.draw_squircle_glass(panel, effective_theme_.radius.card, exponent,
                                     effective_theme_, dark_variant_, settings_.glass_mode);
        renderer.draw_text(overlay_.line1(),
                           island::ui::RectF{panel.left + 12.0f, panel.top + 3.0f,
                                             panel.right - 12.0f, panel.top + 21.0f},
                           body_size, effective_theme_.typography.title_weight, colors.text);
        renderer.draw_text(overlay_.line2(),
                           island::ui::RectF{panel.left + 12.0f, panel.top + 20.0f,
                                             panel.right - 12.0f, panel.bottom - 3.0f},
                           caption_size, effective_theme_.typography.weight, colors.text_muted);
    }
}

void App::on_key(UINT vk) {
    if (launcher_open_) {
        switch (vk) {
        case VK_ESCAPE:
            close_launcher();
            return;
        case VK_RETURN:
            run_launcher_row(launcher_selected_, (GetKeyState(VK_CONTROL) & 0x8000) != 0);
            return;
        case VK_UP:
            if (!launcher_rows_.empty()) {
                launcher_selected_ = std::max(0, launcher_selected_ - 1);
                if (window_ != nullptr) {
                    window_->request_redraw();
                }
            }
            return;
        case VK_DOWN:
            if (!launcher_rows_.empty()) {
                launcher_selected_ =
                    std::min(static_cast<int>(launcher_rows_.size()) - 1, launcher_selected_ + 1);
                if (window_ != nullptr) {
                    window_->request_redraw();
                }
            }
            return;
        default:
            return; // keys reach the query through WM_CHAR; shortcuts are off while open
        }
    }

    if (notes_open_) {
        if (vk == VK_ESCAPE) {
            close_notes();
        }
        return; // text reaches the note through WM_CHAR
    }

    if (!focused_id_.empty()) {
        // Components are mouse only. A clicked component keeps key input (timer keys, note
        // typing) until focus is cleared; no keyboard activation or focus cycling. Global
        // keys `M` and `E` still work and clear focus first.
        if (vk == VK_ESCAPE) {
            focused_id_.clear();
            window_->request_redraw();
            return;
        }
        if (vk != 'M' && vk != 'E') {
            return; // other keys reach components through WM_CHAR
        }
        focused_id_.clear();
    }

    switch (vk) {
    case VK_ESCAPE:
        if (edit_mode_) {
            set_edit_mode(false);
        } else if (notification_active_) {
            hide_notification();
        } else {
            window_->quit();
        }
        break;
    case 'M':
        toggle_mode();
        break;
    case 'E':
        set_edit_mode(!edit_mode_);
        break;
    default:
        break;
    }
}

void App::on_char(wchar_t ch) {
    if (launcher_open_) {
        if (ch == L'\b') {
            if (!launcher_query_.empty()) {
                launcher_query_.pop_back();
                launcher_error_.clear();
                launcher_selected_ = 0;
                update_launcher_matches();
                if (window_ != nullptr) {
                    window_->request_redraw();
                }
            }
        } else if (ch >= 32) {
            launcher_query_.push_back(ch);
            launcher_error_.clear();
            launcher_selected_ = 0;
            update_launcher_matches();
            if (window_ != nullptr) {
                window_->request_redraw();
            }
        }
        return;
    }
    if (notes_open_) {
        if (auto* notes = dynamic_cast<island::components::NotesComponent*>(component("notes"))) {
            if (notes->handle_key(ch)) {
                refresh_surface(false);
            }
        }
        return;
    }
    if (!focused_id_.empty()) {
        island::components::Component* c = component(focused_id_);
        if (c != nullptr && c->handle_key(ch)) {
            for (ComponentEntry& entry : components_) {
                if (entry.id == focused_id_) {
                    update_due(entry);
                }
            }
            refresh_surface(true);
        }
    }
}

void App::on_mouse_down(float x, float y) {
    if (window_ == nullptr) {
        return;
    }
    const island::shell::SurfaceLayout& surface = animator_.current();
    if (edit_mode_) {
        const bool island_mode = is_island_like(settings_.mode);
        island::core::Layout& layout = layout_for(settings_.mode);
        for (std::size_t i = 0; i < layout.slots.size(); ++i) {
            const island::core::LayoutSlot& slot = layout.slots[i];
            if (!settings_.component_enabled(slot.id)) {
                continue;
            }
            const island::ui::RectF rect =
                island::shell::slot_rect(slot, surface.width, island_mode, surface.main);
            if (!rect_contains(rect, x, y)) {
                continue;
            }
            const bool corner = x >= rect.right - 12.0f && y >= rect.bottom - 12.0f;
            drag_mode_ = corner ? DragMode::Resize : DragMode::Move;
            drag_slot_ = i;
            drag_start_ = island::ui::PointF{x, y};
            drag_initial_ = slot;
            focused_id_ = slot.id;
            window_->request_redraw();
            return;
        }
        return;
    }
    if (launcher_open_ && surface.show_notification && rect_contains(surface.notification, x, y)) {
        handle_launcher_click(x, y);
        return;
    }
    for (const RowSlot& item : row_slots(surface)) {
        if (!rect_contains(item.rect, x, y)) {
            continue;
        }
        if (item.id == "launcher") {
            if (launcher_open_) {
                close_launcher();
            } else {
                open_launcher();
            }
            return;
        }
        if (item.id == "notes") {
            if (notes_open_) {
                close_notes();
            } else {
                open_notes();
            }
            return;
        }
        focused_id_ = item.id;
        if (item.component != nullptr) {
            item.component->activate();
        }
        for (ComponentEntry& entry : components_) {
            if (entry.id == item.id) {
                update_due(entry);
            }
        }
        refresh_surface(true);
        return;
    }
    if (focused_id_.empty() == false) {
        focused_id_.clear();
        window_->request_redraw();
    }
}

void App::on_mouse_move(float x, float y) {
    if (drag_mode_ == DragMode::None || window_ == nullptr) {
        return;
    }
    island::core::Layout& layout = layout_for(settings_.mode);
    if (drag_slot_ >= layout.slots.size()) {
        return;
    }
    const island::shell::SurfaceLayout& surface = animator_.current();
    const bool island_mode = is_island_like(settings_.mode);
    const float dx = x - drag_start_.x;
    const float dy = y - drag_start_.y;
    island::core::LayoutSlot updated = drag_initial_;
    (void)dy;
    // The line is one row: move only changes the horizontal position (which sets the item
    // order); resize only changes the width (stored as the slot's minimum row width).
    if (drag_mode_ == DragMode::Move) {
        const float move_x = updated.anchor_right ? -dx : dx;
        island::core::move_slot(updated, move_x, 0.0f,
                                island_mode ? surface.main.width() : surface.width);
    } else {
        if (updated.anchor_right) {
            // Right-anchored slot: the handle moves the right edge and the left edge follows.
            island::core::resize_slot(updated, drag_initial_.width + dx, drag_initial_.height);
            updated.x =
                island::core::snap_surface_coordinate(std::max(0.0f, drag_initial_.x - dx), 0.0f);
        } else {
            island::core::resize_slot(updated, drag_initial_.width + dx, drag_initial_.height);
        }
        updated.min_width = updated.width;
    }
    updated.y = drag_initial_.y;
    updated.height = drag_initial_.height;
    // Keep the slot inside the surface so edit mode cannot push it out of the window.
    const float bounds_width = island_mode ? surface.main.width() : surface.width;
    const float min_size = island::core::kSurfaceCellSize;
    updated.x = std::min(updated.x, std::max(0.0f, bounds_width - min_size));
    updated.width = std::min(updated.width, std::max(min_size, bounds_width - updated.x));
    layout.slots[drag_slot_] = updated;
    refresh_surface(false);
}

void App::on_mouse_up(float x, float y) {
    (void)x;
    (void)y;
    if (drag_mode_ == DragMode::None) {
        return;
    }
    drag_mode_ = DragMode::None;
    // Sort the dragged slot into its new order and tidy the row, so the packed line follows.
    island::core::arrange_layout_row(layout_for(settings_.mode));
    save_layout(settings_.mode);
    refresh_surface(false);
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
            update_hit_region();
            if (window_ != nullptr) {
                window_->request_redraw();
            }
        } else if (wparam == kExitTimerId) {
            if (window_ != nullptr) {
                window_->quit();
            }
        } else if (wparam == kGlassTimerId) {
            on_glass_tick();
        } else if (wparam == kComponentTimerId) {
            on_component_tick();
        }
        return;
    }
    if (message == kMessageRedraw) {
        for (ComponentEntry& entry : components_) {
            if (entry.started) {
                update_due(entry);
            }
        }
        refresh_surface(true);
        return;
    }
    if (message == kMessageReload) {
        reload_from_disk();
        return;
    }
    if (message == kMessageLauncherOpen) {
        if (launcher_open_) {
            close_launcher();
        } else {
            open_launcher();
        }
        return;
    }
    if (message == kMessageLauncherFiles) {
        (void)lparam;
        on_launcher_files_ready(static_cast<uint64_t>(wparam));
        return;
    }
    if (message == kMessageLauncherApps) {
        (void)lparam;
        on_launcher_apps_ready();
        return;
    }
    if (message == kMessageLauncherIcons) {
        on_launcher_icons_ready();
        return;
    }
    if (message == WM_SETTINGCHANGE) {
        refresh_presentation();
        if (!animations_on_ && window_ != nullptr && window_->animating()) {
            window_->set_animating(false);
        }
        if (window_ != nullptr) {
            refresh_surface(false);
        }
        return;
    }
    if (message == WM_DPICHANGED) {
        const UINT dpi = HIWORD(wparam);
        if (dpi > 0) {
            dpi_ = static_cast<float>(dpi);
        }
        if (window_ != nullptr && window_->renderer() != nullptr) {
            window_->renderer()->clear_backdrop();
            window_->renderer()->invalidate_text_cache();
        }
        backdrop_primed_ = false;
        spdlog::info("dpi changed to {:.0f}", dpi_);
        desktop_capture_.stop();
        apply_capture_exclusion();
        refresh_surface(false);
        return;
    }
    if (message == WM_DISPLAYCHANGE) {
        desktop_capture_.stop();
        backdrop_primed_ = false;
        apply_capture_exclusion();
        refresh_surface(false);
    }
}

void App::apply_settings_changes(const island::core::Settings& previous) {
    if (settings_.autostart != previous.autostart && !options_.no_autostart) {
        std::string autostart_error;
        if (!island::platform::set_autostart(settings_.autostart, autostart_error)) {
            spdlog::error("autostart update failed: {}", autostart_error);
        }
    }
    if (settings_.glass_mode != previous.glass_mode) {
        backdrop_primed_ = false;
        backdrop_fresh_ = false;
        apply_capture_exclusion();
        spdlog::info("glass mode -> {}", island::core::to_string(settings_.glass_mode));
    }
    if (settings_.components != previous.components) {
        sync_components();
        refresh_launcher_entries();
    }
    if (settings_.launcher_trigger != previous.launcher_trigger) {
        apply_launcher_trigger();
        spdlog::info("launcher trigger -> {}", settings_.launcher_trigger);
    }
    if (settings_.mode != previous.mode) {
        edit_mode_ = false;
        notes_open_ = false;
        focused_id_.clear();
        update_app_bar();
        refresh_surface(false);
        spdlog::info("mode -> {}", island::core::to_string(settings_.mode));
    } else if (settings_.bar_notification_position != previous.bar_notification_position) {
        refresh_surface(true);
    }
    if (settings_.performance_overlay != previous.performance_overlay) {
        apply_overlay_state();
    }
    if (window_ != nullptr) {
        refresh_surface(false);
    }
}

void App::reload_from_disk() {
    std::string error;
    std::error_code ec;
    const int old_pad = glass_pad_px(effective_theme_);

    if (std::filesystem::exists(paths_.settings_file, ec)) {
        island::core::Settings loaded;
        if (island::core::load_settings(paths_.settings_file, loaded, error)) {
            const island::core::Settings previous = settings_;
            settings_ = loaded;
            apply_settings_changes(previous);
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

    for (const island::core::AppMode mode :
         {island::core::AppMode::Island, island::core::AppMode::Pill, island::core::AppMode::Bar}) {
        const std::filesystem::path file = layout_file(paths_, mode);
        if (!std::filesystem::exists(file, ec)) {
            continue;
        }
        island::core::Layout loaded;
        if (island::core::load_layout_file(file, mode, loaded, error)) {
            if (!island::core::layouts_equal(loaded, layout_for(mode))) {
                layout_for(mode) = std::move(loaded);
                spdlog::info("layout reloaded for {}", island::core::to_string(mode));
                refresh_surface(true);
            }
        } else {
            spdlog::error("layout reload failed for {}, keeping last good layout: {}",
                          island::core::to_string(mode), error);
        }
    }

    apply_capture_exclusion();
    if (window_ != nullptr && glass_pad_px(effective_theme_) != old_pad) {
        backdrop_primed_ = false;
        backdrop_fresh_ = false;
        if (window_->renderer() != nullptr) {
            window_->renderer()->clear_backdrop();
        }
    }
    if (window_ != nullptr) {
        refresh_surface(true);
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
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    App app;
    const int result = app.run(instance, options);
    CoUninitialize();
    return result;
}
