#include "island/core/config.hpp"
#include "island/core/layout.hpp"
#include "island/core/log.hpp"
#include "island/core/paths.hpp"
#include "island/core/profiles.hpp"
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
#include "island/platform/quick_settings.hpp"
#include "island/platform/screen_capture.hpp"
#include "island/platform/single_instance.hpp"
#include "island/platform/system.hpp"
#include "island/shell/control_panel.hpp"
#include "island/shell/surface.hpp"
#include "island/ui/renderer.hpp"
#include "island/ui/shapes.hpp"
#include "island/ui/window.hpp"

#include "island/widgets/extension.hpp"
#include "island/widgets/extension_manager.hpp"
#include "island/widgets/manifest.hpp"
#include "island/widgets/updates.hpp"

#include "island/components/render_chip.hpp"

#include "battery/battery.hpp"
#include "clock/clock.hpp"
#include "controlpanel/controlpanel.hpp"
#include "launcher/launcher.hpp"
#include "layout/layout.hpp"
#include "media/media.hpp"
#include "notes/notes.hpp"
#include "sysmon/sysmon.hpp"
#include "timers/timers.hpp"
#include "volume/volume.hpp"
#include "weather/weather.hpp"
#include "worldclock/worldclock.hpp"

#include "control_panel.hpp"
#include "glass_lab.hpp"
#include "perf_overlay.hpp"
#include "settings_window.hpp"

#include <objbase.h>
#include <shellapi.h>
#include <shobjidl.h>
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
constexpr wchar_t kLauncherWindowClass[] = L"DynamicIslandLauncherWindow";
constexpr wchar_t kControlPanelWindowClass[] = L"DynamicIslandControlPanelWindow";
constexpr wchar_t kSettingsWindowClass[] = L"DynamicIslandSettingsWindow";
constexpr wchar_t kMutexName[] = L"Local\\DynamicIsland.SingleInstance";
constexpr UINT kMessageReload = WM_APP + 2;
constexpr UINT kMessageRedraw = WM_APP + 3;
constexpr UINT kMessageLauncherOpen = WM_APP + 7;
constexpr UINT kMessageLauncherFiles = WM_APP + 8;
constexpr UINT kMessageLauncherApps = WM_APP + 9;
constexpr UINT kMessageLauncherIcons = WM_APP + 10;
constexpr UINT kMessageUpdate = WM_APP + 11;
constexpr UINT kMessageExtensions = WM_APP + 12;
constexpr UINT kMessageControlPanelWake = WM_APP + 13;
constexpr int kFlyoutHotkeyId = 1;
constexpr float kSettingsDefaultWidth = 860.0f;
constexpr float kSettingsDefaultHeight = 600.0f;
constexpr UINT_PTR kOverlayTimerId = 2;
constexpr UINT_PTR kExitTimerId = 3;
constexpr UINT_PTR kGlassTimerId = 4;
constexpr UINT_PTR kComponentTimerId = 5;
constexpr int kOverlayTimerMs = 500;
constexpr UINT kGlassFastTimerMs = 33;
constexpr UINT kGlassSlowTimerMs = 2000;
constexpr double kGlassStaticSeconds = 1.0;
constexpr float kOverlayExtraHeight = 52.0f;
constexpr float kEditToolbarHeight = 64.0f;
constexpr float kEditToolbarExtraHeight = 78.0f;

// Launcher window layout in DIPs. The window is fixed size, centered on the monitor with the
// active window.
constexpr float kLauncherWidth = 820.0f;
constexpr float kLauncherHeight = 500.0f;
constexpr float kLauncherSearchHeight = 64.0f;
constexpr float kLauncherFooterHeight = 36.0f;
constexpr float kLauncherRowHeight = 40.0f;
constexpr float kLauncherListTop = 68.0f;    // first result row, below the search line
constexpr float kLauncherRecentTop = 104.0f; // first recent-search row, below the header
constexpr float kLauncherListBottom = 456.0f;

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
    bool start_control_panel = false;
    bool start_settings = false;
    bool glass_lab = false;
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
        } else if (arg == L"--controlpanel") {
            options.start_control_panel = true;
        } else if (arg == L"--settings") {
            options.start_settings = true;
        } else if (arg == L"--glass-lab") {
            options.glass_lab = true;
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

/// Geometry of the live preview strip: the real surface drawn scaled to fit the tray.
struct PreviewGeom {
    island::shell::SurfaceLayout surface;
    float scale = 1.0f;
    float off_x = 0.0f; // offset of the scaled surface inside the preview content rect
    float off_y = 0.0f;
    float draw_x = 0.0f; // surface origin in draw coordinates (before the scale transform)
    float draw_y = 0.0f;
    bool island_like = false;
};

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
    struct BackdropJob {
        island::ui::Window* window = nullptr;
        bool* primed = nullptr;
        float dpi = 96.0f;
        int pad = 0;
        RECT padded{};
        RECT capture_rect{};
        bool updated = false;
    };
    void on_glass_tick();
    bool update_backdrop();
    bool update_launcher_backdrop();
    bool prepare_backdrop(island::ui::Window& window, HWND hwnd, int x, int y, bool& primed,
                          float window_dpi, BackdropJob& job);
    bool apply_backdrop(BackdropJob& job, const island::platform::ScreenCapture& raw);
    struct BackdropTarget {
        island::ui::Window* window = nullptr;
        HWND hwnd = nullptr;
        int x = 0;
        int y = 0;
        float dpi = 96.0f;
        bool* primed = nullptr;
        bool* fresh = nullptr;
        bool* excluded = nullptr;
        bool visible = false;
    };
    std::vector<BackdropTarget> backdrop_targets();
    void update_backdrops_live();
    bool update_backdrop_for(island::ui::Window& window, HWND hwnd, int x, int y, bool& primed,
                             float window_dpi);
    int glass_pad_px(const island::core::Theme& theme, float window_dpi) const;
    island::core::GlassMode main_surface_glass_mode() const;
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
    void save_launcher_history();

    // Centered launcher window.
    void layout_launcher_window(HMONITOR monitor);
    void request_launcher_redraw();
    void render_launcher_window(island::ui::Renderer& renderer, float paint_dpi);
    void on_launcher_key(UINT vk);
    void on_launcher_char(wchar_t ch);
    void on_launcher_mouse_down(float x, float y);
    void on_launcher_right_click(float x, float y);
    void on_launcher_wheel(float delta, float x, float y);
    void on_launcher_focus_lost();
    void on_launcher_frame();
    void on_launcher_message(UINT message, WPARAM wparam, LPARAM lparam);
    void start_launcher_animation(float to);
    void finish_launcher_hide();
    void restore_launcher_focus();
    int launcher_visible_rows() const;
    void ensure_launcher_selection_visible();
    void open_launcher_context_menu(int row, float x, float y);
    void close_launcher_context_menu();
    void save_layout(island::core::AppMode mode);
    void apply_settings_changes(const island::core::Settings& previous);

    // M4: Control Panel flyout, Settings window, extensions and updates.
    void init_m4();
    bool register_flyout_hotkey(const std::string& text, std::string& error);
    void unregister_flyout_hotkey();
    void toggle_control_panel();
    void open_control_panel();
    void close_control_panel();
    void layout_control_panel_window();
    void request_control_panel_redraw();
    void render_control_panel_window(island::ui::Renderer& renderer, float paint_dpi);
    void on_control_panel_key(UINT vk);
    void on_control_panel_mouse_down(float x, float y);
    void on_control_panel_mouse_move(float x, float y);
    void on_control_panel_mouse_up(float x, float y);
    void on_control_panel_focus_lost();
    void on_control_panel_wake();
    void open_settings_window();
    void close_settings_window();
    void layout_settings_window(bool initial);
    void request_settings_redraw();
    void render_settings_window(island::ui::Renderer& renderer, float paint_dpi);
    void on_settings_key(UINT vk);
    void on_settings_char(wchar_t ch);
    void on_settings_mouse_down(float x, float y);
    void on_settings_mouse_move(float x, float y);
    void on_settings_mouse_up(float x, float y);
    void on_settings_wheel(float delta, float x, float y);
    void on_settings_message(UINT message, WPARAM wparam, LPARAM lparam);
    island::app::SettingsData build_settings_data();
    island::app::SettingsActions make_settings_actions();
    std::vector<std::string> list_theme_names();
    bool load_theme_by_name(const std::string& name);
    void apply_theme_to_renderers();
    void change_mode(island::core::AppMode mode);
    void apply_live_settings(const island::core::Settings& previous);
    void scan_extensions(bool reload_runtimes);
    void reload_extension_runtimes();
    void unload_extension_runtimes();
    island::app::ExtensionTile extension_tile(const std::string& id);
    void on_extensions_wake();
    void start_update_check();
    void start_update_download();
    void on_update_ready();
    std::wstring pick_extension_source();
    std::wstring pick_save_zip();
    std::wstring pick_open_zip();
    void redraw_all_windows();

    void update_hit_region();
    island::ui::RectF overlay_panel_rect(const island::shell::SurfaceLayout& surface);
    void render_edit_slots(island::ui::Renderer& renderer,
                           const island::shell::SurfaceLayout& surface,
                           const island::components::ViewStyle& style);
    island::ui::RectF edit_toolbar_rect(const island::shell::SurfaceLayout& surface) const;
    void render_edit_toolbar(island::ui::Renderer& renderer,
                             const island::shell::SurfaceLayout& surface,
                             const island::components::ViewStyle& style);
    void handle_edit_toolbar_click(float x, float y);
    std::wstring slot_title(const std::string& id) const;
    void normalize_layout_order(island::core::Layout& layout) const;
    void settings_after_layout(bool bar_changed);
    PreviewGeom preview_geometry(const island::ui::RectF& rect, island::ui::Renderer& renderer);
    void ensure_settings_preview_backdrop();
    void render_layout_preview(island::ui::Renderer& renderer, const island::ui::RectF& rect);
    void render_notification(island::ui::Renderer& renderer, const island::ui::RectF& content,
                             const island::components::ViewStyle& style);
    void render_notes(island::ui::Renderer& renderer, const island::ui::RectF& content,
                      const island::components::ViewStyle& style);
    void open_notes();
    void close_notes();

    struct RowSlot {
        std::string id;
        island::components::Component* component = nullptr;
        island::ui::RectF rect;
        bool separator = false;
        bool icon_only = false;
    };
    /// One-line row of enabled components, packed to their content width with equal gaps.
    /// The optional renderer is used for text measuring (preview strip); default is the
    /// surface window renderer.
    std::vector<RowSlot> row_slots(const island::shell::SurfaceLayout& surface,
                                   island::ui::Renderer* renderer = nullptr);
    float row_content_width(island::ui::Renderer* renderer = nullptr);

    // Card below the line: notification or notes flyout. closing_card_ keeps the last card's
    // content drawn while its close animation shrinks the card into the line.
    enum class CardKind {
        None,
        Notification,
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
    bool launcher_capture_excluded_ = false;
    bool backdrop_primed_ = false;
    bool backdrop_fresh_ = false;
    bool launcher_backdrop_primed_ = false;
    bool launcher_backdrop_fresh_ = false;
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

    std::unique_ptr<island::ui::Window> control_panel_window_;
    HWND control_panel_hwnd_ = nullptr;
    bool control_panel_shown_ = false;
    bool control_panel_focus_guard_ = false;
    bool control_panel_dismissed_by_click_ = false;
    float control_panel_dpi_ = 96.0f;
    int control_panel_x_ = 0;
    int control_panel_y_ = 0;
    int control_panel_width_px_ = 0;
    int control_panel_height_px_ = 0;
    bool control_panel_capture_excluded_ = false;
    bool control_panel_backdrop_primed_ = false;
    bool control_panel_backdrop_fresh_ = false;
    island::app::ControlPanel control_panel_;
    bool flyout_hotkey_registered_ = false;
    std::string registered_flyout_text_;

    std::unique_ptr<island::ui::Window> settings_window_;
    HWND settings_hwnd_ = nullptr;
    bool settings_shown_ = false;
    bool settings_placed_ = false;
    float settings_dpi_ = 96.0f;
    int settings_x_ = 0;
    int settings_y_ = 0;
    int settings_width_px_ = 0;
    int settings_height_px_ = 0;
    // Synthetic wallpaper-like backdrop for the Settings preview strip. The Settings window is
    // opaque and not capture-excluded, so its preview does not use the live desktop.
    island::platform::ScreenCapture settings_preview_backdrop_;
    int settings_preview_backdrop_width_ = 0;
    int settings_preview_backdrop_height_ = 0;
    bool settings_preview_backdrop_dark_ = false;
    float settings_preview_backdrop_dpi_ = 0.0f;
    island::app::SettingsWindow settings_ui_;
    std::wstring extension_message_;
    std::wstring profile_message_;

    std::unique_ptr<island::widgets::ExtensionManager> extensions_;
    struct ExtensionRuntimeEntry {
        std::string id;
        std::unique_ptr<island::widgets::ExtensionRuntime> runtime;
        std::map<std::string, bool> granted; // permission -> granted
    };
    std::vector<ExtensionRuntimeEntry> extension_runtimes_;

    struct UpdateState {
        island::app::UpdateView::Status status = island::app::UpdateView::Status::Idle;
        std::wstring message;
        island::widgets::ReleaseInfo release;
        bool has_release = false;
        bool downloading = false;
        std::wstring downloaded_file;
    };
    UpdateState update_;
    struct UpdateJob {
        std::mutex mutex;
        bool download = false;
        bool done = false;
        bool ok = false;
        std::string error;
        island::widgets::ReleaseInfo release;
        std::filesystem::path file;
    };
    std::shared_ptr<UpdateJob> update_job_;
    std::thread update_thread_;

    std::unique_ptr<island::ui::Window> launcher_window_;
    HWND launcher_hwnd_ = nullptr;
    bool launcher_shown_ = false;
    bool launcher_focus_guard_ = false;
    bool launcher_dismissed_by_click_ = false;
    float launcher_dpi_ = 96.0f;
    int launcher_x_ = 0;
    int launcher_y_ = 0;
    int launcher_width_px_ = 0;
    int launcher_height_px_ = 0;
    HWND launcher_previous_foreground_ = nullptr;
    double launcher_anim_start_ = 0.0;
    double launcher_anim_duration_ = 0.0;
    float launcher_anim_from_ = 0.0f;
    float launcher_anim_to_ = 0.0f;
    float launcher_anim_ = 0.0f;

    std::shared_ptr<std::atomic<bool>> alive_;
    std::vector<ComponentEntry> components_;
    std::string focused_id_;
    std::string settings_selected_slot_;
    std::vector<std::pair<std::string, island::ui::RectF>> edit_toolbar_hits_;

    bool edit_mode_ = false;
    bool notification_active_ = false;
    uint64_t notification_until_ms_ = 0;
    std::wstring notification_title_;
    std::wstring notification_body_;

    bool launcher_open_ = false;
    bool notes_open_ = false;
    CardKind closing_card_ = CardKind::None;
    std::wstring launcher_query_;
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
    int launcher_scroll_ = 0;
    bool launcher_menu_open_ = false;
    int launcher_menu_row_ = -1;
    float launcher_menu_x_ = 0.0f;
    float launcher_menu_y_ = 0.0f;
    struct LauncherRowHit {
        island::ui::RectF rect;
        int row = 0;
    };
    struct LauncherMenuItemHit {
        island::ui::RectF rect;
        std::size_t action = 0;
    };
    std::vector<LauncherRowHit> launcher_row_hits_;
    std::vector<LauncherMenuItemHit> launcher_menu_hits_;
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
    island::ui::RectF drag_initial_rect_{};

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
    callbacks.key_down = [this](UINT vk) {
        if (launcher_open_) {
            on_launcher_key(vk);
        } else {
            on_key(vk);
        }
    };
    callbacks.character = [this](wchar_t ch) {
        if (launcher_open_) {
            on_launcher_char(ch);
        } else {
            on_char(ch);
        }
    };
    callbacks.mouse_down = [this](float x, float y) { on_mouse_down(x, y); };
    callbacks.mouse_move = [this](float x, float y) { on_mouse_move(x, y); };
    callbacks.mouse_up = [this](float x, float y) { on_mouse_up(x, y); };
    callbacks.tick = [this] { on_frame(); };
    callbacks.message = [this](UINT message, WPARAM wparam, LPARAM lparam) {
        on_message(message, wparam, lparam);
    };
    window_->set_callbacks(std::move(callbacks));

    launcher_window_ = island::ui::Window::create(instance_, kLauncherWindowClass,
                                                  L"dynamic-island launcher", *gfx_, error);
    if (launcher_window_ == nullptr) {
        spdlog::critical("launcher window creation failed: {}", error);
        window_.reset();
        hwnd_ = nullptr;
        gfx_.reset();
        island::core::shutdown_logging();
        return 1;
    }
    launcher_hwnd_ = launcher_window_->hwnd();
    launcher_dpi_ = launcher_window_->dpi();
    launcher_window_->renderer()->set_font_family(to_wide(theme_.typography.family));
    island::ui::Window::Callbacks launcher_callbacks;
    launcher_callbacks.prepare = [this] {
        if (launcher_backdrop_fresh_) {
            launcher_backdrop_fresh_ = false;
            return;
        }
        update_launcher_backdrop();
    };
    launcher_callbacks.paint = [this](island::ui::Renderer& renderer, float paint_dpi) {
        render_launcher_window(renderer, paint_dpi);
    };
    launcher_callbacks.key_down = [this](UINT vk) { on_launcher_key(vk); };
    launcher_callbacks.character = [this](wchar_t ch) { on_launcher_char(ch); };
    launcher_callbacks.mouse_down = [this](float x, float y) { on_launcher_mouse_down(x, y); };
    launcher_callbacks.right_click = [this](float x, float y) { on_launcher_right_click(x, y); };
    launcher_callbacks.mouse_wheel = [this](float delta, float x, float y) {
        on_launcher_wheel(delta, x, y);
    };
    launcher_callbacks.focus_lost = [this] { on_launcher_focus_lost(); };
    launcher_callbacks.tick = [this] { on_launcher_frame(); };
    launcher_callbacks.message = [this](UINT message, WPARAM wparam, LPARAM lparam) {
        on_launcher_message(message, wparam, lparam);
    };
    launcher_window_->set_callbacks(std::move(launcher_callbacks));

    create_components();
    sync_components();
    init_m4();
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
    if (options_.start_control_panel) {
        open_control_panel();
    }
    if (options_.start_settings) {
        open_settings_window();
    }
    if (options_.start_launcher) {
        open_launcher();
        if (!options_.launcher_query.empty()) {
            launcher_query_ = options_.launcher_query;
            launcher_selected_ = 0;
            launcher_scroll_ = 0;
            update_launcher_matches();
            request_launcher_redraw();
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
    unregister_flyout_hotkey();
    unload_extension_runtimes();
    if (update_thread_.joinable()) {
        update_thread_.join();
    }
    for (ComponentEntry& entry : components_) {
        if (entry.started && entry.component) {
            entry.component->stop();
        }
        entry.started = false;
    }
    components_.clear();
    remove_app_bar();
    settings_window_.reset();
    settings_hwnd_ = nullptr;
    control_panel_window_.reset();
    control_panel_hwnd_ = nullptr;
    launcher_window_.reset();
    launcher_hwnd_ = nullptr;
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
    add(std::make_unique<ControlPanelComponent>());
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
            const auto options = settings_.component_options.find(entry.id);
            if (options != settings_.component_options.end()) {
                services.options = options->second;
            }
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
    if ((launcher_open_ || launcher_shown_) && !settings_.component_enabled("launcher")) {
        close_launcher();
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
    input.use_anchor = kind == CardKind::Notes;
    if (input.use_anchor) {
        input.anchor_x = card_anchor_x(kind);
    }
    if (is_island_like(settings_.mode)) {
        input.content_width = row_content_width();
        if (edit_mode_) {
            // Edit mode shows the packed row with room for the selection outline and resize
            // handles.
            input.content_width = std::max(row_content_width() + 24.0f, 620.0f);
        }
    }
    input.notes = notes_open_;
    input.island_radius = effective_theme_.radius.island;
    input.card_radius = effective_theme_.radius.card;
    input.panel_radius = effective_theme_.radius.panel;
    input.bar_height = layout_for(settings_.mode).bar_height;
    input.bar_padding = layout_for(settings_.mode).bar_padding;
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
    const float extra = (settings_.performance_overlay ? kOverlayExtraHeight : 0.0f) +
                        (edit_mode_ ? kEditToolbarExtraHeight : 0.0f);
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
    if (settings_.theme_variant == "dark") {
        dark_variant_ = true;
    } else if (settings_.theme_variant == "light") {
        dark_variant_ = false;
    }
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
    if (settings_.glass_strength >= 0.0f) {
        effective_theme_.glass.strength = std::clamp(settings_.glass_strength, 0.0f, 1.0f);
    }
    island::ui::Window* windows[] = {window_.get(), launcher_window_.get(),
                                     control_panel_window_.get(), settings_window_.get()};
    for (island::ui::Window* w : windows) {
        if (w != nullptr && w->renderer() != nullptr) {
            w->renderer()->invalidate_text_cache();
        }
    }
}

void App::apply_capture_exclusion() {
    if (hwnd_ == nullptr || gfx_ == nullptr) {
        return;
    }
    auto reset_backdrops = [this] {
        backdrop_primed_ = false;
        backdrop_fresh_ = false;
        launcher_backdrop_primed_ = false;
        launcher_backdrop_fresh_ = false;
        control_panel_backdrop_primed_ = false;
        control_panel_backdrop_fresh_ = false;
        island::ui::Window* windows[] = {window_.get(), launcher_window_.get(),
                                         control_panel_window_.get(), settings_window_.get()};
        for (island::ui::Window* w : windows) {
            if (w != nullptr && w->renderer() != nullptr) {
                w->renderer()->clear_backdrop();
            }
        }
    };
    if (settings_.glass_mode == island::core::GlassMode::Off) {
        if (capture_excluded_ || launcher_capture_excluded_ || control_panel_capture_excluded_ ||
            desktop_capture_.active()) {
            for (HWND handle : {hwnd_, launcher_hwnd_, control_panel_hwnd_}) {
                if (handle != nullptr) {
                    SetWindowDisplayAffinity(handle, WDA_NONE);
                }
            }
            desktop_capture_.stop();
            capture_excluded_ = false;
            launcher_capture_excluded_ = false;
            control_panel_capture_excluded_ = false;
            reset_backdrops();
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
    auto exclude_extra = [](HWND handle, bool& flag, const char* name) {
        if (handle == nullptr || flag) {
            return;
        }
        flag = island::platform::exclude_window_from_capture(handle);
        if (!flag) {
            spdlog::warn("{} window capture exclusion failed; its glass uses a flat tint", name);
        }
    };
    exclude_extra(launcher_hwnd_, launcher_capture_excluded_, "launcher");
    exclude_extra(control_panel_hwnd_, control_panel_capture_excluded_, "control panel");
    if (!desktop_capture_.active()) {
        std::string capture_error;
        if (desktop_capture_.start(gfx_->d3d_device(),
                                   MonitorFromWindow(hwnd_, MONITOR_DEFAULTTONEAREST),
                                   capture_error)) {
            backdrop_primed_ = false;
            launcher_backdrop_primed_ = false;
            control_panel_backdrop_primed_ = false;
            started = true;
            spdlog::info("live glass backdrop capture active");
        } else {
            for (HWND handle : {hwnd_, launcher_hwnd_, control_panel_hwnd_}) {
                if (handle != nullptr) {
                    SetWindowDisplayAffinity(handle, WDA_NONE);
                }
            }
            capture_excluded_ = false;
            launcher_capture_excluded_ = false;
            control_panel_capture_excluded_ = false;
            reset_backdrops();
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

island::core::GlassMode App::main_surface_glass_mode() const {
    // Bar mode uses plain blur in Liquid Glass mode: the wide strip skips the liquid edge
    // refraction and bright rim (D-045). Island and pill keep Liquid Glass.
    if (settings_.mode == island::core::AppMode::Bar &&
        settings_.glass_mode == island::core::GlassMode::Liquid) {
        return island::core::GlassMode::Blur;
    }
    return settings_.glass_mode;
}

int App::glass_pad_px(const island::core::Theme& theme, float window_dpi) const {
    return island::ui::glass_backdrop_pad_px(
        theme, settings_.glass_mode, island::ui::liquid_glass_max_radius_dip(theme), window_dpi);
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
    update_backdrops_live();
    const double now = now_seconds();
    const bool desktop_static = now - last_glass_frame_seconds_ > kGlassStaticSeconds;
    set_glass_timer_interval(desktop_static ? kGlassSlowTimerMs : kGlassFastTimerMs);
}

bool App::update_backdrop() {
    if (window_ == nullptr) {
        return false;
    }
    return update_backdrop_for(*window_, hwnd_, window_x_, window_y_, backdrop_primed_, dpi_);
}

bool App::update_launcher_backdrop() {
    if (launcher_window_ == nullptr) {
        return false;
    }
    if (!launcher_capture_excluded_) {
        if (launcher_window_->renderer() != nullptr) {
            launcher_window_->renderer()->clear_backdrop();
        }
        return false;
    }
    return update_backdrop_for(*launcher_window_, launcher_hwnd_, launcher_x_, launcher_y_,
                               launcher_backdrop_primed_, launcher_dpi_);
}

std::vector<App::BackdropTarget> App::backdrop_targets() {
    std::vector<BackdropTarget> targets;
    if (window_ != nullptr) {
        targets.push_back({window_.get(), hwnd_, window_x_, window_y_, dpi_, &backdrop_primed_,
                           &backdrop_fresh_, &capture_excluded_, true});
    }
    if (launcher_window_ != nullptr) {
        targets.push_back({launcher_window_.get(), launcher_hwnd_, launcher_x_, launcher_y_,
                           launcher_dpi_, &launcher_backdrop_primed_, &launcher_backdrop_fresh_,
                           &launcher_capture_excluded_, launcher_shown_});
    }
    if (control_panel_window_ != nullptr) {
        targets.push_back({control_panel_window_.get(), control_panel_hwnd_, control_panel_x_,
                           control_panel_y_, control_panel_dpi_, &control_panel_backdrop_primed_,
                           &control_panel_backdrop_fresh_, &control_panel_capture_excluded_,
                           control_panel_shown_});
    }
    return targets;
}

void App::update_backdrops_live() {
    const std::vector<BackdropTarget> targets = backdrop_targets();
    const std::size_t count = std::min<std::size_t>(targets.size(), 4);
    BackdropJob jobs[4];
    bool active_job[4] = {false, false, false, false};
    for (std::size_t i = 0; i < count; ++i) {
        const BackdropTarget& target = targets[i];
        if (!target.visible || target.window->animating()) {
            continue;
        }
        if (!*target.excluded) {
            if (target.window->renderer() != nullptr) {
                target.window->renderer()->clear_backdrop();
            }
            continue;
        }
        active_job[i] = prepare_backdrop(*target.window, target.hwnd, target.x, target.y,
                                         *target.primed, target.dpi, jobs[i]);
    }
    // One desktop frame feeds every visible window, so all backdrops stay live together.
    std::vector<RECT> rects;
    std::vector<std::size_t> slots;
    for (std::size_t i = 0; i < count; ++i) {
        if (active_job[i]) {
            rects.push_back(jobs[i].capture_rect);
            slots.push_back(i);
        }
    }
    if (!rects.empty() && desktop_capture_.active()) {
        std::vector<island::platform::ScreenCapture> frames;
        if (desktop_capture_.capture_rects(rects, frames)) {
            for (std::size_t k = 0; k < frames.size() && k < slots.size(); ++k) {
                if (frames[k].valid()) {
                    apply_backdrop(jobs[slots[k]], frames[k]);
                }
            }
        }
    }
    for (std::size_t i = 0; i < count; ++i) {
        if (!active_job[i] || jobs[i].updated) {
            continue;
        }
        if (!desktop_capture_.active()) {
            if (jobs[i].window != nullptr && jobs[i].window->renderer() != nullptr) {
                jobs[i].window->renderer()->clear_backdrop();
            }
            continue;
        }
        if (jobs[i].primed != nullptr && !*jobs[i].primed) {
            const island::platform::ScreenCapture snapshot =
                island::platform::capture_screen_rect(jobs[i].capture_rect);
            if (snapshot.valid()) {
                apply_backdrop(jobs[i], snapshot);
            }
        }
    }
    for (std::size_t i = 0; i < count; ++i) {
        if (jobs[i].updated) {
            *targets[i].fresh = true;
            targets[i].window->request_redraw();
        }
    }
}

bool App::prepare_backdrop(island::ui::Window& window, HWND hwnd, int x, int y, bool& primed,
                           float window_dpi, BackdropJob& job) {
    if (window.renderer() == nullptr || window.surface() == nullptr) {
        return false;
    }
    if (settings_.glass_mode == island::core::GlassMode::Off) {
        return false;
    }
    if (!capture_excluded_ || !desktop_capture_.active()) {
        window.renderer()->clear_backdrop();
        return false;
    }
    const island::platform::CompositionSurface* surface = window.surface();
    const RECT rect{x, y, x + surface->width_px(), y + surface->height_px()};
    const int pad = glass_pad_px(effective_theme_, window_dpi);
    const RECT padded{rect.left - pad, rect.top - pad, rect.right + pad, rect.bottom + pad};
    RECT capture_rect = padded;
    MONITORINFO monitor{};
    monitor.cbSize = sizeof(monitor);
    if (GetMonitorInfoW(MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST), &monitor)) {
        capture_rect.left = std::max(padded.left, monitor.rcMonitor.left);
        capture_rect.top = std::max(padded.top, monitor.rcMonitor.top);
        capture_rect.right = std::min(padded.right, monitor.rcMonitor.right);
        capture_rect.bottom = std::min(padded.bottom, monitor.rcMonitor.bottom);
    }
    if (capture_rect.right <= capture_rect.left || capture_rect.bottom <= capture_rect.top) {
        window.renderer()->clear_backdrop();
        return false;
    }
    job.window = &window;
    job.primed = &primed;
    job.dpi = window_dpi;
    job.pad = pad;
    job.padded = padded;
    job.capture_rect = capture_rect;
    job.updated = false;
    return true;
}

bool App::apply_backdrop(BackdropJob& job, const island::platform::ScreenCapture& raw) {
    if (job.window == nullptr || job.window->renderer() == nullptr || !raw.valid()) {
        return false;
    }
    const island::platform::ScreenCapture padded_frame = island::platform::expand_screen_capture(
        raw, job.capture_rect.left - job.padded.left, job.capture_rect.top - job.padded.top,
        job.padded.right - job.capture_rect.right, job.padded.bottom - job.capture_rect.bottom);
    if (!padded_frame.valid() ||
        !job.window->renderer()->set_backdrop(padded_frame, job.dpi, job.pad)) {
        return false;
    }
    if (job.primed != nullptr) {
        *job.primed = true;
    }
    job.updated = true;
    last_glass_frame_seconds_ = now_seconds();
    return true;
}

bool App::update_backdrop_for(island::ui::Window& window, HWND hwnd, int x, int y, bool& primed,
                              float window_dpi) {
    BackdropJob job;
    if (!prepare_backdrop(window, hwnd, x, y, primed, window_dpi, job)) {
        return false;
    }
    island::platform::ScreenCapture frame;
    if (desktop_capture_.capture_rect(job.capture_rect, frame) && apply_backdrop(job, frame)) {
        return true;
    }
    if (!desktop_capture_.active()) {
        window.renderer()->clear_backdrop();
        return false;
    }
    if (!primed) {
        const island::platform::ScreenCapture snapshot =
            island::platform::capture_screen_rect(job.capture_rect);
        if (apply_backdrop(job, snapshot)) {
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
    } else {
        focused_id_.clear();
    }
    refresh_surface(true);
    request_settings_redraw();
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
    settings_selected_slot_.clear();
    save_settings();
    update_app_bar();
    refresh_surface(false);
    request_settings_redraw();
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
                                ? layout_for(island::core::AppMode::Bar).bar_height +
                                      2.0f * layout_for(island::core::AppMode::Bar).bar_padding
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
    if (launcher_open_) {
        request_launcher_redraw();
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
    request_launcher_redraw();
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
    request_launcher_redraw();
}

void App::update_launcher_matches() {
    close_launcher_context_menu();
    launcher_rows_.clear();
    if (launcher_query_.empty()) {
        for (const std::wstring& recent : launcher_history_.recent_searches) {
            LauncherRow row;
            row.recent = true;
            row.recent_text = recent;
            launcher_rows_.push_back(std::move(row));
        }
    } else {
        const std::vector<std::size_t> matches = island::launcher::rank_entries(
            launcher_entries_, launcher_query_, launcher_history_.usage);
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
    ensure_launcher_selection_visible();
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
        launcher_scroll_ = 0;
        update_launcher_matches();
        request_launcher_redraw();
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
        request_launcher_redraw();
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
        request_launcher_redraw();
    }
}

void App::clear_launcher_history() {
    launcher_history_.clear();
    save_launcher_history();
    launcher_error_.clear();
    launcher_selected_ = 0;
    launcher_scroll_ = 0;
    update_launcher_matches();
    request_launcher_redraw();
}

void App::on_launcher_mouse_down(float x, float y) {
    if (!launcher_open_) {
        return;
    }
    if (launcher_menu_open_) {
        const int row = launcher_menu_row_;
        for (const LauncherMenuItemHit& hit : launcher_menu_hits_) {
            if (!rect_contains(hit.rect, x, y)) {
                continue;
            }
            const std::size_t action = hit.action;
            close_launcher_context_menu();
            if (row >= 0 && row < static_cast<int>(launcher_rows_.size())) {
                const LauncherRow& launcher_row = launcher_rows_[static_cast<std::size_t>(row)];
                if (!launcher_row.recent && launcher_row.entry < launcher_entries_.size()) {
                    const island::launcher::LauncherEntry& entry =
                        launcher_entries_[launcher_row.entry];
                    if (action < entry.quick_actions.size()) {
                        run_launcher_quick(entry.quick_actions[action], entry.id);
                        return;
                    }
                }
            }
            request_launcher_redraw();
            return;
        }
        // A click beside the menu closes the menu and does not run the row under it.
        close_launcher_context_menu();
        request_launcher_redraw();
        return;
    }
    if (launcher_clear_valid_ && rect_contains(launcher_clear_rect_, x, y)) {
        clear_launcher_history();
        return;
    }
    for (const LauncherRowHit& hit : launcher_row_hits_) {
        if (rect_contains(hit.rect, x, y)) {
            run_launcher_row(hit.row, false);
            return;
        }
    }
}

void App::on_launcher_right_click(float x, float y) {
    if (!launcher_open_) {
        return;
    }
    if (launcher_menu_open_) {
        close_launcher_context_menu();
        request_launcher_redraw();
    }
    for (const LauncherRowHit& hit : launcher_row_hits_) {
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
        if (entry.quick_actions.empty()) {
            return;
        }
        open_launcher_context_menu(hit.row, x + 4.0f, y + 4.0f);
        return;
    }
}

void App::on_launcher_wheel(float delta, float x, float y) {
    (void)x;
    (void)y;
    if (!launcher_open_ || launcher_menu_open_ || delta == 0.0f) {
        return;
    }
    const int count = static_cast<int>(launcher_rows_.size());
    const int visible = launcher_visible_rows();
    const int max_scroll = std::max(0, count - visible);
    if (max_scroll <= 0) {
        return;
    }
    const int step = std::max(1, static_cast<int>(std::lround(std::fabs(delta) * 3.0f)));
    const int direction = delta > 0.0f ? -1 : 1;
    const int next = std::clamp(launcher_scroll_ + direction * step, 0, max_scroll);
    if (next == launcher_scroll_) {
        return;
    }
    launcher_scroll_ = next;
    // Keep the selected row inside the visible window while the list scrolls.
    if (launcher_selected_ < launcher_scroll_) {
        launcher_selected_ = launcher_scroll_;
    }
    if (launcher_selected_ >= launcher_scroll_ + visible) {
        launcher_selected_ = launcher_scroll_ + visible - 1;
    }
    launcher_selected_ = std::clamp(launcher_selected_, 0, std::max(0, count - 1));
    request_launcher_redraw();
}

void App::open_launcher_context_menu(int row, float x, float y) {
    launcher_menu_open_ = true;
    launcher_menu_row_ = row;
    launcher_menu_x_ = x;
    launcher_menu_y_ = y;
    launcher_menu_hits_.clear();
    request_launcher_redraw();
}

void App::close_launcher_context_menu() {
    if (!launcher_menu_open_ && launcher_menu_hits_.empty()) {
        return;
    }
    launcher_menu_open_ = false;
    launcher_menu_row_ = -1;
    launcher_menu_hits_.clear();
}

int App::launcher_visible_rows() const {
    const float top = launcher_query_.empty() ? kLauncherRecentTop : kLauncherListTop;
    return std::max(1, static_cast<int>((kLauncherListBottom - top) / kLauncherRowHeight));
}

void App::ensure_launcher_selection_visible() {
    const int count = static_cast<int>(launcher_rows_.size());
    if (count <= 0) {
        launcher_scroll_ = 0;
        return;
    }
    launcher_selected_ = std::clamp(launcher_selected_, 0, count - 1);
    const int visible = launcher_visible_rows();
    const int max_scroll = std::max(0, count - visible);
    launcher_scroll_ = std::clamp(launcher_scroll_, 0, max_scroll);
    if (launcher_selected_ < launcher_scroll_) {
        launcher_scroll_ = launcher_selected_;
    }
    if (launcher_selected_ >= launcher_scroll_ + visible) {
        launcher_scroll_ = launcher_selected_ - visible + 1;
    }
}

void App::request_launcher_redraw() {
    if (launcher_window_ != nullptr && launcher_shown_) {
        launcher_window_->request_redraw();
    }
}

void App::layout_launcher_window(HMONITOR monitor) {
    if (launcher_window_ == nullptr || launcher_hwnd_ == nullptr) {
        return;
    }
    if (monitor == nullptr) {
        monitor = MonitorFromWindow(launcher_hwnd_, MONITOR_DEFAULTTONEAREST);
    }
    MONITORINFO info{};
    info.cbSize = sizeof(info);
    RECT bounds{0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN)};
    if (monitor != nullptr && GetMonitorInfoW(monitor, &info)) {
        bounds = info.rcMonitor;
    }
    const float scale = launcher_dpi_ / 96.0f;
    const int monitor_width = bounds.right - bounds.left;
    const int monitor_height = bounds.bottom - bounds.top;
    int width_px = std::max(1, static_cast<int>(std::lround(kLauncherWidth * scale)));
    int height_px = std::max(1, static_cast<int>(std::lround(kLauncherHeight * scale)));
    width_px = std::min(width_px, std::max(1, monitor_width));
    height_px = std::min(height_px, std::max(1, monitor_height));
    const int x = bounds.left + (monitor_width - width_px) / 2;
    const int y = bounds.top + (monitor_height - height_px) / 2;
    const bool resized = width_px != launcher_width_px_ || height_px != launcher_height_px_;
    launcher_x_ = x;
    launcher_y_ = y;
    launcher_width_px_ = width_px;
    launcher_height_px_ = height_px;
    SetWindowPos(launcher_hwnd_, nullptr, x, y, width_px, height_px, SWP_NOZORDER | SWP_NOACTIVATE);
    launcher_window_->configure_surface(width_px, height_px, launcher_dpi_);
    if (resized) {
        launcher_backdrop_primed_ = false;
        launcher_backdrop_fresh_ = false;
    }
    if (launcher_shown_) {
        request_launcher_redraw();
    }
}

void App::start_launcher_animation(float to) {
    launcher_anim_from_ = launcher_anim_;
    launcher_anim_to_ = to;
    if (launcher_window_ == nullptr) {
        launcher_anim_ = to;
        if (to <= 0.0f) {
            finish_launcher_hide();
        }
        return;
    }
    if (std::fabs(launcher_anim_from_ - to) < 0.001f || !animations_on_) {
        launcher_anim_ = to;
        if (launcher_window_->animating()) {
            launcher_window_->set_animating(false);
        }
        if (to <= 0.0f) {
            finish_launcher_hide();
        } else {
            request_launcher_redraw();
        }
        return;
    }
    // Fade and a slight scale: the theme's medium motion, clamped to a visible range.
    const float motion_ms =
        std::clamp(static_cast<float>(effective_theme_.motion.medium_ms), 160.0f, 280.0f);
    launcher_anim_duration_ = static_cast<double>(motion_ms) / 1000.0;
    launcher_anim_start_ = now_seconds();
    launcher_window_->set_animating(true);
    request_launcher_redraw();
}

void App::finish_launcher_hide() {
    launcher_shown_ = false;
    launcher_focus_guard_ = false;
    launcher_anim_ = 0.0f;
    close_launcher_context_menu();
    launcher_row_hits_.clear();
    launcher_clear_valid_ = false;
    launcher_dismissed_by_click_ = false;
    // Return focus only when the launcher still owns it. After a click outside, the clicked
    // window keeps focus instead of jumping back to the window that was active before.
    const bool was_foreground =
        launcher_hwnd_ != nullptr && GetForegroundWindow() == launcher_hwnd_;
    if (launcher_window_ != nullptr) {
        launcher_window_->hide();
    }
    if (was_foreground) {
        restore_launcher_focus();
    } else {
        launcher_previous_foreground_ = nullptr;
    }
}

void App::restore_launcher_focus() {
    const HWND previous = launcher_previous_foreground_;
    launcher_previous_foreground_ = nullptr;
    if (previous == nullptr || !IsWindow(previous)) {
        return;
    }
    const HWND foreground = GetForegroundWindow();
    if (foreground != nullptr && foreground != launcher_hwnd_ && foreground != hwnd_) {
        return; // Another window already took focus (for example a launched app).
    }
    const DWORD foreground_thread =
        foreground != nullptr ? GetWindowThreadProcessId(foreground, nullptr) : 0;
    const DWORD own_thread = GetCurrentThreadId();
    bool attached = false;
    if (foreground_thread != 0 && foreground_thread != own_thread) {
        attached = AttachThreadInput(own_thread, foreground_thread, TRUE) != FALSE;
    }
    SetForegroundWindow(previous);
    if (attached) {
        AttachThreadInput(own_thread, foreground_thread, FALSE);
    }
}

void App::on_launcher_frame() {
    if (launcher_window_ == nullptr) {
        return;
    }
    const float progress =
        launcher_anim_duration_ > 0.0
            ? static_cast<float>((now_seconds() - launcher_anim_start_) / launcher_anim_duration_)
            : 1.0f;
    if (progress >= 1.0f) {
        launcher_anim_ = launcher_anim_to_;
        launcher_window_->set_animating(false);
        if (launcher_anim_to_ <= 0.0f) {
            finish_launcher_hide();
            return;
        }
        request_launcher_redraw();
        return;
    }
    // Quadratic ease-out fades the window in gradually instead of flashing it on at once.
    const float t = 1.0f - (1.0f - progress) * (1.0f - progress);
    launcher_anim_ = launcher_anim_from_ + (launcher_anim_to_ - launcher_anim_from_) * t;
    request_launcher_redraw();
}

void App::on_launcher_focus_lost() {
    if (!launcher_open_ || !launcher_shown_ || !launcher_focus_guard_) {
        return;
    }
    launcher_focus_guard_ = false;
    launcher_dismissed_by_click_ = true;
    close_launcher();
}

void App::on_launcher_key(UINT vk) {
    if (!launcher_open_) {
        return;
    }
    if (launcher_menu_open_) {
        if (vk == VK_ESCAPE) {
            close_launcher_context_menu();
            request_launcher_redraw();
            return;
        }
        close_launcher_context_menu();
        request_launcher_redraw();
    }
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
            ensure_launcher_selection_visible();
            request_launcher_redraw();
        }
        return;
    case VK_DOWN:
        if (!launcher_rows_.empty()) {
            launcher_selected_ =
                std::min(static_cast<int>(launcher_rows_.size()) - 1, launcher_selected_ + 1);
            ensure_launcher_selection_visible();
            request_launcher_redraw();
        }
        return;
    default:
        return; // keys reach the query through WM_CHAR; shortcuts are off while open
    }
}

void App::on_launcher_char(wchar_t ch) {
    if (!launcher_open_) {
        return;
    }
    if (launcher_menu_open_) {
        close_launcher_context_menu();
    }
    if (ch == L'\b') {
        if (!launcher_query_.empty()) {
            launcher_query_.pop_back();
            launcher_error_.clear();
            launcher_selected_ = 0;
            launcher_scroll_ = 0;
            update_launcher_matches();
            request_launcher_redraw();
        }
    } else if (ch >= 32) {
        launcher_query_.push_back(ch);
        launcher_error_.clear();
        launcher_selected_ = 0;
        launcher_scroll_ = 0;
        update_launcher_matches();
        request_launcher_redraw();
    }
}

void App::on_launcher_message(UINT message, WPARAM wparam, LPARAM lparam) {
    (void)lparam;
    if (message == WM_DPICHANGED) {
        const UINT dpi = HIWORD(wparam);
        if (dpi > 0) {
            launcher_dpi_ = static_cast<float>(dpi);
        }
        if (launcher_window_ != nullptr && launcher_window_->renderer() != nullptr) {
            launcher_window_->renderer()->clear_backdrop();
            launcher_window_->renderer()->invalidate_text_cache();
        }
        launcher_backdrop_primed_ = false;
        launcher_backdrop_fresh_ = false;
        if (launcher_shown_) {
            layout_launcher_window(MonitorFromWindow(launcher_hwnd_, MONITOR_DEFAULTTONEAREST));
        }
    }
}

void App::open_launcher() {
    const HWND foreground = GetForegroundWindow();
    if (foreground != nullptr && foreground != launcher_hwnd_) {
        // A reopen during the close animation keeps the saved window: the launcher itself is
        // still the foreground window then.
        if (foreground != hwnd_ || !launcher_shown_ || launcher_previous_foreground_ == nullptr) {
            launcher_previous_foreground_ = foreground;
        }
    }
    HMONITOR monitor =
        foreground != nullptr ? MonitorFromWindow(foreground, MONITOR_DEFAULTTONULL) : nullptr;
    if (monitor == nullptr) {
        monitor = MonitorFromPoint(POINT{0, 0}, MONITOR_DEFAULTTOPRIMARY);
    }
    const UINT foreground_dpi = foreground != nullptr ? GetDpiForWindow(foreground) : 0;
    launcher_dpi_ = foreground_dpi > 0 ? static_cast<float>(foreground_dpi) : dpi_;

    launcher_open_ = true;
    launcher_focus_guard_ = false;
    launcher_dismissed_by_click_ = false;
    close_launcher_context_menu();
    notes_open_ = false;
    launcher_query_.clear();
    launcher_error_.clear();
    launcher_selected_ = 0;
    launcher_scroll_ = 0;
    notification_active_ = false;
    if (launcher_apps_refreshed_ms_ == 0 ||
        GetTickCount64() - launcher_apps_refreshed_ms_ > 60000) {
        start_launcher_app_scan();
    }
    refresh_launcher_entries();
    start_launcher_file_scan();
    refresh_surface(false);
    if (launcher_window_ == nullptr || launcher_hwnd_ == nullptr) {
        launcher_open_ = false;
        return;
    }
    if (settings_.glass_mode != island::core::GlassMode::Off && !launcher_capture_excluded_) {
        launcher_capture_excluded_ = island::platform::exclude_window_from_capture(launcher_hwnd_);
    }
    launcher_backdrop_primed_ = false;
    launcher_backdrop_fresh_ = false;
    if (launcher_window_->renderer() != nullptr) {
        launcher_window_->renderer()->clear_backdrop();
    }
    layout_launcher_window(monitor);
    launcher_shown_ = true;
    launcher_window_->show(launcher_x_, launcher_y_, launcher_width_px_, launcher_height_px_);
    launcher_anim_ = 0.0f;
    start_launcher_animation(1.0f);
    launcher_window_->focus();
    launcher_focus_guard_ = true;
    request_launcher_redraw();
}

void App::close_launcher() {
    if (!launcher_open_) {
        return;
    }
    launcher_open_ = false;
    launcher_focus_guard_ = false;
    close_launcher_context_menu();
    // Keep the query until the close animation ends so the window fades with its content;
    // open_launcher clears it for the next open.
    start_launcher_animation(0.0f);
}

App::CardKind App::card_kind() const {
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
    if (launcher_open_ || launcher_shown_) {
        close_launcher();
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
    if (edit_mode_) {
        add(edit_toolbar_rect(surface));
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
    const float top = surface.height + 6.0f + (edit_mode_ ? kEditToolbarExtraHeight : 0.0f);
    return island::ui::RectF{panel_left, top, panel_left + panel_width, top + 42.0f};
}

island::ui::RectF App::edit_toolbar_rect(const island::shell::SurfaceLayout& surface) const {
    const float width = std::clamp(surface.width - 16.0f, 600.0f, 780.0f);
    float left = is_island_like(settings_.mode) ? surface.main.left + 8.0f : 8.0f;
    left = std::clamp(left, 8.0f, std::max(8.0f, surface.width - 8.0f - width));
    const float top = surface.height + 6.0f;
    return island::ui::RectF{left, top, left + width, top + kEditToolbarHeight};
}

std::wstring App::slot_title(const std::string& id) const {
    static const std::map<std::string, const wchar_t*> titles = {
        {"clock", L"Clock"},           {"weather", L"Weather"},
        {"sysmon", L"System monitor"}, {"volume", L"Volume"},
        {"battery", L"Battery"},       {"notes", L"Notes"},
        {"timers", L"Timers"},         {"worldclock", L"World clock"},
        {"media", L"Media"},           {"controlpanel", L"Control Panel"},
        {"launcher", L"Launcher"},     {"layout", L"Layout"},
    };
    const auto it = titles.find(id);
    if (it != titles.end()) {
        return it->second;
    }
    if (id.rfind("separator", 0) == 0) {
        return L"Separator";
    }
    return to_wide(id);
}

void App::normalize_layout_order(island::core::Layout& layout) const {
    for (std::size_t i = 0; i < layout.slots.size(); ++i) {
        layout.slots[i].x = 8.0f + static_cast<float>(i) * 1000.0f;
    }
    island::core::arrange_layout_row(layout);
}

void App::settings_after_layout(bool bar_changed) {
    save_layout(settings_.mode);
    if (bar_changed) {
        update_app_bar();
    }
    refresh_surface(true);
    request_settings_redraw();
    if (control_panel_shown_) {
        request_control_panel_redraw();
    }
}

PreviewGeom App::preview_geometry(const island::ui::RectF& rect, island::ui::Renderer& renderer) {
    PreviewGeom geom;
    const island::core::Layout& layout = layout_for(settings_.mode);
    const bool island_like = is_island_like(settings_.mode);
    geom.island_like = island_like;
    float width = 0.0f;
    float height = 0.0f;
    float bar_pad = 0.0f;
    if (island_like) {
        width = std::max(island::shell::kIslandCompactWidth, row_content_width(&renderer));
        height = island::shell::kIslandCompactHeight;
    } else {
        // The bar preview keeps the real bar width when it fits the strip. A narrow strip
        // scales a wider row down so the left and right groups never overlap.
        bar_pad = std::clamp(layout.bar_padding, 0.0f, island::core::kMaxBarPadding);
        height = std::clamp(layout.bar_height, island::core::kMinBarHeight,
                            island::core::kMaxBarHeight) +
                 2.0f * bar_pad;
        island::components::ViewStyle base_style{effective_theme_, dark_variant_, dpi_};
        base_style.icon_size = layout.icon_size;
        base_style.text_size = layout.text_size;
        const float gap =
            std::clamp(layout.row_gap, island::core::kMinRowGap, island::core::kMaxRowGap);
        const float side = island::shell::kRowSidePad;
        const bool split = layout.row_align == "left";
        float left_total = 0.0f;
        float right_total = 0.0f;
        int left_count = 0;
        int right_count = 0;
        for (const island::core::LayoutSlot& slot : layout.slots) {
            if (slot.hidden) {
                continue;
            }
            float slot_w = 16.0f;
            if (!slot.separator) {
                island::components::Component* c = component(slot.id);
                if (c == nullptr || !settings_.component_enabled(slot.id)) {
                    continue;
                }
                island::components::ViewStyle item_style = base_style;
                item_style.icon_only = slot.icon_only;
                slot_w = island::components::chip_width(renderer, c->snapshot(), true, item_style);
                if (slot.icon_only) {
                    slot_w = std::max(slot_w, 24.0f);
                }
                slot_w = std::max(slot_w, slot.min_width);
            }
            if (split && slot.anchor_right) {
                right_total += slot_w;
                ++right_count;
            } else {
                left_total += slot_w;
                ++left_count;
            }
        }
        float natural = 2.0f * side + left_total + right_total;
        int items = left_count + right_count;
        if (split) {
            items +=
                (left_count > 0 ? left_count - 1 : 0) + (right_count > 0 ? right_count - 1 : 0);
        } else if (items > 0) {
            items -= 1;
        }
        natural += gap * static_cast<float>(std::max(0, items));
        width = std::max({200.0f, rect.width(), natural});
    }
    island::shell::SurfaceLayout surface;
    surface.width = width;
    surface.height = height;
    surface.main = island_like ? island::ui::RectF{0.0f, 0.0f, width, height}
                               : island::ui::RectF{0.0f, bar_pad, width, height - bar_pad};
    surface.main_radius = island_like ? effective_theme_.radius.island : 0.0f;
    geom.surface = surface;
    const float scale = std::min(
        {1.0f, std::max(1.0f, rect.width()) / width, std::max(1.0f, rect.height()) / height});
    geom.scale = std::max(0.05f, scale);
    geom.off_x = (rect.width() - width * geom.scale) * 0.5f;
    geom.off_y = (rect.height() - height * geom.scale) * 0.5f;
    const island::ui::PointF c = rect.center();
    geom.draw_x = c.x + (rect.left + geom.off_x - c.x) / geom.scale;
    geom.draw_y = c.y + (rect.top + geom.off_y - c.y) / geom.scale;
    return geom;
}

void App::ensure_settings_preview_backdrop() {
    const int width = std::max(1, settings_width_px_);
    const int height = std::max(1, settings_height_px_);
    const bool dark = dark_variant_;
    const float dpi = settings_dpi_ > 0.0f ? settings_dpi_ : 96.0f;
    if (settings_preview_backdrop_.valid() && settings_preview_backdrop_width_ == width &&
        settings_preview_backdrop_height_ == height && settings_preview_backdrop_dark_ == dark &&
        settings_preview_backdrop_dpi_ == dpi) {
        return;
    }
    island::platform::ScreenCapture capture;
    capture.width = width;
    capture.height = height;
    capture.bgra.resize(static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * 4);
    const float inv_w = 1.0f / static_cast<float>(std::max(1, width - 1));
    const float inv_h = 1.0f / static_cast<float>(std::max(1, height - 1));
    for (int y = 0; y < height; ++y) {
        const float v = static_cast<float>(y) * inv_h;
        for (int x = 0; x < width; ++x) {
            const float u = static_cast<float>(x) * inv_w;
            // Diagonal colour sweep plus two soft glows and a bright band, so blur and the
            // liquid bevel have real structure to sample.
            const float sweep = std::clamp(0.55f * u + 0.45f * v, 0.0f, 1.0f);
            float r = 0.0f;
            float g = 0.0f;
            float b = 0.0f;
            if (dark) {
                r = 0.05f + 0.24f * sweep;
                g = 0.10f + 0.10f * sweep;
                b = 0.28f + 0.22f * sweep;
            } else {
                r = 0.66f + 0.30f * sweep;
                g = 0.80f + 0.08f * sweep;
                b = 0.98f - 0.16f * sweep;
            }
            const float d1 = (u - 0.24f) * (u - 0.24f) + (v - 0.32f) * (v - 0.32f);
            const float glow1 = std::exp(-d1 * 18.0f);
            const float d2 = (u - 0.78f) * (u - 0.78f) + (v - 0.70f) * (v - 0.70f);
            const float glow2 = std::exp(-d2 * 16.0f);
            const float band = std::exp(-std::pow((u * 1.6f + v * 0.9f - 0.85f) * 4.0f, 2.0f));
            if (dark) {
                r += 0.10f * glow1 + 0.34f * glow2 + 0.16f * band;
                g += 0.32f * glow1 + 0.14f * glow2 + 0.18f * band;
                b += 0.55f * glow1 + 0.30f * glow2 + 0.22f * band;
            } else {
                r += 0.10f * glow1 - 0.10f * glow2 + 0.08f * band;
                g += 0.14f * glow1 - 0.18f * glow2 + 0.08f * band;
                b += 0.04f * glow1 - 0.24f * glow2 + 0.04f * band;
            }
            const std::size_t i = (static_cast<std::size_t>(y) * static_cast<std::size_t>(width) +
                                   static_cast<std::size_t>(x)) *
                                  4;
            capture.bgra[i + 0] =
                static_cast<std::uint8_t>(std::lround(std::clamp(b, 0.0f, 1.0f) * 255.0f));
            capture.bgra[i + 1] =
                static_cast<std::uint8_t>(std::lround(std::clamp(g, 0.0f, 1.0f) * 255.0f));
            capture.bgra[i + 2] =
                static_cast<std::uint8_t>(std::lround(std::clamp(r, 0.0f, 1.0f) * 255.0f));
            capture.bgra[i + 3] = 255;
        }
    }
    settings_preview_backdrop_ = std::move(capture);
    settings_preview_backdrop_width_ = width;
    settings_preview_backdrop_height_ = height;
    settings_preview_backdrop_dark_ = dark;
    settings_preview_backdrop_dpi_ = dpi;
}

void App::render_layout_preview(island::ui::Renderer& renderer, const island::ui::RectF& rect) {
    PreviewGeom geom = preview_geometry(rect, renderer);
    if (settings_.glass_mode != island::core::GlassMode::Off) {
        ensure_settings_preview_backdrop();
        renderer.set_backdrop(settings_preview_backdrop_,
                              settings_dpi_ > 0.0f ? settings_dpi_ : 96.0f, 0);
    }
    const bool scaled = std::fabs(geom.scale - 1.0f) > 0.001f;
    if (scaled) {
        renderer.push_frame_effect(geom.scale, rect.center().x, rect.center().y, 1.0f);
    }
    const island::ui::RectF main{
        geom.draw_x + geom.surface.main.left, geom.draw_y + geom.surface.main.top,
        geom.draw_x + geom.surface.main.right, geom.draw_y + geom.surface.main.bottom};
    renderer.draw_squircle_glass(main, geom.island_like ? geom.surface.main_radius : 0.0f,
                                 effective_theme_.squircle_exponent, effective_theme_,
                                 dark_variant_, main_surface_glass_mode());
    const island::components::ViewStyle style{effective_theme_, dark_variant_, dpi_};
    const island::core::Layout& layout = layout_for(settings_.mode);
    const island::core::ColorSet& colors = effective_theme_.colors(dark_variant_);
    for (const RowSlot& item : row_slots(geom.surface, &renderer)) {
        if (item.separator) {
            const float cx = geom.draw_x + (item.rect.left + item.rect.right) * 0.5f;
            const float cy = geom.draw_y + (item.rect.top + item.rect.bottom) * 0.5f;
            renderer.fill_squircle(island::ui::RectF{cx - 1.0f, cy - 8.0f, cx + 1.0f, cy + 8.0f},
                                   1.0f, effective_theme_.squircle_exponent,
                                   with_alpha(colors.text, 0.45f));
            continue;
        }
        if (item.component == nullptr) {
            continue;
        }
        island::components::ViewStyle item_style = style;
        item_style.icon_only = item.icon_only;
        item_style.icon_size = layout.icon_size;
        item_style.text_size = layout.text_size;
        item.component->render(
            renderer,
            island::ui::RectF{geom.draw_x + item.rect.left, geom.draw_y + item.rect.top,
                              geom.draw_x + item.rect.right, geom.draw_y + item.rect.bottom},
            item_style);
    }
    if (scaled) {
        renderer.pop_frame_effect();
    }
}

void App::render_edit_slots(island::ui::Renderer& renderer,
                            const island::shell::SurfaceLayout& surface,
                            const island::components::ViewStyle& style) {
    const island::core::Layout& layout = layout_for(settings_.mode);
    const float exponent = effective_theme_.squircle_exponent;
    const island::core::ColorSet& colors = effective_theme_.colors(dark_variant_);
    // Edit mode draws the same packed row as normal mode, so every element sits where the
    // surface places it. Dragging reorders that row; resizing raises the minimum width.
    const auto items = row_slots(surface, &renderer);
    for (const RowSlot& item : items) {
        const island::core::LayoutSlot* slot = island::core::find_slot(layout, item.id);
        if (slot == nullptr) {
            continue;
        }
        const island::ui::RectF rect = item.rect;
        const bool selected = item.id == focused_id_;
        if (item.separator) {
            if (selected) {
                renderer.fill_squircle(rect, effective_theme_.radius.control, exponent,
                                       with_alpha(colors.accent, 0.24f));
            }
            const float cx = rect.center().x;
            renderer.fill_squircle(island::ui::RectF{cx - 1.0f, rect.center().y - 8.0f, cx + 1.0f,
                                                     rect.center().y + 8.0f},
                                   1.0f, exponent,
                                   selected ? colors.accent : with_alpha(colors.text, 0.55f));
            continue;
        }
        island::components::Component* c = component(slot->id);
        if (c == nullptr || !settings_.component_enabled(slot->id)) {
            continue;
        }
        renderer.fill_squircle(rect, effective_theme_.radius.control, exponent,
                               selected ? with_alpha(colors.accent, 0.20f)
                                        : with_alpha(colors.separator, 0.18f));
        if (selected) {
            const float t = 2.0f;
            const island::ui::RectF outer = rect.inset(-3.0f);
            renderer.fill_squircle(
                island::ui::RectF{outer.left, outer.top, outer.right, outer.top + t},
                effective_theme_.radius.control, exponent, with_alpha(colors.accent, 0.95f));
            renderer.fill_squircle(
                island::ui::RectF{outer.left, outer.bottom - t, outer.right, outer.bottom},
                effective_theme_.radius.control, exponent, with_alpha(colors.accent, 0.95f));
            renderer.fill_squircle(
                island::ui::RectF{outer.left, outer.top, outer.left + t, outer.bottom},
                effective_theme_.radius.control, exponent, with_alpha(colors.accent, 0.95f));
            renderer.fill_squircle(
                island::ui::RectF{outer.right - t, outer.top, outer.right, outer.bottom},
                effective_theme_.radius.control, exponent, with_alpha(colors.accent, 0.95f));
        }
        island::components::ViewStyle item_style = style;
        item_style.icon_only = slot->icon_only;
        item_style.icon_size = layout.icon_size;
        item_style.text_size = layout.text_size;
        c->render(renderer, rect, item_style);
        // Resize handle at the lower right corner.
        if (!slot->separator) {
            const float handle = 8.0f;
            const island::ui::RectF corner{rect.right - handle - 2.0f, rect.bottom - handle - 2.0f,
                                           rect.right - 2.0f, rect.bottom - 2.0f};
            renderer.fill_squircle(corner, 2.0f, exponent,
                                   selected ? colors.accent : with_alpha(colors.accent, 0.85f));
        }
    }
    // Drop indicator: an accent bar at the dragged element's edge.
    if (edit_mode_ && drag_mode_ == DragMode::Move) {
        for (const RowSlot& item : items) {
            if (item.id != focused_id_) {
                continue;
            }
            const float x = std::clamp(item.rect.left - 5.0f, 4.0f, surface.width - 4.0f);
            renderer.fill_squircle(island::ui::RectF{x - 1.5f, surface.main.top + 2.0f, x + 1.5f,
                                                     surface.main.bottom - 2.0f},
                                   1.5f, exponent, colors.accent);
            break;
        }
    }
}

void App::render_edit_toolbar(island::ui::Renderer& renderer,
                              const island::shell::SurfaceLayout& surface,
                              const island::components::ViewStyle& style) {
    (void)style;
    edit_toolbar_hits_.clear();
    const island::ui::RectF bar = edit_toolbar_rect(surface);
    const island::core::ColorSet& colors = effective_theme_.colors(dark_variant_);
    const float exponent = effective_theme_.squircle_exponent;
    renderer.draw_squircle_glass(bar, effective_theme_.radius.card, exponent, effective_theme_,
                                 dark_variant_, main_surface_glass_mode());
    const island::core::Layout& layout = layout_for(settings_.mode);
    const island::core::LayoutSlot* selected = island::core::find_slot(layout, focused_id_);
    const float row1_top = bar.top + 6.0f;
    const float button_h = 24.0f;
    float x = bar.left + 12.0f;
    renderer.draw_text(
        selected != nullptr ? slot_title(selected->id) : std::wstring(L"Select an element"),
        island::ui::RectF{x, row1_top, x + 138.0f, row1_top + button_h},
        effective_theme_.typography.caption_size, effective_theme_.typography.title_weight,
        selected != nullptr ? colors.text : colors.text_muted);
    x += 146.0f;
    // Buttons record their hit rects; handle_edit_toolbar_click runs the matching command.
    // Command order: icon, hide, width-, width+, left, right, addsep, remove.
    auto add_button = [&](const std::string& command, const std::wstring& label, float width,
                          bool active, bool enabled) {
        if (x + width > bar.right - 8.0f) {
            return;
        }
        const island::ui::RectF rect{x, row1_top, x + width, row1_top + button_h};
        renderer.fill_squircle(rect, effective_theme_.radius.control, exponent,
                               active ? with_alpha(colors.accent, enabled ? 0.88f : 0.35f)
                                      : with_alpha(colors.surface_raised, enabled ? 0.80f : 0.30f));
        renderer.draw_text(label, rect, effective_theme_.typography.caption_size - 1.0f,
                           effective_theme_.typography.title_weight,
                           active ? colors.on_tint : (enabled ? colors.text : colors.text_muted),
                           island::ui::TextAlign::Center);
        if (enabled) {
            edit_toolbar_hits_.emplace_back(command, rect);
        }
        x += width + 5.0f;
    };
    const bool has_selection = selected != nullptr;
    const bool is_separator = selected != nullptr && selected->separator;
    add_button("icon", L"Icon only", 68.0f, has_selection && selected->icon_only,
               has_selection && !is_separator);
    add_button("hide", L"Hide", 48.0f, false, has_selection && !is_separator);
    add_button("width-", L"\u2212", 26.0f, false, has_selection && !is_separator);
    add_button("width+", L"+", 26.0f, false, has_selection && !is_separator);
    add_button("left", L"\u2190", 28.0f, false, has_selection);
    add_button("right", L"\u2192", 28.0f, false, has_selection);
    add_button("addsep", L"Add separator", 88.0f, false, true);
    add_button("remove", L"Remove", 58.0f, false, is_separator);

    // Row 2: hidden elements as chips to bring them back; hint when none are hidden.
    const float row2_top = bar.top + 36.0f;
    float hx = bar.left + 12.0f;
    bool any_hidden = false;
    for (const island::core::LayoutSlot& slot : layout.slots) {
        if (!slot.hidden) {
            continue;
        }
        any_hidden = true;
        const std::wstring title = slot_title(slot.id);
        const float width =
            std::clamp(renderer.measure_text(title, effective_theme_.typography.caption_size - 1.0f,
                                             effective_theme_.typography.weight) +
                           20.0f,
                       44.0f, 130.0f);
        if (hx + width > bar.right - 8.0f) {
            break;
        }
        const island::ui::RectF chip{hx, row2_top, hx + width, row2_top + 22.0f};
        renderer.fill_squircle(chip, 11.0f, exponent, with_alpha(colors.surface_raised, 0.75f));
        renderer.draw_text(title, chip, effective_theme_.typography.caption_size - 1.0f,
                           effective_theme_.typography.weight, colors.text,
                           island::ui::TextAlign::Center);
        edit_toolbar_hits_.emplace_back("show:" + slot.id, chip);
        hx += width + 5.0f;
    }
    renderer.draw_text(
        any_hidden ? std::wstring(L"Drag to move. Pull out to hide.")
                   : std::wstring(L"Drag to move. Alt+Left/Right moves the selected element."),
        island::ui::RectF{hx, row2_top, bar.right - 10.0f, row2_top + 22.0f},
        effective_theme_.typography.caption_size - 2.0f, effective_theme_.typography.weight,
        with_alpha(colors.text, 0.6f), island::ui::TextAlign::Right);
}

void App::handle_edit_toolbar_click(float x, float y) {
    for (const auto& [command, rect] : edit_toolbar_hits_) {
        if (!rect_contains(rect, x, y)) {
            continue;
        }
        island::core::Layout& layout = layout_for(settings_.mode);
        if (command.rfind("show:", 0) == 0) {
            island::core::LayoutSlot* slot = island::core::find_slot(layout, command.substr(5));
            if (slot != nullptr) {
                slot->hidden = false;
                settings_after_layout(false);
            }
            return;
        }
        if (command == "addsep") {
            int index = static_cast<int>(layout.slots.size());
            if (!focused_id_.empty()) {
                for (std::size_t i = 0; i < layout.slots.size(); ++i) {
                    if (layout.slots[i].id == focused_id_) {
                        index = static_cast<int>(i) + 1;
                        break;
                    }
                }
            }
            island::core::LayoutSlot* before = index < static_cast<int>(layout.slots.size())
                                                   ? &layout.slots[static_cast<std::size_t>(index)]
                                                   : nullptr;
            const float sep_x = before != nullptr ? before->x : 0.0f;
            const std::string id = island::core::insert_separator(
                layout,
                static_cast<std::size_t>(
                    std::clamp(index, 0, static_cast<int>(layout.slots.size()))),
                sep_x);
            if (!id.empty()) {
                normalize_layout_order(layout);
                focused_id_ = id;
                settings_selected_slot_ = id;
                settings_after_layout(false);
            }
            return;
        }
        island::core::LayoutSlot* slot = island::core::find_slot(layout, focused_id_);
        if (slot == nullptr) {
            return;
        }
        if (command == "icon") {
            if (!slot->separator) {
                slot->icon_only = !slot->icon_only;
                settings_after_layout(false);
            }
            return;
        }
        if (command == "hide") {
            if (!slot->separator) {
                slot->hidden = true;
                focused_id_.clear();
                settings_selected_slot_.clear();
                settings_after_layout(false);
            }
            return;
        }
        if (command == "width-" || command == "width+") {
            if (!slot->separator) {
                const int step = command == "width+" ? 24 : -24;
                const float next = slot->min_width + static_cast<float>(step);
                slot->min_width = next <= 0.0f ? 0.0f : std::min(next, 240.0f);
                settings_after_layout(false);
            }
            return;
        }
        if (command == "left" || command == "right") {
            int index = -1;
            for (std::size_t i = 0; i < layout.slots.size(); ++i) {
                if (layout.slots[i].id == focused_id_) {
                    index = static_cast<int>(i);
                    break;
                }
            }
            const int target = index + (command == "right" ? 1 : -1);
            if (index >= 0 && island::core::move_slot_order(layout, focused_id_, target)) {
                normalize_layout_order(layout);
                settings_after_layout(false);
            }
            return;
        }
        if (command == "remove") {
            const std::string id = focused_id_;
            if (island::core::remove_separator(layout, id)) {
                focused_id_.clear();
                if (settings_selected_slot_ == id) {
                    settings_selected_slot_.clear();
                }
                normalize_layout_order(layout);
                settings_after_layout(false);
            }
            return;
        }
        return;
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

std::vector<App::RowSlot> App::row_slots(const island::shell::SurfaceLayout& surface,
                                         island::ui::Renderer* renderer) {
    std::vector<RowSlot> items;
    island::ui::Renderer* r = renderer;
    if (r == nullptr && window_ != nullptr) {
        r = window_->renderer();
    }
    if (r == nullptr) {
        return items;
    }
    const island::core::Layout& layout = layout_for(settings_.mode);
    const float gap =
        std::clamp(layout.row_gap, island::core::kMinRowGap, island::core::kMaxRowGap);
    const float side = island::shell::kRowSidePad;
    const float height = island::shell::kRowHeight;
    island::components::ViewStyle base_style{effective_theme_, dark_variant_, dpi_};
    base_style.icon_size = layout.icon_size;
    base_style.text_size = layout.text_size;
    auto slot_width = [&](const island::core::LayoutSlot& slot) -> float {
        if (slot.separator) {
            return 16.0f;
        }
        island::components::Component* c = component(slot.id);
        if (c == nullptr) {
            return 0.0f;
        }
        island::components::ViewStyle item_style = base_style;
        item_style.icon_only = slot.icon_only;
        float width = island::components::chip_width(*r, c->snapshot(), true, item_style);
        if (slot.icon_only) {
            width = std::max(width, 24.0f);
        }
        return std::max(width, slot.min_width);
    };
    auto visible = [&](const island::core::LayoutSlot& slot) {
        if (slot.hidden) {
            return false;
        }
        if (slot.separator) {
            return true;
        }
        return settings_.component_enabled(slot.id) && component(slot.id) != nullptr;
    };
    auto make = [&](const island::core::LayoutSlot& slot, float left, float top) {
        RowSlot item;
        item.id = slot.id;
        item.component = slot.separator ? nullptr : component(slot.id);
        item.rect = island::ui::RectF{left, top, left + slot_width(slot), top + height};
        item.separator = slot.separator;
        item.icon_only = slot.icon_only;
        return item;
    };
    if (is_island_like(settings_.mode)) {
        // Island and pill: one row centred inside the pill shape.
        float x = surface.main.left + side;
        const float top = surface.main.top + (surface.main.height() - height) * 0.5f;
        for (const island::core::LayoutSlot& slot : layout.slots) {
            if (!visible(slot)) {
                continue;
            }
            RowSlot item = make(slot, x, top);
            x = item.rect.right + gap;
            items.push_back(item);
        }
    } else if (layout.row_align == "center" || layout.row_align == "right") {
        float total = 0.0f;
        int count = 0;
        for (const island::core::LayoutSlot& slot : layout.slots) {
            if (visible(slot)) {
                total += slot_width(slot);
                ++count;
            }
        }
        const float row_width = total + (count > 1 ? gap * static_cast<float>(count - 1) : 0.0f);
        float x = layout.row_align == "center" ? (surface.width - row_width) * 0.5f
                                               : surface.width - side - row_width;
        x = std::max(side, x);
        const float top = surface.main.top + (surface.main.height() - height) * 0.5f;
        for (const island::core::LayoutSlot& slot : layout.slots) {
            if (!visible(slot)) {
                continue;
            }
            RowSlot item = make(slot, x, top);
            x = item.rect.right + gap;
            items.push_back(item);
        }
    } else {
        // Bar, left alignment: the left group starts at the left edge and the anchored group
        // ends at the right edge.
        const float top = surface.main.top + (surface.main.height() - height) * 0.5f;
        float x = side;
        for (const island::core::LayoutSlot& slot : layout.slots) {
            if (slot.anchor_right || !visible(slot)) {
                continue;
            }
            RowSlot item = make(slot, x, top);
            x = item.rect.right + gap;
            items.push_back(item);
        }
        float right = surface.width - side;
        for (const island::core::LayoutSlot& slot : layout.slots) {
            if (!slot.anchor_right || !visible(slot)) {
                continue;
            }
            const float width = slot_width(slot);
            right -= width;
            RowSlot item = make(slot, right, top);
            right -= gap;
            items.push_back(item);
        }
    }
    return items;
}

float App::row_content_width(island::ui::Renderer* renderer) {
    island::ui::Renderer* r = renderer;
    if (r == nullptr && window_ != nullptr) {
        r = window_->renderer();
    }
    if (r == nullptr) {
        return island::shell::kIslandCompactWidth;
    }
    const island::core::Layout& layout = layout_for(settings_.mode);
    const float gap =
        std::clamp(layout.row_gap, island::core::kMinRowGap, island::core::kMaxRowGap);
    island::components::ViewStyle base_style{effective_theme_, dark_variant_, dpi_};
    base_style.icon_size = layout.icon_size;
    base_style.text_size = layout.text_size;
    float total = 0.0f;
    int count = 0;
    for (const island::core::LayoutSlot& slot : layout.slots) {
        if (slot.hidden) {
            continue;
        }
        if (slot.separator) {
            total += 16.0f;
            ++count;
            continue;
        }
        if (!settings_.component_enabled(slot.id)) {
            continue;
        }
        island::components::Component* c = component(slot.id);
        if (c == nullptr) {
            continue;
        }
        island::components::ViewStyle item_style = base_style;
        item_style.icon_only = slot.icon_only;
        float width = island::components::chip_width(*r, c->snapshot(), true, item_style);
        if (slot.icon_only) {
            width = std::max(width, 24.0f);
        }
        total += std::max(width, slot.min_width);
        ++count;
    }
    if (count == 0) {
        return island::shell::kIslandCompactWidth;
    }
    const float width =
        2.0f * island::shell::kIslandContentPad + total + gap * static_cast<float>(count - 1);
    return std::max(island::shell::kIslandCompactWidth, width);
}

float App::card_anchor_x(CardKind kind) {
    (void)kind;
    const char* id = "notes";
    island::shell::SurfaceLayout base;
    if (is_island_like(settings_.mode)) {
        base.width = row_content_width();
        base.main = island::ui::RectF{0.0f, 0.0f, base.width, island::shell::kIslandCompactHeight};
    } else {
        base.width = monitor_width_dip();
        base.main =
            island::ui::RectF{0.0f, layout_for(island::core::AppMode::Bar).bar_padding, base.width,
                              layout_for(island::core::AppMode::Bar).bar_padding +
                                  layout_for(island::core::AppMode::Bar).bar_height};
    }
    for (const RowSlot& item : row_slots(base)) {
        if (item.id == id) {
            return (item.rect.left + item.rect.right) * 0.5f;
        }
    }
    return base.width * 0.5f;
}

void App::render_launcher_window(island::ui::Renderer& renderer, float paint_dpi) {
    (void)paint_dpi;
    const island::core::ColorSet& colors = effective_theme_.colors(true);
    const float exponent = effective_theme_.squircle_exponent;
    const float caption = effective_theme_.typography.caption_size;
    const float body = effective_theme_.typography.body_size + 1.0f;
    const float query_size = effective_theme_.typography.title_size + 4.0f;
    const int weight = effective_theme_.typography.weight;

    launcher_row_hits_.clear();
    launcher_menu_hits_.clear();
    launcher_clear_valid_ = false;

    const bool animating = launcher_anim_ < 0.999f;
    if (animating) {
        const float alpha = std::clamp(launcher_anim_, 0.0f, 1.0f);
        const float scale = 0.94f + 0.06f * alpha;
        renderer.push_frame_effect(scale, kLauncherWidth * 0.5f, kLauncherHeight * 0.5f, alpha);
    }

    // Dark glass panel, like SOL: always the dark color variant; the glass setting still applies.
    renderer.draw_squircle_glass(island::ui::RectF{0.0f, 0.0f, kLauncherWidth, kLauncherHeight},
                                 effective_theme_.radius.panel, exponent, effective_theme_, true,
                                 settings_.glass_mode);

    // Search field: magnifier icon, query text with a caret, placeholder only when empty,
    // and a thin separator line below. No scope label and no accent underline.
    renderer.draw_symbol(L"\uE721", island::ui::RectF{22.0f, 0.0f, 42.0f, kLauncherSearchHeight},
                         18.0f, colors.text_muted);
    const bool empty_query = launcher_query_.empty();
    const float text_left = 52.0f;
    const float text_right = kLauncherWidth - 24.0f;
    const float text_width = renderer.measure_text(launcher_query_, query_size, weight);
    const float caret_x = std::min(text_left + text_width, text_right - 2.0f);
    if (empty_query) {
        renderer.draw_text(
            L"Search apps, files, settings and actions",
            island::ui::RectF{text_left + 6.0f, 0.0f, text_right, kLauncherSearchHeight},
            query_size, weight, colors.text_muted);
        renderer.fill_squircle(island::ui::RectF{text_left + 1.0f, 20.0f, text_left + 2.5f, 44.0f},
                               0.75f, exponent, colors.accent);
    } else {
        renderer.draw_text(launcher_query_,
                           island::ui::RectF{text_left, 0.0f, text_right, kLauncherSearchHeight},
                           query_size, weight, colors.text);
        renderer.fill_squircle(island::ui::RectF{caret_x + 1.0f, 20.0f, caret_x + 2.5f, 44.0f},
                               0.75f, exponent, colors.accent);
    }
    renderer.fill_squircle(island::ui::RectF{0.0f, kLauncherSearchHeight - 1.0f, kLauncherWidth,
                                             kLauncherSearchHeight},
                           0.5f, exponent, with_alpha(colors.separator, 0.75f));

    const float list_left = 12.0f;
    const float list_right = kLauncherWidth - 12.0f;
    const float rows_top = empty_query ? kLauncherRecentTop : kLauncherListTop;
    const int visible_rows = launcher_visible_rows();
    const int row_count = static_cast<int>(launcher_rows_.size());
    const int max_scroll = std::max(0, row_count - visible_rows);
    const int first_row = std::clamp(launcher_scroll_, 0, max_scroll);

    if (empty_query) {
        renderer.draw_text(L"Recent searches", island::ui::RectF{26.0f, 68.0f, 400.0f, 96.0f},
                           caption, weight, colors.text_muted);
        if (launcher_history_.has_history()) {
            const std::wstring clear_label = L"Clear";
            const float clear_width = renderer.measure_text(clear_label, caption, weight);
            const island::ui::RectF clear_rect{kLauncherWidth - 24.0f - clear_width - 10.0f, 66.0f,
                                               kLauncherWidth - 24.0f, 96.0f};
            launcher_clear_rect_ = clear_rect;
            launcher_clear_valid_ = true;
            renderer.draw_text(clear_label, clear_rect, caption, weight, colors.accent,
                               island::ui::TextAlign::Right);
        }
    }

    if (row_count == 0) {
        if (empty_query || launcher_error_.empty()) {
            const std::wstring empty_label = empty_query ? L"No recent searches" : L"No results";
            renderer.draw_text(
                empty_label,
                island::ui::RectF{26.0f, rows_top + 4.0f, kLauncherWidth - 26.0f, rows_top + 30.0f},
                body, weight, colors.text_muted);
        }
    } else {
        for (int i = first_row; i < row_count && i < first_row + visible_rows; ++i) {
            const LauncherRow& row = launcher_rows_[static_cast<std::size_t>(i)];
            const float top = rows_top + static_cast<float>(i - first_row) * kLauncherRowHeight;
            const island::ui::RectF row_rect{list_left, top + 2.0f, list_right,
                                             top + kLauncherRowHeight - 2.0f};
            const bool selected = i == launcher_selected_;
            if (selected) {
                renderer.fill_squircle(row_rect, effective_theme_.radius.control, exponent,
                                       with_alpha(colors.accent, 0.34f));
            }
            launcher_row_hits_.push_back({row_rect, i});
            const island::ui::RectF icon_rect{row_rect.left + 12.0f, row_rect.top + 9.0f,
                                              row_rect.left + 30.0f, row_rect.top + 27.0f};
            const float title_left = row_rect.left + 40.0f;
            if (row.recent) {
                renderer.draw_symbol(L"\uE81C", icon_rect, 16.0f, colors.text_muted);
                renderer.draw_text(row.recent_text,
                                   island::ui::RectF{title_left, row_rect.top,
                                                     row_rect.right - 12.0f, row_rect.bottom},
                                   body, weight, colors.text);
                continue;
            }
            if (row.entry >= launcher_entries_.size()) {
                continue;
            }
            const island::launcher::LauncherEntry& entry = launcher_entries_[row.entry];
            const auto icon = entry.icon_source.empty() ? launcher_icons_.end()
                                                        : launcher_icons_.find(entry.icon_source);
            if (icon != launcher_icons_.end() && icon->second.valid()) {
                renderer.draw_icon(entry.icon_source, icon->second.bgra.data(), icon->second.width,
                                   icon->second.height, icon_rect);
            } else {
                renderer.draw_symbol(entry.symbol, icon_rect, 16.0f, colors.text_muted);
                if (!entry.icon_source.empty()) {
                    request_launcher_icon(entry.icon_source, entry.icon_source);
                }
            }
            const std::wstring type_label = island::launcher::result_type_label(entry.type);
            renderer.draw_text(type_label,
                               island::ui::RectF{row_rect.left, row_rect.top,
                                                 row_rect.right - 12.0f, row_rect.bottom},
                               caption, weight, colors.text_muted, island::ui::TextAlign::Right);
            const float title_right = std::max(
                title_left + 20.0f, row_rect.right - 12.0f -
                                        renderer.measure_text(type_label, caption, weight) - 10.0f);
            renderer.draw_text(
                entry.title,
                island::ui::RectF{title_left, row_rect.top, title_right, row_rect.bottom}, body,
                weight, colors.text);
            const float subtitle_left =
                title_left + renderer.measure_text(entry.title, body, weight) + 8.0f;
            if (!entry.subtitle.empty() && subtitle_left + 20.0f < title_right) {
                renderer.draw_text(
                    entry.subtitle,
                    island::ui::RectF{subtitle_left, row_rect.top, title_right, row_rect.bottom},
                    caption, weight, colors.text_muted);
            }
        }
    }

    // Footer: the error on the left, key hints on the right.
    const float footer_top = kLauncherHeight - kLauncherFooterHeight;
    if (!launcher_error_.empty()) {
        renderer.draw_text(launcher_error_,
                           island::ui::RectF{24.0f, footer_top, 470.0f, kLauncherHeight}, caption,
                           weight, colors.danger);
    }
    struct Hint {
        const wchar_t* label;
        const wchar_t* key;
    };
    const Hint hints[] = {{L"Select", L"Enter"}, {L"Secondary", L"Ctrl+Enter"}, {L"Close", L"Esc"}};
    const float hint_gap = 18.0f;
    const float key_pad = 7.0f;
    const float key_gap = 6.0f;
    float hints_width = 0.0f;
    for (const Hint& hint : hints) {
        hints_width += renderer.measure_text(hint.label, caption, weight) + key_gap +
                       renderer.measure_text(hint.key, caption - 1.0f, weight) + 2.0f * key_pad;
    }
    hints_width += hint_gap * 2.0f;
    float hint_x = kLauncherWidth - 20.0f - hints_width;
    for (const Hint& hint : hints) {
        const float label_width = renderer.measure_text(hint.label, caption, weight);
        renderer.draw_text(
            hint.label,
            island::ui::RectF{hint_x, footer_top, hint_x + label_width, kLauncherHeight}, caption,
            weight, colors.text_muted);
        hint_x += label_width + key_gap;
        const float key_width =
            renderer.measure_text(hint.key, caption - 1.0f, weight) + 2.0f * key_pad;
        const island::ui::RectF key_rect{hint_x, footer_top + 8.0f, hint_x + key_width,
                                         kLauncherHeight - 8.0f};
        renderer.fill_squircle(key_rect, effective_theme_.radius.badge, exponent,
                               with_alpha(colors.surface_raised, 0.95f));
        renderer.draw_text(hint.key, key_rect, caption - 1.0f, weight, colors.text,
                           island::ui::TextAlign::Center);
        hint_x += key_width + hint_gap;
    }

    // Right-click quick action menu, drawn on top of the list.
    if (launcher_menu_open_ && launcher_menu_row_ >= 0 && launcher_menu_row_ < row_count) {
        const LauncherRow& row = launcher_rows_[static_cast<std::size_t>(launcher_menu_row_)];
        if (!row.recent && row.entry < launcher_entries_.size()) {
            const island::launcher::LauncherEntry& entry = launcher_entries_[row.entry];
            const std::size_t count =
                std::min(entry.quick_actions.size(), island::launcher::kMaxQuickActions);
            if (count > 0) {
                const float item_height = 32.0f;
                const float menu_pad = 6.0f;
                float item_width = 160.0f;
                for (std::size_t a = 0; a < count; ++a) {
                    item_width = std::max(
                        item_width,
                        renderer.measure_text(entry.quick_actions[a].title, body, weight) + 36.0f);
                }
                const float menu_width = std::min(360.0f, item_width);
                const float menu_height = menu_pad * 2.0f + item_height * static_cast<float>(count);
                const float left = std::clamp(launcher_menu_x_, 8.0f,
                                              std::max(8.0f, kLauncherWidth - menu_width - 8.0f));
                const float top = std::clamp(launcher_menu_y_, 8.0f,
                                             std::max(8.0f, kLauncherHeight - menu_height - 8.0f));
                renderer.fill_squircle(island::ui::RectF{left - 1.0f, top - 1.0f,
                                                         left + menu_width + 1.0f,
                                                         top + menu_height + 1.0f},
                                       effective_theme_.radius.card + 1.0f, exponent,
                                       with_alpha(colors.separator, 0.9f));
                renderer.fill_squircle(
                    island::ui::RectF{left, top, left + menu_width, top + menu_height},
                    effective_theme_.radius.card, exponent, colors.surface_raised);
                for (std::size_t a = 0; a < count; ++a) {
                    const island::ui::RectF item_rect{
                        left + 4.0f, top + menu_pad + item_height * static_cast<float>(a),
                        left + menu_width - 4.0f,
                        top + menu_pad + item_height * static_cast<float>(a + 1)};
                    renderer.draw_text(entry.quick_actions[a].title,
                                       island::ui::RectF{item_rect.left + 12.0f, item_rect.top,
                                                         item_rect.right - 12.0f, item_rect.bottom},
                                       body, weight, colors.text);
                    launcher_menu_hits_.push_back({item_rect, a});
                }
            }
        }
    }

    if (animating) {
        renderer.pop_frame_effect();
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
                                 dark_variant_, main_surface_glass_mode());
    if (surface.show_notification) {
        renderer.draw_squircle_glass(surface.notification, surface.notification_radius, exponent,
                                     effective_theme_, dark_variant_, main_surface_glass_mode());
    }

    island::components::ViewStyle style{effective_theme_, dark_variant_, dpi};

    // Every mode shows the same one line of components: the bar across the full width,
    // the island and pill inside the pill shape. Items are packed to their content width
    // with equal gaps (edit mode shows the layout slots instead).
    if (edit_mode_) {
        render_edit_slots(renderer, surface, style);
    } else {
        const island::core::Layout& layout = layout_for(settings_.mode);
        for (const RowSlot& item : row_slots(surface)) {
            if (item.separator) {
                const float cx = item.rect.center().x;
                const float cy = item.rect.center().y;
                renderer.fill_squircle(
                    island::ui::RectF{cx - 1.0f, cy - 8.0f, cx + 1.0f, cy + 8.0f}, 1.0f, exponent,
                    with_alpha(colors.text, 0.40f));
                continue;
            }
            if (item.component == nullptr) {
                continue;
            }
            island::components::ViewStyle item_style = style;
            item_style.icon_only = item.icon_only;
            item_style.icon_size = layout.icon_size;
            item_style.text_size = layout.text_size;
            item.component->render(renderer, item.rect, item_style);
        }
    }
    if (edit_mode_) {
        render_edit_toolbar(renderer, surface, style);
    }
    if (surface.show_notification) {
        switch (card_kind()) {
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
                                     effective_theme_, dark_variant_, main_surface_glass_mode());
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
    if (edit_mode_) {
        // Edit mode keys: Alt+Left/Right reorder, H hides, I toggles icon-only, Delete removes
        // a selected separator, Esc/E leaves edit mode, M switches mode.
        const bool alt = (GetKeyState(VK_MENU) & 0x8000) != 0;
        island::core::Layout& layout = layout_for(settings_.mode);
        if (alt && (vk == VK_LEFT || vk == VK_RIGHT) && !focused_id_.empty()) {
            int index = -1;
            for (std::size_t i = 0; i < layout.slots.size(); ++i) {
                if (layout.slots[i].id == focused_id_) {
                    index = static_cast<int>(i);
                    break;
                }
            }
            const int target = index + (vk == VK_RIGHT ? 1 : -1);
            if (index >= 0 && island::core::move_slot_order(layout, focused_id_, target)) {
                normalize_layout_order(layout);
                settings_after_layout(false);
            }
            return;
        }
        island::core::LayoutSlot* selected = island::core::find_slot(layout, focused_id_);
        if (selected != nullptr && (vk == 'H' || vk == 'I' || vk == VK_DELETE)) {
            if (vk == 'H' && !selected->separator) {
                selected->hidden = true;
                focused_id_.clear();
                settings_selected_slot_.clear();
                settings_after_layout(false);
            } else if (vk == 'I' && !selected->separator) {
                selected->icon_only = !selected->icon_only;
                settings_after_layout(false);
            } else if (vk == VK_DELETE && selected->separator) {
                const std::string id = focused_id_;
                if (island::core::remove_separator(layout, id)) {
                    focused_id_.clear();
                    if (settings_selected_slot_ == id) {
                        settings_selected_slot_.clear();
                    }
                    normalize_layout_order(layout);
                    settings_after_layout(false);
                }
            }
            return;
        }
        if (vk == 'E' || vk == VK_ESCAPE) {
            set_edit_mode(false);
            return;
        }
        if (vk == 'M') {
            toggle_mode();
            return;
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
    const bool dismissed_by_click = launcher_dismissed_by_click_;
    launcher_dismissed_by_click_ = false;
    const bool flyout_dismissed = control_panel_dismissed_by_click_;
    control_panel_dismissed_by_click_ = false;
    if (edit_mode_) {
        if (rect_contains(edit_toolbar_rect(surface), x, y)) {
            handle_edit_toolbar_click(x, y);
            return;
        }
        island::core::Layout& layout = layout_for(settings_.mode);
        for (const RowSlot& item : row_slots(surface)) {
            if (!rect_contains(item.rect, x, y)) {
                continue;
            }
            std::size_t index = layout.slots.size();
            for (std::size_t i = 0; i < layout.slots.size(); ++i) {
                if (layout.slots[i].id == item.id) {
                    index = i;
                    break;
                }
            }
            if (index >= layout.slots.size()) {
                continue;
            }
            const island::core::LayoutSlot& slot = layout.slots[index];
            const bool corner =
                !slot.separator && x >= item.rect.right - 14.0f && y >= item.rect.bottom - 14.0f;
            drag_mode_ = corner ? DragMode::Resize : DragMode::Move;
            drag_slot_ = index;
            drag_start_ = island::ui::PointF{x, y};
            drag_initial_ = slot;
            drag_initial_rect_ = item.rect;
            focused_id_ = slot.id;
            settings_selected_slot_ = slot.id;
            request_settings_redraw();
            window_->request_redraw();
            return;
        }
        return;
    }
    for (const RowSlot& item : row_slots(surface)) {
        if (!rect_contains(item.rect, x, y)) {
            continue;
        }
        if (item.id == "launcher") {
            if (launcher_open_) {
                close_launcher();
            } else if (!dismissed_by_click) {
                // The click that dismissed the launcher must not open it again at once.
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
        if (item.id == "controlpanel") {
            if (control_panel_shown_) {
                close_control_panel();
            } else if (!flyout_dismissed) {
                // The click that dismissed the flyout must not open it again at once.
                open_control_panel();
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
    (void)y;
    if (drag_mode_ == DragMode::None || window_ == nullptr) {
        return;
    }
    island::core::Layout& layout = layout_for(settings_.mode);
    if (drag_slot_ >= layout.slots.size()) {
        return;
    }
    const island::shell::SurfaceLayout& surface = animator_.current();
    const float dx = x - drag_start_.x;
    if (drag_mode_ == DragMode::Move) {
        // Reorder the dragged element when its center passes a neighbour's center.
        auto visible = [&](const island::core::LayoutSlot& slot) {
            if (slot.hidden) {
                return false;
            }
            if (slot.separator) {
                return true;
            }
            return settings_.component_enabled(slot.id) && component(slot.id) != nullptr;
        };
        std::vector<island::core::LayoutSlot> ordered;
        for (const island::core::LayoutSlot& slot : layout.slots) {
            if (visible(slot)) {
                ordered.push_back(slot);
            }
        }
        int from = -1;
        for (std::size_t i = 0; i < ordered.size(); ++i) {
            if (ordered[i].id == focused_id_) {
                from = static_cast<int>(i);
                break;
            }
        }
        if (from < 0) {
            return;
        }
        const float center = drag_initial_rect_.center().x + dx;
        const auto items = row_slots(surface);
        auto item_mid = [&](const std::string& id, float fallback) {
            for (const RowSlot& item : items) {
                if (item.id == id) {
                    return item.rect.center().x;
                }
            }
            return fallback;
        };
        auto write_back = [&](const std::vector<island::core::LayoutSlot>& list) {
            std::size_t next = 0;
            for (island::core::LayoutSlot& slot : layout.slots) {
                if (visible(slot)) {
                    slot = list[next++];
                }
            }
        };
        const bool split = !is_island_like(settings_.mode) && layout.row_align == "left";
        if (split) {
            // Bar with left alignment: the left half holds the left group, the right half the
            // right-anchored group. Crossing the middle moves the element to the other group.
            const bool target_right = center > surface.width * 0.5f;
            if (ordered[static_cast<std::size_t>(from)].anchor_right != target_right) {
                for (island::core::LayoutSlot& slot : layout.slots) {
                    if (slot.id == focused_id_) {
                        slot.anchor_right = target_right;
                    }
                }
                ordered.clear();
                for (const island::core::LayoutSlot& slot : layout.slots) {
                    if (visible(slot)) {
                        ordered.push_back(slot);
                    }
                }
            }
            // Visual left-to-right order: left group in order, anchored group reversed.
            std::vector<island::core::LayoutSlot> visual;
            for (const island::core::LayoutSlot& slot : ordered) {
                if (!slot.anchor_right) {
                    visual.push_back(slot);
                }
            }
            for (auto it = ordered.rbegin(); it != ordered.rend(); ++it) {
                if (it->anchor_right) {
                    visual.push_back(*it);
                }
            }
            int vfrom = -1;
            for (std::size_t i = 0; i < visual.size(); ++i) {
                if (visual[i].id == focused_id_) {
                    vfrom = static_cast<int>(i);
                    break;
                }
            }
            if (vfrom < 0) {
                return;
            }
            const island::core::LayoutSlot dragged = visual[static_cast<std::size_t>(vfrom)];
            // Live rects reflect the current groups; compare against the remaining items.
            const auto current_items = row_slots(surface);
            auto live_mid = [&](const std::string& id, float fallback) {
                for (const RowSlot& item : current_items) {
                    if (item.id == id) {
                        return item.rect.center().x;
                    }
                }
                return fallback;
            };
            visual.erase(visual.begin() + vfrom);
            int insert = static_cast<int>(visual.size());
            for (int i = 0; i < static_cast<int>(visual.size()); ++i) {
                if (center < live_mid(visual[static_cast<std::size_t>(i)].id, center + 1.0f)) {
                    insert = i;
                    break;
                }
            }
            visual.insert(visual.begin() + std::clamp(insert, 0, static_cast<int>(visual.size())),
                          dragged);
            std::vector<island::core::LayoutSlot> lefts;
            std::vector<island::core::LayoutSlot> rights; // visual order, rightmost first
            for (const island::core::LayoutSlot& slot : visual) {
                if (slot.anchor_right) {
                    rights.push_back(slot);
                } else {
                    lefts.push_back(slot);
                }
            }
            std::reverse(rights.begin(), rights.end());
            std::size_t li = 0;
            std::size_t ri = 0;
            for (island::core::LayoutSlot& slot : layout.slots) {
                if (!visible(slot)) {
                    continue;
                }
                if (slot.anchor_right) {
                    if (ri < rights.size()) {
                        slot = rights[ri++];
                    }
                } else if (li < lefts.size()) {
                    slot = lefts[li++];
                }
            }
            normalize_layout_order(layout);
            refresh_surface(false);
        } else {
            int insert = static_cast<int>(ordered.size()) - 1;
            int position = 0;
            for (int i = 0; i < static_cast<int>(ordered.size()); ++i) {
                if (i == from) {
                    continue;
                }
                if (center < item_mid(ordered[static_cast<std::size_t>(i)].id, center + 1.0f)) {
                    insert = position;
                    break;
                }
                ++position;
            }
            if (insert != from) {
                island::core::LayoutSlot dragged = ordered[static_cast<std::size_t>(from)];
                ordered.erase(ordered.begin() + from);
                ordered.insert(ordered.begin() +
                                   std::clamp(insert, 0, static_cast<int>(ordered.size())),
                               dragged);
                write_back(ordered);
                normalize_layout_order(layout);
                refresh_surface(false);
            }
        }
    } else {
        // Resize raises or lowers the minimum width of the element (8 DIP steps, 24 to 240).
        const float base = std::max(drag_initial_.min_width, drag_initial_rect_.width());
        const float next = std::clamp(std::round((base + dx) / 8.0f) * 8.0f, 24.0f, 240.0f);
        if (std::fabs(layout.slots[drag_slot_].min_width - next) > 0.5f) {
            layout.slots[drag_slot_].min_width = next;
            normalize_layout_order(layout);
            refresh_surface(false);
        }
    }
}

void App::on_mouse_up(float x, float y) {
    (void)x;
    (void)y;
    if (drag_mode_ == DragMode::None) {
        return;
    }
    drag_mode_ = DragMode::None;
    // The row order already follows the drag; save it and refresh the packed line.
    normalize_layout_order(layout_for(settings_.mode));
    save_layout(settings_.mode);
    refresh_surface(false);
    request_settings_redraw();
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
    if (message == WM_HOTKEY) {
        if (static_cast<int>(wparam) == kFlyoutHotkeyId) {
            toggle_control_panel();
        }
        return;
    }
    if (message == kMessageControlPanelWake) {
        on_control_panel_wake();
        return;
    }
    if (message == kMessageExtensions) {
        on_extensions_wake();
        return;
    }
    if (message == kMessageUpdate) {
        on_update_ready();
        return;
    }
    if (message == WM_SETTINGCHANGE) {
        refresh_presentation();
        if (!animations_on_ && window_ != nullptr && window_->animating()) {
            window_->set_animating(false);
        }
        if (!animations_on_ && launcher_window_ != nullptr && launcher_window_->animating()) {
            launcher_anim_ = launcher_anim_to_;
            launcher_window_->set_animating(false);
            if (launcher_anim_to_ <= 0.0f) {
                finish_launcher_hide();
            } else {
                request_launcher_redraw();
            }
        }
        if (window_ != nullptr) {
            refresh_surface(false);
        }
        request_control_panel_redraw();
        request_settings_redraw();
        request_launcher_redraw();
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
        launcher_backdrop_primed_ = false;
        launcher_backdrop_fresh_ = false;
        if (launcher_window_ != nullptr && launcher_window_->renderer() != nullptr) {
            launcher_window_->renderer()->clear_backdrop();
            launcher_window_->renderer()->invalidate_text_cache();
        }
        spdlog::info("dpi changed to {:.0f}", dpi_);
        desktop_capture_.stop();
        apply_capture_exclusion();
        refresh_surface(false);
        if (launcher_shown_) {
            layout_launcher_window(MonitorFromWindow(launcher_hwnd_, MONITOR_DEFAULTTONEAREST));
        }
        if (control_panel_shown_) {
            layout_control_panel_window();
            request_control_panel_redraw();
        }
        return;
    }
    if (message == WM_DISPLAYCHANGE) {
        desktop_capture_.stop();
        backdrop_primed_ = false;
        launcher_backdrop_primed_ = false;
        launcher_backdrop_fresh_ = false;
        if (launcher_window_ != nullptr && launcher_window_->renderer() != nullptr) {
            launcher_window_->renderer()->clear_backdrop();
        }
        apply_capture_exclusion();
        refresh_surface(false);
        if (launcher_shown_) {
            layout_launcher_window(MonitorFromWindow(launcher_hwnd_, MONITOR_DEFAULTTONEAREST));
        }
        if (control_panel_shown_) {
            layout_control_panel_window();
            request_control_panel_redraw();
        }
    }
}

void App::redraw_all_windows() {
    if (window_ != nullptr) {
        window_->request_redraw();
    }
    if (launcher_window_ != nullptr) {
        launcher_window_->request_redraw();
    }
    request_control_panel_redraw();
    request_settings_redraw();
}

void App::apply_theme_to_renderers() {
    const std::wstring family = to_wide(theme_.typography.family);
    island::ui::Window* windows[] = {window_.get(), launcher_window_.get(),
                                     control_panel_window_.get(), settings_window_.get()};
    for (island::ui::Window* w : windows) {
        if (w != nullptr && w->renderer() != nullptr) {
            w->renderer()->set_font_family(family);
            w->renderer()->invalidate_text_cache();
        }
    }
}

std::vector<std::string> App::list_theme_names() {
    std::set<std::string> names;
    names.insert(settings_.theme);
    std::error_code ec;
    for (const std::filesystem::path& dir : {paths_.themes_dir, paths_.assets_dir / "themes"}) {
        if (!std::filesystem::exists(dir, ec)) {
            continue;
        }
        for (const auto& entry : std::filesystem::directory_iterator(dir, ec)) {
            if (ec || !entry.is_regular_file(ec) || entry.path().extension() != ".json") {
                continue;
            }
            names.insert(entry.path().stem().string());
        }
    }
    return std::vector<std::string>(names.begin(), names.end());
}

bool App::load_theme_by_name(const std::string& name) {
    island::core::Theme loaded;
    std::string error;
    if (!load_active_theme(paths_, name, loaded, error)) {
        spdlog::warn("theme '{}' load failed: {}", name, error);
        return false;
    }
    theme_ = loaded;
    refresh_presentation();
    apply_theme_to_renderers();
    backdrop_primed_ = false;
    backdrop_fresh_ = false;
    launcher_backdrop_primed_ = false;
    launcher_backdrop_fresh_ = false;
    control_panel_backdrop_primed_ = false;
    control_panel_backdrop_fresh_ = false;
    island::ui::Window* windows[] = {window_.get(), launcher_window_.get(),
                                     control_panel_window_.get(), settings_window_.get()};
    for (island::ui::Window* w : windows) {
        if (w != nullptr && w->renderer() != nullptr) {
            w->renderer()->clear_backdrop();
        }
    }
    if (control_panel_window_ != nullptr && control_panel_shown_) {
        layout_control_panel_window();
        request_control_panel_redraw();
    }
    request_settings_redraw();
    if (window_ != nullptr) {
        refresh_surface(false);
    }
    request_launcher_redraw();
    spdlog::info("theme switched to '{}'", theme_.name);
    return true;
}

void App::change_mode(island::core::AppMode mode) {
    if (settings_.mode == mode) {
        return;
    }
    settings_.mode = mode;
    edit_mode_ = false;
    drag_mode_ = DragMode::None;
    notes_open_ = false;
    focused_id_.clear();
    settings_selected_slot_.clear();
    if (control_panel_shown_) {
        close_control_panel();
    }
    save_settings();
    update_app_bar();
    refresh_surface(false);
    request_settings_redraw();
    spdlog::info("mode -> {}", island::core::to_string(settings_.mode));
}

void App::apply_live_settings(const island::core::Settings& previous) {
    apply_settings_changes(previous);
    request_settings_redraw();
}

void App::scan_extensions(bool reload) {
    if (extensions_ == nullptr) {
        return;
    }
    extensions_->scan();
    std::vector<std::pair<std::string, bool>> flags;
    for (const island::widgets::ExtensionInfo& info : extensions_->entries()) {
        flags.emplace_back(info.manifest.id, settings_.extension_enabled(info.manifest.id));
    }
    for (const auto& [id, enabled] : flags) {
        std::string error;
        extensions_->set_enabled(id, enabled, error);
    }
    if (reload) {
        reload_extension_runtimes();
    }
}

void App::unload_extension_runtimes() {
    extension_runtimes_.clear();
}

void App::reload_extension_runtimes() {
    extension_runtimes_.clear();
    if (extensions_ == nullptr) {
        return;
    }
    const HWND hwnd = hwnd_;
    const auto alive = alive_;
    auto notify = [alive, hwnd] {
        if (alive && alive->load() && hwnd != nullptr) {
            PostMessageW(hwnd, kMessageExtensions, 0, 0);
        }
    };
    for (const island::widgets::ExtensionInfo& info : extensions_->entries()) {
        if (!info.error.empty() ||
            info.manifest.type != island::widgets::ExtensionType::ControlPanelWidget ||
            !settings_.extension_enabled(info.manifest.id)) {
            continue;
        }
        std::string error;
        std::unique_ptr<island::widgets::ExtensionRuntime> runtime =
            island::widgets::ExtensionRuntime::create(info.manifest, info.dir, notify, error);
        if (runtime == nullptr) {
            spdlog::warn("extension '{}' failed to load: {}", info.manifest.id, error);
            continue;
        }
        ExtensionRuntimeEntry entry;
        entry.id = info.manifest.id;
        for (const std::string& permission : info.manifest.permissions) {
            const bool granted =
                settings_.extension_permission_granted(info.manifest.id, permission);
            entry.granted[permission] = granted;
            runtime->set_permission(permission, granted);
        }
        entry.runtime = std::move(runtime);
        entry.runtime->refresh();
        extension_runtimes_.push_back(std::move(entry));
        spdlog::info("extension '{}' loaded", info.manifest.id);
    }
    control_panel_.mark_dirty();
    request_control_panel_redraw();
}

island::app::ExtensionTile App::extension_tile(const std::string& id) {
    island::app::ExtensionTile tile;
    tile.id = id;
    for (ExtensionRuntimeEntry& entry : extension_runtimes_) {
        if (entry.id != id || entry.runtime == nullptr) {
            continue;
        }
        const island::widgets::WidgetState state = entry.runtime->state();
        tile.title = state.title.empty() ? to_wide(entry.runtime->manifest().name) : state.title;
        tile.value = state.value;
        tile.detail = state.detail;
        tile.symbol = state.symbol;
        tile.on = state.on;
        tile.error = state.error;
        return tile;
    }
    return tile;
}

void App::on_extensions_wake() {
    for (ExtensionRuntimeEntry& entry : extension_runtimes_) {
        if (entry.runtime != nullptr) {
            entry.runtime->poll();
        }
    }
    control_panel_.mark_dirty();
    request_control_panel_redraw();
}

void App::on_control_panel_wake() {
    control_panel_.poll();
    request_control_panel_redraw();
}

bool App::register_flyout_hotkey(const std::string& text, std::string& error) {
    const auto parsed = island::launcher::parse_trigger(to_wide(text));
    if (!parsed) {
        error = "unknown key or combination";
        return false;
    }
    if (parsed->key == 0) {
        error = "add a key to the modifiers, for example Ctrl+Alt+C";
        return false;
    }
    UINT mods = MOD_NOREPEAT;
    if (parsed->ctrl) {
        mods |= MOD_CONTROL;
    }
    if (parsed->alt) {
        mods |= MOD_ALT;
    }
    if (parsed->shift) {
        mods |= MOD_SHIFT;
    }
    if (parsed->win) {
        mods |= MOD_WIN;
    }
    if (hwnd_ == nullptr || RegisterHotKey(hwnd_, kFlyoutHotkeyId, mods, parsed->key) == FALSE) {
        error = "Windows refused the hotkey (it may be in use by another app)";
        return false;
    }
    flyout_hotkey_registered_ = true;
    registered_flyout_text_ = text;
    spdlog::info("control panel hotkey {} registered", text);
    return true;
}

void App::unregister_flyout_hotkey() {
    if (flyout_hotkey_registered_ && hwnd_ != nullptr) {
        UnregisterHotKey(hwnd_, kFlyoutHotkeyId);
    }
    flyout_hotkey_registered_ = false;
    registered_flyout_text_.clear();
}

void App::request_control_panel_redraw() {
    if (control_panel_window_ != nullptr && control_panel_shown_) {
        control_panel_window_->request_redraw();
    }
}

void App::layout_control_panel_window() {
    if (control_panel_window_ == nullptr || control_panel_hwnd_ == nullptr) {
        return;
    }
    control_panel_dpi_ = dpi_;
    const float scale = control_panel_dpi_ / 96.0f;
    int width_px = std::max(1, static_cast<int>(std::lround(control_panel_.width_dip() * scale)));
    int height_px = std::max(1, static_cast<int>(std::lround(control_panel_.height_dip() * scale)));

    // Anchor under the Control Panel line slot, then clamp inside the monitor.
    island::shell::SurfaceLayout base;
    if (is_island_like(settings_.mode)) {
        base.width = row_content_width();
        base.main = island::ui::RectF{0.0f, 0.0f, base.width, island::shell::kIslandCompactHeight};
    } else {
        base.width = monitor_width_dip();
        const island::core::Layout& bar_layout = layout_for(island::core::AppMode::Bar);
        base.main = island::ui::RectF{0.0f, bar_layout.bar_padding, base.width,
                                      bar_layout.bar_padding + bar_layout.bar_height};
    }
    float anchor_dip = base.width * 0.5f;
    for (const RowSlot& item : row_slots(base)) {
        if (item.id == "controlpanel") {
            anchor_dip = (item.rect.left + item.rect.right) * 0.5f;
            break;
        }
    }
    int x = window_x_ + static_cast<int>(std::lround(anchor_dip * scale)) - width_px / 2;
    int y = window_y_ + static_cast<int>(std::lround((base.main.bottom + 8.0f) * scale));
    MONITORINFO monitor{};
    monitor.cbSize = sizeof(monitor);
    if (GetMonitorInfoW(MonitorFromWindow(hwnd_, MONITOR_DEFAULTTONEAREST), &monitor)) {
        const RECT& area = monitor.rcMonitor;
        const int gap_px = static_cast<int>(std::lround(8.0f * scale));
        // Tall layouts (extension rows) clamp to the monitor so the flyout never leaves the
        // work area; the default 14 tiles fit without clamping.
        width_px =
            std::min(width_px, std::max(1, static_cast<int>(area.right - area.left) - gap_px * 2));
        height_px =
            std::min(height_px, std::max(1, static_cast<int>(area.bottom - area.top) - gap_px * 2));
        x = std::clamp(x, static_cast<int>(area.left) + gap_px,
                       std::max(static_cast<int>(area.left) + gap_px,
                                static_cast<int>(area.right) - gap_px - width_px));
        y = std::clamp(y, static_cast<int>(area.top) + gap_px,
                       std::max(static_cast<int>(area.top) + gap_px,
                                static_cast<int>(area.bottom) - gap_px - height_px));
    }
    const bool resized =
        width_px != control_panel_width_px_ || height_px != control_panel_height_px_;
    control_panel_x_ = x;
    control_panel_y_ = y;
    control_panel_width_px_ = width_px;
    control_panel_height_px_ = height_px;
    SetWindowPos(control_panel_hwnd_, nullptr, x, y, width_px, height_px,
                 SWP_NOZORDER | SWP_NOACTIVATE);
    control_panel_window_->configure_surface(width_px, height_px, control_panel_dpi_);
    if (resized) {
        control_panel_backdrop_primed_ = false;
        control_panel_backdrop_fresh_ = false;
    }
}

void App::open_control_panel() {
    if (control_panel_window_ == nullptr || control_panel_hwnd_ == nullptr) {
        return;
    }
    if (launcher_open_ || launcher_shown_) {
        close_launcher();
    }
    control_panel_.reset_transient();
    control_panel_.reload();
    layout_control_panel_window();
    if (settings_.glass_mode != island::core::GlassMode::Off && !control_panel_capture_excluded_) {
        control_panel_capture_excluded_ =
            island::platform::exclude_window_from_capture(control_panel_hwnd_);
    }
    control_panel_backdrop_primed_ = false;
    control_panel_backdrop_fresh_ = false;
    if (control_panel_window_->renderer() != nullptr) {
        control_panel_window_->renderer()->clear_backdrop();
    }
    control_panel_shown_ = true;
    control_panel_dismissed_by_click_ = false;
    control_panel_window_->show(control_panel_x_, control_panel_y_, control_panel_width_px_,
                                control_panel_height_px_);
    control_panel_window_->focus();
    control_panel_focus_guard_ = true;
    request_control_panel_redraw();
}

void App::close_control_panel() {
    if (!control_panel_shown_) {
        return;
    }
    control_panel_shown_ = false;
    control_panel_focus_guard_ = false;
    control_panel_.reset_transient();
    const bool was_foreground =
        control_panel_hwnd_ != nullptr && GetForegroundWindow() == control_panel_hwnd_;
    if (control_panel_window_ != nullptr) {
        control_panel_window_->hide();
    }
    if (was_foreground && window_ != nullptr) {
        window_->focus();
    }
}

void App::toggle_control_panel() {
    if (control_panel_shown_) {
        close_control_panel();
    } else {
        open_control_panel();
    }
}

void App::render_control_panel_window(island::ui::Renderer& renderer, float paint_dpi) {
    (void)paint_dpi;
    control_panel_.set_dark(dark_variant_);
    control_panel_.render(renderer, effective_theme_, dark_variant_, settings_.glass_mode,
                          control_panel_dpi_);
}

void App::on_control_panel_key(UINT vk) {
    if (vk == VK_ESCAPE) {
        if (control_panel_.on_key(vk)) {
            return;
        }
        close_control_panel();
        return;
    }
    control_panel_.on_key(vk);
}

void App::on_control_panel_mouse_down(float x, float y) {
    control_panel_.on_mouse_down(x, y);
    request_control_panel_redraw();
}

void App::on_control_panel_mouse_move(float x, float y) {
    control_panel_.on_mouse_move(x, y);
    request_control_panel_redraw();
}

void App::on_control_panel_mouse_up(float x, float y) {
    control_panel_.on_mouse_up(x, y);
    request_control_panel_redraw();
}

void App::on_control_panel_focus_lost() {
    if (!control_panel_shown_ || !control_panel_focus_guard_) {
        return;
    }
    control_panel_focus_guard_ = false;
    control_panel_dismissed_by_click_ = true;
    close_control_panel();
}

void App::request_settings_redraw() {
    if (settings_window_ != nullptr && settings_shown_) {
        settings_window_->request_redraw();
    }
}

void App::layout_settings_window(bool initial) {
    if (settings_window_ == nullptr || settings_hwnd_ == nullptr || !initial) {
        return;
    }
    MONITORINFO monitor{};
    monitor.cbSize = sizeof(monitor);
    RECT area{0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN)};
    const HMONITOR handle = MonitorFromWindow(hwnd_, MONITOR_DEFAULTTONEAREST);
    if (GetMonitorInfoW(handle, &monitor)) {
        area = monitor.rcMonitor;
    }
    settings_dpi_ = dpi_ > 0.0f ? dpi_ : 96.0f;
    const float scale = settings_dpi_ / 96.0f;
    const int monitor_width = area.right - area.left;
    const int monitor_height = area.bottom - area.top;
    int width_px = std::max(1, static_cast<int>(std::lround(kSettingsDefaultWidth * scale)));
    int height_px = std::max(1, static_cast<int>(std::lround(kSettingsDefaultHeight * scale)));
    width_px = std::min(width_px, std::max(1, monitor_width - 40));
    height_px = std::min(height_px, std::max(1, monitor_height - 80));
    settings_x_ = area.left + (monitor_width - width_px) / 2;
    settings_y_ = area.top + (monitor_height - height_px) / 2;
    settings_width_px_ = width_px;
    settings_height_px_ = height_px;
    SetWindowPos(settings_hwnd_, nullptr, settings_x_, settings_y_, width_px, height_px,
                 SWP_NOZORDER | SWP_NOACTIVATE);
    settings_window_->configure_surface(width_px, height_px, settings_dpi_);
}

void App::open_settings_window() {
    if (settings_window_ == nullptr || settings_hwnd_ == nullptr) {
        return;
    }
    if (control_panel_shown_) {
        close_control_panel();
    }
    settings_ui_.set_pane(settings_.last_pane);
    settings_ui_.reset();
    if (!settings_placed_) {
        settings_dpi_ = dpi_;
        layout_settings_window(true);
        settings_placed_ = true;
    } else {
        // Keep the size and the place the user moved the window to.
        RECT rect{};
        if (GetWindowRect(settings_hwnd_, &rect)) {
            settings_x_ = rect.left;
            settings_y_ = rect.top;
            settings_width_px_ = std::max(1, static_cast<int>(rect.right - rect.left));
            settings_height_px_ = std::max(1, static_cast<int>(rect.bottom - rect.top));
        }
        settings_dpi_ = settings_window_->dpi();
        settings_window_->configure_surface(settings_width_px_, settings_height_px_, settings_dpi_);
    }
    if (settings_window_->renderer() != nullptr) {
        settings_window_->renderer()->clear_backdrop();
    }
    settings_shown_ = true;
    settings_window_->show(settings_x_, settings_y_, settings_width_px_, settings_height_px_);
    settings_window_->focus();
    request_settings_redraw();
}

void App::close_settings_window() {
    if (!settings_shown_) {
        return;
    }
    settings_shown_ = false;
    if (settings_window_ != nullptr) {
        settings_window_->hide();
    }
    settings_ui_.reset();
}

void App::render_settings_window(island::ui::Renderer& renderer, float paint_dpi) {
    (void)paint_dpi;
    const float dpi = settings_dpi_ > 0.0f ? settings_dpi_ : 96.0f;
    const float width_dip = static_cast<float>(std::max(1, settings_width_px_)) * 96.0f / dpi;
    const float height_dip = static_cast<float>(std::max(1, settings_height_px_)) * 96.0f / dpi;
    const island::app::SettingsData data = build_settings_data();
    settings_ui_.render(renderer, width_dip, height_dip, effective_theme_, dark_variant_, dpi,
                        data);
}

void App::on_settings_key(UINT vk) {
    settings_ui_.on_key(vk);
    request_settings_redraw();
}

void App::on_settings_char(wchar_t ch) {
    settings_ui_.on_char(ch);
    request_settings_redraw();
}

void App::on_settings_mouse_down(float x, float y) {
    settings_ui_.on_mouse_down(x, y);
    request_settings_redraw();
}

void App::on_settings_mouse_move(float x, float y) {
    settings_ui_.on_mouse_move(x, y);
    request_settings_redraw();
}

void App::on_settings_mouse_up(float x, float y) {
    settings_ui_.on_mouse_up(x, y);
    request_settings_redraw();
}

void App::on_settings_wheel(float delta, float x, float y) {
    settings_ui_.on_wheel(delta, x, y);
    request_settings_redraw();
}

void App::on_settings_message(UINT message, WPARAM wparam, LPARAM lparam) {
    if (message == WM_SIZE) {
        if (wparam == SIZE_MINIMIZED) {
            return;
        }
        const int width_px = LOWORD(lparam);
        const int height_px = HIWORD(lparam);
        if (width_px <= 0 || height_px <= 0) {
            return;
        }
        const bool resized = width_px != settings_width_px_ || height_px != settings_height_px_;
        settings_width_px_ = width_px;
        settings_height_px_ = height_px;
        this->settings_dpi_ = settings_window_ != nullptr ? settings_window_->dpi() : dpi_;
        if (resized) {
            if (settings_window_ != nullptr && settings_window_->renderer() != nullptr) {
                settings_window_->renderer()->clear_backdrop();
            }
            request_settings_redraw();
        }
        return;
    }
    if (message == WM_DPICHANGED) {
        const UINT dpi = HIWORD(wparam);
        if (dpi > 0) {
            settings_dpi_ = static_cast<float>(dpi);
        }
        if (settings_window_ != nullptr && settings_window_->renderer() != nullptr) {
            settings_window_->renderer()->clear_backdrop();
            settings_window_->renderer()->invalidate_text_cache();
        }
        request_settings_redraw();
    }
}

island::app::SettingsData App::build_settings_data() {
    island::app::SettingsData data;
    data.settings = settings_;
    data.version = to_wide(island::core::version());
    data.themes = list_theme_names();
    data.profiles = island::core::list_profiles(paths_.data_dir);
    data.safe_mode = false;

    struct ComponentDef {
        const char* id;
        const char* title;
    };
    static const ComponentDef component_defs[] = {
        {"clock", "Clock"},           {"weather", "Weather"},
        {"sysmon", "System monitor"}, {"volume", "Volume"},
        {"battery", "Battery"},       {"notes", "Notes"},
        {"timers", "Timers"},         {"worldclock", "World clock"},
        {"media", "Media"},           {"controlpanel", "Control Panel"},
        {"launcher", "Launcher"},
    };
    for (const ComponentDef& def : component_defs) {
        island::app::ComponentView view;
        view.id = def.id;
        view.title = def.title;
        view.enabled = settings_.component_enabled(view.id);
        auto option = [&](const std::string& key, const char* label,
                          std::vector<std::string> choices, const char* fallback) {
            island::app::ComponentOptionView opt;
            opt.component = view.id;
            opt.key = key;
            opt.label = label;
            opt.choices = std::move(choices);
            opt.value = settings_.option(view.id, key, fallback);
            if (std::find(opt.choices.begin(), opt.choices.end(), opt.value) == opt.choices.end()) {
                opt.choices.insert(opt.choices.begin(), opt.value);
            }
            view.options.push_back(std::move(opt));
        };
        if (view.id == "clock") {
            option("format", "Format", {"24h", "12h"}, "24h");
        } else if (view.id == "weather") {
            option("units", "Units", {"c", "f"}, "c");
        } else if (view.id == "sysmon") {
            option("metrics", "Metrics",
                   {"cpu,ram,gpu", "cpu,ram", "cpu,ram,gpu,disk", "cpu,ram,gpu,disk,net"},
                   "cpu,ram,gpu");
        } else if (view.id == "worldclock") {
            option("cities", "Cities",
                   {"tokyo,london,new-york", "london,new-york", "berlin,paris,london",
                    "tokyo,london,sydney"},
                   "tokyo,london,new-york");
        } else if (view.id == "timers") {
            option("minutes", "Default minutes", {"1", "3", "5", "10", "15", "30", "60"}, "5");
        }
        data.components.push_back(std::move(view));
    }

    if (extensions_ != nullptr) {
        for (const island::widgets::ExtensionInfo& info : extensions_->entries()) {
            island::app::ExtensionView view;
            view.id = info.manifest.id;
            view.name = info.manifest.name;
            view.version = info.manifest.version;
            view.type = std::string(island::widgets::to_string(info.manifest.type));
            view.author = info.manifest.author;
            view.description = info.manifest.description;
            view.error = info.error;
            view.enabled = settings_.extension_enabled(view.id);
            for (const std::string& permission : info.manifest.permissions) {
                const bool granted = settings_.extension_permission_granted(view.id, permission);
                view.permissions.emplace_back(permission, granted);
            }
            data.extensions.push_back(std::move(view));
        }
    }
    data.extension_message = extension_message_;
    data.profile_message = profile_message_;

    island::app::UpdateView& update = data.update;
    update.status = update_.status;
    update.message = update_.message;
    update.has_release = update_.has_release;
    update.downloading = update_.downloading;
    update.downloaded_file = update_.downloaded_file;
    if (update_.has_release) {
        const island::widgets::ReleaseInfo& release = update_.release;
        update.version = to_wide(release.version);
        update.date = release.published_at.size() >= 10
                          ? to_wide(release.published_at.substr(0, 10))
                          : to_wide(release.published_at);
        update.notes = island::widgets::parse_markdown(release.body);
        update.newer = island::widgets::is_newer(release.version, island::core::version());
        update.installer_available = !release.installer_url.empty();
    }

    // Live preview strip and Menu bar pane: both edit the active mode's layout.
    const island::core::Layout& layout = layout_for(settings_.mode);
    if (island::core::find_slot(layout, settings_selected_slot_) == nullptr) {
        settings_selected_slot_.clear();
    }
    data.bar_mode = settings_.mode == island::core::AppMode::Bar;
    data.mode_name = island::core::to_string(settings_.mode);
    data.row_align = layout.row_align;
    data.bar_height = layout.bar_height;
    data.bar_padding = layout.bar_padding;
    data.row_gap = layout.row_gap;
    data.icon_size = layout.icon_size;
    data.text_size = layout.text_size;
    data.selected_slot = settings_selected_slot_;
    for (const island::core::LayoutSlot& slot : layout.slots) {
        island::app::MenuSlotView view;
        view.id = slot.id;
        view.title = slot_title(slot.id);
        view.hidden = slot.hidden;
        view.icon_only = slot.icon_only;
        view.separator = slot.separator;
        view.enabled = slot.separator || settings_.component_enabled(slot.id);
        view.min_width = slot.min_width;
        data.menu_slots.push_back(std::move(view));
    }
    if (settings_window_ != nullptr && settings_window_->renderer() != nullptr) {
        island::ui::Renderer& renderer = *settings_window_->renderer();
        const float width_dip = static_cast<float>(std::max(1, settings_width_px_)) * 96.0f /
                                (settings_dpi_ > 0.0f ? settings_dpi_ : 96.0f);
        const island::ui::RectF content =
            island::app::SettingsWindow::preview_content_rect(width_dip);
        const PreviewGeom geom = preview_geometry(content, renderer);
        for (const RowSlot& row : row_slots(geom.surface, &renderer)) {
            island::app::PreviewItem item;
            item.id = row.id;
            item.title = slot_title(row.id);
            item.separator = row.separator;
            item.icon_only = row.icon_only;
            item.selected = row.id == settings_selected_slot_;
            item.rect = island::ui::RectF{geom.off_x + row.rect.left * geom.scale,
                                          geom.off_y + row.rect.top * geom.scale,
                                          geom.off_x + row.rect.right * geom.scale,
                                          geom.off_y + row.rect.bottom * geom.scale};
            data.preview_items.push_back(std::move(item));
        }
        for (const island::core::LayoutSlot& slot : layout.slots) {
            if (!slot.hidden) {
                continue;
            }
            island::app::PreviewItem item;
            item.id = slot.id;
            item.title = slot_title(slot.id);
            item.hidden = true;
            item.separator = slot.separator;
            item.icon_only = slot.icon_only;
            item.selected = slot.id == settings_selected_slot_;
            data.preview_hidden.push_back(std::move(item));
        }
        data.draw_preview = [this](island::ui::Renderer& renderer, const island::ui::RectF& rect) {
            render_layout_preview(renderer, rect);
        };
    } else {
        data.preview_message = L"Open the Settings window to see the live preview.";
    }
    return data;
}

island::app::SettingsActions App::make_settings_actions() {
    island::app::SettingsActions actions;
    actions.request_redraw = [this] { request_settings_redraw(); };
    actions.close_window = [this] { close_settings_window(); };
    actions.set_pane = [this](const std::string& pane) {
        settings_.last_pane = pane;
        save_settings();
        settings_ui_.set_pane(pane);
        request_settings_redraw();
    };
    actions.set_glass_mode = [this](island::core::GlassMode mode) {
        if (settings_.glass_mode == mode) {
            return;
        }
        const island::core::Settings previous = settings_;
        settings_.glass_mode = mode;
        save_settings();
        apply_live_settings(previous);
        redraw_all_windows();
    };
    actions.set_glass_strength = [this](float value) {
        value = std::clamp(value, 0.0f, 1.0f);
        if (std::fabs(settings_.glass_strength - value) < 0.002f) {
            return;
        }
        settings_.glass_strength = value;
        save_settings();
        refresh_presentation();
        redraw_all_windows();
    };
    actions.set_theme = [this](const std::string& choice) {
        std::vector<std::string> names = list_theme_names();
        if (names.empty()) {
            return;
        }
        std::size_t index = 0;
        for (std::size_t i = 0; i < names.size(); ++i) {
            if (names[i] == settings_.theme) {
                index = i;
                break;
            }
        }
        if (choice == "__next__") {
            index = (index + 1) % names.size();
        } else if (choice == "__prev__") {
            index = (index + names.size() - 1) % names.size();
        } else {
            for (std::size_t i = 0; i < names.size(); ++i) {
                if (names[i] == choice) {
                    index = i;
                    break;
                }
            }
        }
        if (names[index] != settings_.theme && load_theme_by_name(names[index])) {
            settings_.theme = names[index];
            save_settings();
            redraw_all_windows();
        }
    };
    actions.set_mode = [this](island::core::AppMode mode) { change_mode(mode); };
    actions.set_bar_position = [this](island::core::BarNotificationPosition position) {
        if (settings_.bar_notification_position == position) {
            return;
        }
        settings_.bar_notification_position = position;
        save_settings();
        refresh_surface(true);
        request_settings_redraw();
    };
    actions.set_launcher_trigger = [this](const std::string& text) {
        if (text == settings_.launcher_trigger) {
            return;
        }
        if (!island::launcher::parse_trigger(to_wide(text))) {
            spdlog::warn("launcher trigger '{}' is invalid; keeping '{}'", text,
                         settings_.launcher_trigger);
            request_settings_redraw();
            return;
        }
        settings_.launcher_trigger = text;
        save_settings();
        apply_launcher_trigger();
        request_settings_redraw();
    };
    actions.set_flyout_trigger = [this](const std::string& text) {
        if (text == settings_.flyout_trigger) {
            return;
        }
        const std::string old_text = settings_.flyout_trigger;
        unregister_flyout_hotkey();
        std::string error;
        if (!register_flyout_hotkey(text, error)) {
            spdlog::warn("flyout trigger '{}' rejected: {}", text, error);
            std::string fallback_error;
            if (!register_flyout_hotkey(old_text, fallback_error)) {
                spdlog::warn("could not restore flyout hotkey '{}': {}", old_text, fallback_error);
            }
            request_settings_redraw();
            return;
        }
        settings_.flyout_trigger = text;
        save_settings();
        request_settings_redraw();
    };
    actions.set_component_option = [this](const std::string& component_id, const std::string& key,
                                          const std::string& value) {
        const island::core::Settings previous = settings_;
        settings_.component_options[component_id][key] = value;
        save_settings();
        apply_live_settings(previous);
    };
    actions.set_component_enabled = [this](const std::string& id, bool enabled) {
        const island::core::Settings previous = settings_;
        settings_.components[id] = enabled;
        save_settings();
        apply_live_settings(previous);
    };
    actions.set_overlay = [this](bool on) {
        if (settings_.performance_overlay == on) {
            return;
        }
        const island::core::Settings previous = settings_;
        settings_.performance_overlay = on;
        save_settings();
        apply_live_settings(previous);
    };
    actions.profile_switch = [this](const std::string& name) {
        const island::core::ProfileResult result =
            island::core::switch_profile(paths_.data_dir, name);
        if (!result.ok) {
            MessageBoxW(settings_hwnd_, to_wide(result.error).c_str(), L"Switch profile",
                        MB_OK | MB_ICONWARNING);
            return;
        }
        reload_from_disk();
        settings_ui_.set_pane(settings_.last_pane);
        request_settings_redraw();
    };
    actions.profile_create = [this](const std::string& name) {
        const island::core::ProfileResult result =
            island::core::create_profile(paths_.data_dir, name);
        profile_message_ = result.ok ? std::wstring() : to_wide(result.error);
        request_settings_redraw();
    };
    actions.profile_rename = [this](const std::string& from, const std::string& to) {
        const island::core::ProfileResult result =
            island::core::rename_profile(paths_.data_dir, from, to);
        profile_message_ = result.ok ? std::wstring() : to_wide(result.error);
        reload_from_disk();
        request_settings_redraw();
    };
    actions.profile_duplicate = [this](const std::string& from) {
        const std::vector<std::string> existing = island::core::list_profiles(paths_.data_dir);
        std::string name = from + " Copy";
        for (int n = 2;
             std::find(existing.begin(), existing.end(), name) != existing.end() && n < 100; ++n) {
            name = from + " Copy " + std::to_string(n);
        }
        const island::core::ProfileResult result =
            island::core::duplicate_profile(paths_.data_dir, from, name);
        profile_message_ = result.ok ? std::wstring() : to_wide(result.error);
        request_settings_redraw();
    };
    actions.profile_delete = [this](const std::string& name) {
        if (name == "default") {
            profile_message_ = L"The default profile cannot be deleted.";
            request_settings_redraw();
            return;
        }
        if (name == settings_.active_profile) {
            profile_message_ = L"Switch to another profile before deleting this one.";
            request_settings_redraw();
            return;
        }
        const island::core::ProfileResult result =
            island::core::delete_profile(paths_.data_dir, name);
        profile_message_ = result.ok ? std::wstring() : to_wide(result.error);
        request_settings_redraw();
    };
    actions.export_profile = [this] {
        const std::wstring zip = pick_save_zip();
        if (zip.empty()) {
            return;
        }
        const island::core::ProfileResult result =
            island::core::export_profile(paths_.data_dir, zip);
        if (!result.ok) {
            MessageBoxW(settings_hwnd_, to_wide(result.error).c_str(), L"Export profile",
                        MB_OK | MB_ICONWARNING);
        }
        request_settings_redraw();
    };
    actions.import_profile = [this] {
        const std::wstring zip = pick_open_zip();
        if (zip.empty()) {
            return;
        }
        const island::core::ImportCheck check = island::core::inspect_profile_zip(zip);
        if (!check.ok) {
            MessageBoxW(settings_hwnd_, to_wide(check.error).c_str(), L"Import profile",
                        MB_OK | MB_ICONWARNING);
            return;
        }
        const std::wstring question =
            L"Import the profile '" + to_wide(check.profile) +
            L"'?\n\nThis overwrites settings, layouts and themes. Accounts and secrets are not "
            L"changed.";
        if (MessageBoxW(settings_hwnd_, question.c_str(), L"Import profile",
                        MB_YESNO | MB_ICONQUESTION) != IDYES) {
            return;
        }
        const island::core::ProfileResult result =
            island::core::import_profile(zip, paths_.data_dir);
        if (!result.ok) {
            MessageBoxW(settings_hwnd_, to_wide(result.error).c_str(), L"Import profile",
                        MB_OK | MB_ICONWARNING);
            return;
        }
        reload_from_disk();
        settings_ui_.set_pane(settings_.last_pane);
        request_settings_redraw();
    };
    actions.extension_install = [this] {
        if (extensions_ == nullptr) {
            return;
        }
        const std::wstring source = pick_extension_source();
        if (source.empty()) {
            return;
        }
        std::string error;
        if (extensions_->install(source, error)) {
            extension_message_ = L"Extension installed. Enable it to use it.";
            scan_extensions(true);
        } else {
            extension_message_ = L"Install failed: " + to_wide(error);
        }
        request_settings_redraw();
    };
    actions.extension_remove = [this](const std::string& id) {
        if (extensions_ == nullptr) {
            return;
        }
        const std::wstring question = L"Remove the extension '" + to_wide(id) + L"'?";
        if (MessageBoxW(settings_hwnd_, question.c_str(), L"Remove extension",
                        MB_YESNO | MB_ICONQUESTION) != IDYES) {
            return;
        }
        std::string error;
        if (extensions_->remove(id, error)) {
            settings_.extensions.erase(id);
            save_settings();
            extension_message_ = L"Extension removed.";
            scan_extensions(true);
            if (control_panel_shown_) {
                control_panel_.reload();
            }
        } else {
            extension_message_ = L"Remove failed: " + to_wide(error);
        }
        request_settings_redraw();
    };
    actions.extension_enable = [this](const std::string& id, bool enabled) {
        if (enabled && extensions_ != nullptr) {
            const island::widgets::ExtensionInfo* info = extensions_->find(id);
            if (info != nullptr && !info->error.empty()) {
                extension_message_ = L"This extension has a manifest error and cannot be enabled.";
                request_settings_redraw();
                return;
            }
            if (info != nullptr && !info->manifest.permissions.empty()) {
                std::wstring question =
                    L"Enable '" + to_wide(info->manifest.name.empty() ? id : info->manifest.name) +
                    L"'?\n\nIt asks for these permissions:\n";
                for (const std::string& permission : info->manifest.permissions) {
                    question += L"  \u2022 " + to_wide(permission) + L"\n";
                }
                question += L"\nYou can change each permission later in Settings > Extensions.";
                if (MessageBoxW(settings_hwnd_, question.c_str(), L"Enable extension",
                                MB_YESNO | MB_ICONQUESTION) != IDYES) {
                    return;
                }
            }
        }
        settings_.extensions[id] = enabled;
        save_settings();
        scan_extensions(false);
        reload_extension_runtimes();
        if (control_panel_shown_) {
            control_panel_.reload();
        }
        request_settings_redraw();
    };
    actions.extension_permission = [this](const std::string& id, const std::string& permission,
                                          bool granted) {
        settings_.extension_permissions[id][permission] = granted;
        save_settings();
        for (ExtensionRuntimeEntry& entry : extension_runtimes_) {
            if (entry.id == id && entry.runtime != nullptr) {
                entry.granted[permission] = granted;
                entry.runtime->set_permission(permission, granted);
                entry.runtime->refresh();
                break;
            }
        }
        request_settings_redraw();
    };
    actions.update_check = [this] { start_update_check(); };
    actions.update_install = [this] { start_update_download(); };

    actions.set_theme_variant = [this](const std::string& variant) {
        if (!island::core::theme_variant_valid(variant) || settings_.theme_variant == variant) {
            return;
        }
        settings_.theme_variant = variant;
        save_settings();
        refresh_presentation();
        redraw_all_windows();
    };
    actions.select_slot = [this](const std::string& id) {
        if (settings_selected_slot_ == id) {
            return;
        }
        settings_selected_slot_ = id;
        if (edit_mode_ && island::core::find_slot(layout_for(settings_.mode), id) != nullptr) {
            focused_id_ = id;
            if (window_ != nullptr) {
                window_->request_redraw();
            }
        }
        request_settings_redraw();
    };
    actions.preview_reorder = [this](const std::string& id, const std::string& neighbor,
                                     bool place_after) {
        island::core::Layout& layout = layout_for(settings_.mode);
        int from_index = -1;
        int neighbor_index = -1;
        for (std::size_t i = 0; i < layout.slots.size(); ++i) {
            if (layout.slots[i].id == id) {
                from_index = static_cast<int>(i);
            }
            if (layout.slots[i].id == neighbor) {
                neighbor_index = static_cast<int>(i);
            }
        }
        if (from_index < 0 || neighbor_index < 0 || from_index == neighbor_index) {
            return;
        }
        int target_index = neighbor_index + (place_after ? 1 : 0);
        if (from_index < target_index) {
            --target_index;
        }
        target_index = std::clamp(target_index, 0, static_cast<int>(layout.slots.size()) - 1);
        if (target_index == from_index) {
            return;
        }
        if (island::core::move_slot_order(layout, id, target_index)) {
            normalize_layout_order(layout);
            settings_selected_slot_ = id;
            settings_after_layout(false);
        }
    };
    actions.preview_set_hidden = [this](const std::string& id, bool hidden) {
        island::core::Layout& layout = layout_for(settings_.mode);
        island::core::LayoutSlot* slot = island::core::find_slot(layout, id);
        if (slot == nullptr || slot->separator || slot->hidden == hidden) {
            return;
        }
        slot->hidden = hidden;
        if (hidden && focused_id_ == id) {
            focused_id_.clear();
        }
        normalize_layout_order(layout);
        settings_after_layout(false);
    };
    actions.set_slot_hidden = actions.preview_set_hidden;
    actions.set_slot_icon_only = [this](const std::string& id, bool icon_only) {
        island::core::LayoutSlot* slot = island::core::find_slot(layout_for(settings_.mode), id);
        if (slot == nullptr || slot->separator || slot->icon_only == icon_only) {
            return;
        }
        slot->icon_only = icon_only;
        settings_after_layout(false);
    };
    actions.set_slot_min_width = [this](const std::string& id, float width) {
        island::core::LayoutSlot* slot = island::core::find_slot(layout_for(settings_.mode), id);
        if (slot == nullptr || slot->separator) {
            return;
        }
        width = std::clamp(width, 0.0f, 240.0f);
        if (std::fabs(slot->min_width - width) < 0.5f) {
            return;
        }
        slot->min_width = width;
        settings_after_layout(false);
    };
    actions.set_slot_order_step = [this](const std::string& id, int delta) {
        island::core::Layout& layout = layout_for(settings_.mode);
        int index = -1;
        for (std::size_t i = 0; i < layout.slots.size(); ++i) {
            if (layout.slots[i].id == id) {
                index = static_cast<int>(i);
                break;
            }
        }
        if (index < 0) {
            return;
        }
        const int target = index + delta;
        if (target < 0 || target >= static_cast<int>(layout.slots.size())) {
            return;
        }
        if (island::core::move_slot_order(layout, id, target)) {
            normalize_layout_order(layout);
            settings_after_layout(false);
        }
    };
    actions.add_separator_after = [this](const std::string& after) {
        island::core::Layout& layout = layout_for(settings_.mode);
        int index = static_cast<int>(layout.slots.size());
        if (!after.empty()) {
            for (std::size_t i = 0; i < layout.slots.size(); ++i) {
                if (layout.slots[i].id == after) {
                    index = static_cast<int>(i) + 1;
                    break;
                }
            }
        }
        const int clamped = std::clamp(index, 0, static_cast<int>(layout.slots.size()));
        const float x = clamped < static_cast<int>(layout.slots.size())
                            ? layout.slots[static_cast<std::size_t>(clamped)].x
                            : 0.0f;
        const std::string id =
            island::core::insert_separator(layout, static_cast<std::size_t>(clamped), x);
        if (id.empty()) {
            return;
        }
        normalize_layout_order(layout);
        settings_selected_slot_ = id;
        settings_after_layout(false);
    };
    actions.remove_slot = [this](const std::string& id) {
        island::core::Layout& layout = layout_for(settings_.mode);
        if (!island::core::remove_separator(layout, id)) {
            return;
        }
        if (settings_selected_slot_ == id) {
            settings_selected_slot_.clear();
        }
        if (focused_id_ == id) {
            focused_id_.clear();
        }
        normalize_layout_order(layout);
        settings_after_layout(false);
    };
    actions.reset_layout = [this] {
        const island::core::AppMode mode = settings_.mode;
        layout_for(mode) = island::core::default_layout(mode);
        settings_selected_slot_.clear();
        focused_id_.clear();
        settings_after_layout(true);
    };
    actions.set_layout_option = [this](const std::string& key, float value) {
        island::core::Layout& layout = layout_for(settings_.mode);
        bool bar_changed = false;
        if (key == "barHeight") {
            const float next =
                std::clamp(value, island::core::kMinBarHeight, island::core::kMaxBarHeight);
            if (std::fabs(layout.bar_height - next) < 0.01f) {
                return;
            }
            layout.bar_height = next;
            bar_changed = true;
        } else if (key == "barPadding") {
            const float next = std::clamp(value, 0.0f, island::core::kMaxBarPadding);
            if (std::fabs(layout.bar_padding - next) < 0.01f) {
                return;
            }
            layout.bar_padding = next;
            bar_changed = true;
        } else if (key == "rowGap") {
            const float next =
                std::clamp(value, island::core::kMinRowGap, island::core::kMaxRowGap);
            if (std::fabs(layout.row_gap - next) < 0.01f) {
                return;
            }
            layout.row_gap = next;
        } else if (key == "iconSize") {
            const float next =
                std::clamp(value, island::core::kMinIconSize, island::core::kMaxIconSize);
            if (std::fabs(layout.icon_size - next) < 0.01f) {
                return;
            }
            layout.icon_size = next;
        } else if (key == "textSize") {
            const float next = std::clamp(value, 0.0f, island::core::kMaxTextSize);
            if (std::fabs(layout.text_size - next) < 0.01f) {
                return;
            }
            layout.text_size = next;
        } else {
            return;
        }
        settings_after_layout(bar_changed);
    };
    actions.set_row_align = [this](const std::string& align) {
        if (!island::core::row_align_valid(align)) {
            return;
        }
        island::core::Layout& layout = layout_for(settings_.mode);
        if (layout.row_align == align) {
            return;
        }
        layout.row_align = align;
        normalize_layout_order(layout);
        settings_after_layout(false);
    };
    return actions;
}

void App::start_update_check() {
    if (update_.status == island::app::UpdateView::Status::Checking || update_.downloading) {
        return;
    }
    if (update_thread_.joinable()) {
        update_thread_.join();
    }
    update_.status = island::app::UpdateView::Status::Checking;
    update_.message = L"Checking for updates...";
    update_.has_release = false;
    update_.downloaded_file.clear();
    auto job = std::make_shared<UpdateJob>();
    job->download = false;
    update_job_ = job;
    const HWND hwnd = hwnd_;
    const auto alive = alive_;
    update_thread_ = std::thread([job, hwnd, alive] {
        island::widgets::ReleaseInfo info;
        std::string error;
        const bool ok = island::widgets::fetch_latest_release(info, error);
        {
            std::lock_guard<std::mutex> lock(job->mutex);
            job->release = std::move(info);
            job->ok = ok;
            job->error = error;
            job->done = true;
        }
        if (alive && alive->load() && hwnd != nullptr) {
            PostMessageW(hwnd, kMessageUpdate, 0, 0);
        }
    });
    request_settings_redraw();
}

void App::start_update_download() {
    if (update_.downloading || !update_.has_release || update_.release.installer_url.empty()) {
        return;
    }
    if (update_thread_.joinable()) {
        update_thread_.join();
    }
    update_.downloading = true;
    update_.message = L"Downloading the installer...";
    auto job = std::make_shared<UpdateJob>();
    job->download = true;
    job->release = update_.release;
    job->file = island::widgets::default_updates_dir();
    update_job_ = job;
    const HWND hwnd = hwnd_;
    const auto alive = alive_;
    update_thread_ = std::thread([job, hwnd, alive] {
        std::filesystem::path file;
        std::string error;
        const bool ok = island::widgets::download_installer(
            job->release, island::widgets::default_updates_dir(), file, error);
        {
            std::lock_guard<std::mutex> lock(job->mutex);
            job->file = file;
            job->ok = ok;
            job->error = error;
            job->done = true;
        }
        if (alive && alive->load() && hwnd != nullptr) {
            PostMessageW(hwnd, kMessageUpdate, 0, 0);
        }
    });
    request_settings_redraw();
}

void App::on_update_ready() {
    if (update_job_ == nullptr) {
        return;
    }
    bool done = false;
    bool ok = false;
    bool download = false;
    std::string error;
    island::widgets::ReleaseInfo release;
    std::filesystem::path file;
    {
        std::lock_guard<std::mutex> lock(update_job_->mutex);
        done = update_job_->done;
        ok = update_job_->ok;
        download = update_job_->download;
        error = update_job_->error;
        release = update_job_->release;
        file = update_job_->file;
    }
    if (!done) {
        return;
    }
    if (update_thread_.joinable()) {
        update_thread_.join();
    }
    update_job_.reset();
    if (download) {
        update_.downloading = false;
        if (ok) {
            update_.status = island::app::UpdateView::Status::Done;
            update_.message = L"Installer downloaded. Starting it now.";
            update_.downloaded_file = file.wstring();
            const HINSTANCE started =
                ShellExecuteW(nullptr, L"open", file.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
            if (reinterpret_cast<INT_PTR>(started) <= 32) {
                update_.status = island::app::UpdateView::Status::Error;
                update_.message = L"The installer could not be started: " + file.wstring();
            }
        } else {
            update_.status = island::app::UpdateView::Status::Error;
            update_.message = L"Download failed: " + to_wide(error);
        }
    } else if (ok && release.valid) {
        update_.has_release = true;
        update_.release = std::move(release);
        update_.status = island::app::UpdateView::Status::Done;
        update_.message =
            island::widgets::is_newer(update_.release.version, island::core::version())
                ? L"A newer version is available."
                : L"You are on the latest version.";
    } else {
        update_.status = island::app::UpdateView::Status::Error;
        update_.has_release = false;
        update_.message = L"Could not check for updates: " + to_wide(error);
    }
    request_settings_redraw();
}

std::wstring App::pick_save_zip() {
    IFileSaveDialog* dialog = nullptr;
    if (FAILED(CoCreateInstance(CLSID_FileSaveDialog, nullptr, CLSCTX_INPROC_SERVER,
                                IID_PPV_ARGS(&dialog)))) {
        return {};
    }
    const COMDLG_FILTERSPEC filter[] = {{L"Profile archive (*.zip)", L"*.zip"}};
    dialog->SetFileTypes(1, filter);
    dialog->SetDefaultExtension(L"zip");
    dialog->SetFileName(L"dynamic-island-profile.zip");
    std::wstring result;
    if (SUCCEEDED(dialog->Show(settings_hwnd_ != nullptr ? settings_hwnd_ : hwnd_))) {
        IShellItem* item = nullptr;
        if (SUCCEEDED(dialog->GetResult(&item)) && item != nullptr) {
            PWSTR path = nullptr;
            if (SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &path)) && path != nullptr) {
                result = path;
                CoTaskMemFree(path);
            }
            item->Release();
        }
    }
    dialog->Release();
    return result;
}

std::wstring App::pick_open_zip() {
    IFileOpenDialog* dialog = nullptr;
    if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER,
                                IID_PPV_ARGS(&dialog)))) {
        return {};
    }
    const COMDLG_FILTERSPEC filter[] = {{L"Profile archive (*.zip)", L"*.zip"}};
    dialog->SetFileTypes(1, filter);
    DWORD options = 0;
    dialog->GetOptions(&options);
    dialog->SetOptions(options | FOS_FILEMUSTEXIST | FOS_FORCEFILESYSTEM);
    std::wstring result;
    if (SUCCEEDED(dialog->Show(settings_hwnd_ != nullptr ? settings_hwnd_ : hwnd_))) {
        IShellItem* item = nullptr;
        if (SUCCEEDED(dialog->GetResult(&item)) && item != nullptr) {
            PWSTR path = nullptr;
            if (SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &path)) && path != nullptr) {
                result = path;
                CoTaskMemFree(path);
            }
            item->Release();
        }
    }
    dialog->Release();
    return result;
}

std::wstring App::pick_extension_source() {
    IFileOpenDialog* dialog = nullptr;
    if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER,
                                IID_PPV_ARGS(&dialog)))) {
        return {};
    }
    const COMDLG_FILTERSPEC filter[] = {
        {L"Extension (*.zip)", L"*.zip"},
        {L"Extension folder (pick manifest.json)", L"manifest.json"}};
    dialog->SetFileTypes(2, filter);
    DWORD options = 0;
    dialog->GetOptions(&options);
    dialog->SetOptions(options | FOS_FILEMUSTEXIST | FOS_FORCEFILESYSTEM);
    dialog->SetTitle(L"Install extension from a zip or a folder");
    std::wstring result;
    if (SUCCEEDED(dialog->Show(settings_hwnd_ != nullptr ? settings_hwnd_ : hwnd_))) {
        IShellItem* item = nullptr;
        if (SUCCEEDED(dialog->GetResult(&item)) && item != nullptr) {
            PWSTR path = nullptr;
            if (SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &path)) && path != nullptr) {
                result = path;
                CoTaskMemFree(path);
            }
            item->Release();
        }
    }
    dialog->Release();
    if (!result.empty()) {
        const std::filesystem::path picked(result);
        if (_wcsicmp(picked.filename().c_str(), L"manifest.json") == 0) {
            result = picked.parent_path().wstring();
        }
    }
    return result;
}

void App::init_m4() {
    std::string error;
    extensions_ =
        std::make_unique<island::widgets::ExtensionManager>(paths_.data_dir / "extensions");
    scan_extensions(false);
    reload_extension_runtimes();

    control_panel_window_ = island::ui::Window::create(
        instance_, kControlPanelWindowClass, L"dynamic-island control panel", *gfx_, error);
    if (control_panel_window_ == nullptr) {
        spdlog::error("control panel window creation failed: {}", error);
    } else {
        control_panel_hwnd_ = control_panel_window_->hwnd();
        control_panel_dpi_ = control_panel_window_->dpi();
        control_panel_window_->renderer()->set_font_family(to_wide(theme_.typography.family));
        island::ui::Window::Callbacks callbacks;
        callbacks.prepare = [this] {
            if (control_panel_backdrop_fresh_) {
                control_panel_backdrop_fresh_ = false;
                return;
            }
            if (control_panel_window_ != nullptr) {
                update_backdrop_for(*control_panel_window_, control_panel_hwnd_, control_panel_x_,
                                    control_panel_y_, control_panel_backdrop_primed_,
                                    control_panel_dpi_);
            }
        };
        callbacks.paint = [this](island::ui::Renderer& renderer, float paint_dpi) {
            render_control_panel_window(renderer, paint_dpi);
        };
        callbacks.key_down = [this](UINT vk) { on_control_panel_key(vk); };
        callbacks.mouse_down = [this](float x, float y) { on_control_panel_mouse_down(x, y); };
        callbacks.mouse_move = [this](float x, float y) { on_control_panel_mouse_move(x, y); };
        callbacks.mouse_up = [this](float x, float y) { on_control_panel_mouse_up(x, y); };
        callbacks.focus_lost = [this] { on_control_panel_focus_lost(); };
        callbacks.close_requested = [this] { close_control_panel(); };
        control_panel_window_->set_callbacks(std::move(callbacks));
    }

    island::app::ControlPanelHost host;
    host.layouts_dir = paths_.layouts_dir;
    const HWND hwnd = hwnd_;
    const auto alive = alive_;
    host.wake = [alive, hwnd] {
        if (alive && alive->load() && hwnd != nullptr) {
            PostMessageW(hwnd, kMessageControlPanelWake, 0, 0);
        }
    };
    host.open_settings = [this] {
        close_control_panel();
        open_settings_window();
    };
    host.toggle_notes = [this] {
        close_control_panel();
        if (notes_open_) {
            close_notes();
        } else {
            open_notes();
            if (window_ != nullptr) {
                window_->focus();
            }
        }
    };
    host.toggle_launcher = [this] {
        close_control_panel();
        if (launcher_open_) {
            close_launcher();
        } else {
            open_launcher();
        }
    };
    host.start_timers = [this] {
        close_control_panel();
        if (auto* timers = component("timers")) {
            timers->activate();
            for (ComponentEntry& entry : components_) {
                if (entry.id == "timers") {
                    update_due(entry);
                }
            }
            focused_id_ = "timers";
            refresh_surface(true);
            if (window_ != nullptr) {
                window_->focus();
            }
        }
    };
    host.close_flyout = [this] { close_control_panel(); };
    host.open_world_clock = [this] {
        close_control_panel();
        std::wstring body;
        if (auto* clock = component("worldclock")) {
            const island::components::Snapshot snap = clock->snapshot();
            body = snap.detail.empty() ? snap.value : snap.detail;
        }
        if (body.empty()) {
            body = L"Open Settings > Components to configure the world clock.";
        }
        show_notification(L"World clock", body, 8000);
    };
    host.app_dark = [this] { return dark_variant_; };
    host.set_app_dark = [this](bool dark) {
        const std::string variant = dark ? "dark" : "light";
        if (settings_.theme_variant == variant) {
            return;
        }
        settings_.theme_variant = variant;
        save_settings();
        refresh_presentation();
        redraw_all_windows();
    };
    host.layout_changed = [this] {
        layout_control_panel_window();
        request_control_panel_redraw();
    };
    host.media_state = [this]() -> island::app::MediaTileState {
        island::app::MediaTileState state;
        if (auto* media = component("media")) {
            const island::components::Snapshot snap = media->snapshot();
            state.available = snap.detail != L"Nothing playing";
            state.playing = snap.symbol == L"\uE769";
            state.title = snap.compact.empty() ? snap.value : snap.compact;
            state.detail = state.available ? snap.detail : std::wstring();
        }
        return state;
    };
    host.media_command = [this](int command) {
        auto* media = component("media");
        if (media == nullptr) {
            return;
        }
        if (command == 0) {
            media->activate();
        } else if (command == 1) {
            media->secondary();
        } else {
            media->handle_key(L'b');
        }
        control_panel_.mark_dirty();
        request_control_panel_redraw();
    };
    host.extension_ids = [this] {
        std::vector<std::string> ids;
        for (const ExtensionRuntimeEntry& entry : extension_runtimes_) {
            if (entry.runtime != nullptr &&
                entry.runtime->manifest().type ==
                    island::widgets::ExtensionType::ControlPanelWidget) {
                ids.push_back(entry.id);
            }
        }
        return ids;
    };
    host.extension_tile = [this](const std::string& id) { return extension_tile(id); };
    host.extension_click = [this](const std::string& id) {
        for (ExtensionRuntimeEntry& entry : extension_runtimes_) {
            if (entry.id == id && entry.runtime != nullptr) {
                entry.runtime->click();
                entry.runtime->poll();
                break;
            }
        }
        control_panel_.mark_dirty();
        request_control_panel_redraw();
    };
    control_panel_.init(std::move(host));

    settings_window_ = island::ui::Window::create(instance_, kSettingsWindowClass,
                                                  L"dynamic-island settings", *gfx_, error, true);
    if (settings_window_ == nullptr) {
        spdlog::error("settings window creation failed: {}", error);
    } else {
        settings_hwnd_ = settings_window_->hwnd();
        settings_dpi_ = settings_window_->dpi();
        settings_window_->renderer()->set_font_family(to_wide(theme_.typography.family));
        island::ui::Window::Callbacks callbacks;
        callbacks.paint = [this](island::ui::Renderer& renderer, float paint_dpi) {
            render_settings_window(renderer, paint_dpi);
        };
        callbacks.key_down = [this](UINT vk) { on_settings_key(vk); };
        callbacks.character = [this](wchar_t ch) { on_settings_char(ch); };
        callbacks.mouse_down = [this](float x, float y) { on_settings_mouse_down(x, y); };
        callbacks.mouse_move = [this](float x, float y) { on_settings_mouse_move(x, y); };
        callbacks.mouse_up = [this](float x, float y) { on_settings_mouse_up(x, y); };
        callbacks.mouse_wheel = [this](float delta, float x, float y) {
            on_settings_wheel(delta, x, y);
        };
        callbacks.close_requested = [this] { close_settings_window(); };
        callbacks.message = [this](UINT message, WPARAM wparam, LPARAM lparam) {
            on_settings_message(message, wparam, lparam);
        };
        settings_window_->set_callbacks(std::move(callbacks));
        settings_window_->set_drag_area(46.0f, 56.0f);
        settings_ui_.init(make_settings_actions(), settings_dpi_);
    }

    std::string hotkey_error;
    if (!register_flyout_hotkey(settings_.flyout_trigger, hotkey_error)) {
        spdlog::warn("flyout trigger '{}' failed: {}", settings_.flyout_trigger, hotkey_error);
        if (settings_.flyout_trigger != "Ctrl+Alt+C" &&
            register_flyout_hotkey("Ctrl+Alt+C", hotkey_error)) {
            settings_.flyout_trigger = "Ctrl+Alt+C";
            save_settings();
        }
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
        launcher_backdrop_primed_ = false;
        launcher_backdrop_fresh_ = false;
        control_panel_backdrop_primed_ = false;
        control_panel_backdrop_fresh_ = false;
        island::ui::Window* windows[] = {window_.get(), launcher_window_.get(),
                                         control_panel_window_.get(), settings_window_.get()};
        for (island::ui::Window* w : windows) {
            if (w != nullptr && w->renderer() != nullptr) {
                w->renderer()->clear_backdrop();
            }
        }
        apply_capture_exclusion();
        request_launcher_redraw();
        request_control_panel_redraw();
        request_settings_redraw();
        spdlog::info("glass mode -> {}", island::core::to_string(settings_.glass_mode));
    }
    if (settings_.glass_strength != previous.glass_strength) {
        refresh_presentation();
    }
    if (settings_.components != previous.components) {
        sync_components();
        refresh_launcher_entries();
        request_launcher_redraw();
    }
    if (settings_.component_options != previous.component_options) {
        for (ComponentEntry& entry : components_) {
            if (entry.started && entry.component) {
                entry.component->stop();
            }
            entry.started = false;
            entry.due_ms = 0;
        }
        sync_components();
        refresh_launcher_entries();
        request_launcher_redraw();
    }
    if (settings_.extensions != previous.extensions) {
        scan_extensions(false);
        reload_extension_runtimes();
        if (control_panel_shown_) {
            control_panel_.reload();
        }
    }
    if (settings_.launcher_trigger != previous.launcher_trigger) {
        apply_launcher_trigger();
        spdlog::info("launcher trigger -> {}", settings_.launcher_trigger);
    }
    if (settings_.flyout_trigger != previous.flyout_trigger &&
        settings_.flyout_trigger != registered_flyout_text_) {
        const std::string old_text = registered_flyout_text_;
        unregister_flyout_hotkey();
        std::string error;
        if (!register_flyout_hotkey(settings_.flyout_trigger, error)) {
            spdlog::warn("flyout trigger '{}' rejected: {}", settings_.flyout_trigger, error);
            settings_.flyout_trigger = old_text.empty() ? previous.flyout_trigger : old_text;
            if (!register_flyout_hotkey(settings_.flyout_trigger, error)) {
                spdlog::warn("could not restore flyout hotkey: {}", error);
            }
            save_settings();
        }
    }
    if (settings_.theme_variant != previous.theme_variant) {
        refresh_presentation();
        redraw_all_windows();
    }
    if (settings_.mode != previous.mode) {
        edit_mode_ = false;
        notes_open_ = false;
        focused_id_.clear();
        settings_selected_slot_.clear();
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
    const int old_pad = glass_pad_px(effective_theme_, dpi_);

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
            apply_theme_to_renderers();
            request_launcher_redraw();
            request_control_panel_redraw();
            request_settings_redraw();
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
                if (mode == island::core::AppMode::Bar) {
                    update_app_bar();
                }
                refresh_surface(true);
            }
        } else {
            spdlog::error("layout reload failed for {}, keeping last good layout: {}",
                          island::core::to_string(mode), error);
        }
    }

    if (control_panel_shown_) {

        control_panel_.reload();
        layout_control_panel_window();
        request_control_panel_redraw();
    }
    if (settings_shown_ && settings_.last_pane != settings_ui_.pane()) {
        settings_ui_.set_pane(settings_.last_pane);
    }

    apply_capture_exclusion();
    if (glass_pad_px(effective_theme_, dpi_) != old_pad) {
        backdrop_primed_ = false;
        backdrop_fresh_ = false;
        launcher_backdrop_primed_ = false;
        launcher_backdrop_fresh_ = false;
        control_panel_backdrop_primed_ = false;
        control_panel_backdrop_fresh_ = false;
        island::ui::Window* windows[] = {window_.get(), launcher_window_.get(),
                                         control_panel_window_.get(), settings_window_.get()};
        for (island::ui::Window* w : windows) {
            if (w != nullptr && w->renderer() != nullptr) {
                w->renderer()->clear_backdrop();
            }
        }
    }
    if (window_ != nullptr) {
        refresh_surface(true);
    }
    request_launcher_redraw();
    request_settings_redraw();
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
    if (options.glass_lab) {
        const int result = island::app::run_glass_lab(instance);
        CoUninitialize();
        return result;
    }
    App app;
    const int result = app.run(instance, options);
    CoUninitialize();
    return result;
}
