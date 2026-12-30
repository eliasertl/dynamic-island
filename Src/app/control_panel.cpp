#include "control_panel.hpp"

#include "island/core/text.hpp"
#include "island/platform/brightness.hpp"
#include "island/platform/quick_settings.hpp"
#include "island/platform/volume.hpp"

#include <shellapi.h>
#include <spdlog/spdlog.h>
#include <windows.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <mutex>

namespace island::app {
namespace {

constexpr float kControlPanelPad = island::shell::kControlPanelPad;
constexpr float kEditButtonHeight = 28.0f;
constexpr float kEditButtonWidth = 128.0f;
constexpr float kEditButtonGap = 8.0f;

const std::map<std::string, std::pair<const wchar_t*, const wchar_t*>>& builtin_widgets() {
    static const std::map<std::string, std::pair<const wchar_t*, const wchar_t*>> table = {
        {"wifi", {L"\uE701", L"Wi-Fi"}},
        {"bluetooth", {L"\uE702", L"Bluetooth"}},
        {"airplane", {L"\uE709", L"Airplane"}},
        {"focus", {L"\uE708", L"Focus"}},
        {"darkmode", {L"\uE793", L"Dark mode"}},
        {"nightlight", {L"\uE706", L"Night light"}},
        {"media", {L"\uE768", L"Media"}},
        {"display", {L"\uE706", L"Display"}},
        {"sound", {L"\uE767", L"Sound"}},
        {"snip", {L"\uE722", L"Snipping Tool"}},
        {"calculator", {L"\uE8EF", L"Calculator"}},
        {"clock", {L"\uE823", L"Clock"}},
        {"camera", {L"\uE722", L"Camera"}},
        {"timers", {L"\uE916", L"Timers"}},
        {"notes", {L"\uE70B", L"Notes"}},
        {"launcher", {L"\uE71D", L"Launcher"}},
        {"settings", {L"\uE713", L"Settings"}},
    };
    return table;
}

std::wstring to_wide(std::string_view text) {
    return island::core::utf8_to_wide(text);
}

bool contains(const island::ui::RectF& rect, float x, float y) {
    return x >= rect.left && x <= rect.right && y >= rect.top && y <= rect.bottom;
}

island::core::Color with_alpha(island::core::Color color, float alpha) {
    color.a = alpha;
    return color;
}

island::core::Color mix(const island::core::Color& a, const island::core::Color& b, float t) {
    return island::core::Color{a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t,
                               a.a + (b.a - a.a) * t};
}

std::wstring percent_text(int value) {
    return std::to_wstring(value) + L"%";
}

std::array<island::ui::RectF, 3> media_button_rects(const island::ui::RectF& rect) {
    const float size = 32.0f;
    const float gap = 8.0f;
    const float total = size * 3.0f + gap * 2.0f;
    const float left = rect.left + (rect.width() - total) * 0.5f;
    const float top = rect.bottom - size - 8.0f;
    return {island::ui::RectF{left, top, left + size, top + size},
            island::ui::RectF{left + size + gap, top, left + size * 2.0f + gap, top + size},
            island::ui::RectF{left + (size + gap) * 2.0f, top, left + (size + gap) * 2.0f + size,
                              top + size}};
}

} // namespace

struct ControlPanel::WorkerState {
    std::mutex mutex;
    bool cancelled = false;
    bool applied = false;
    bool have_radios = false;
    platform::RadioStates radios;
    bool have_focus = false;
    platform::ToggleState focus;
    bool have_dark = false;
    platform::ToggleState dark;
    bool have_night = false;
    platform::ToggleState night;
};

ControlPanel::ControlPanel() = default;

ControlPanel::~ControlPanel() {
    if (worker_ != nullptr) {
        std::lock_guard<std::mutex> lock(worker_->mutex);
        worker_->cancelled = true;
    }
    if (worker_thread_.joinable()) {
        worker_thread_.join();
    }
}

void ControlPanel::init(ControlPanelHost host, float dpi) {
    host_ = std::move(host);
    dpi_ = dpi;
    load_layout();
    refresh_media_and_media_volume();
}

void ControlPanel::set_dpi(float dpi) {
    dpi_ = dpi;
}

shell::DesktopGrid ControlPanel::grid() const {
    const platform::DesktopGrid live = platform::desktop_grid(dpi_);
    shell::DesktopGrid result;
    result.cell_size = std::clamp(live.cell_size, 32.0f, 152.0f);
    result.gap = std::clamp(live.gap, 4.0f, 24.0f);
    return result;
}

float ControlPanel::width_dip() const {
    const shell::DesktopGrid g = grid();
    return shell::control_panel_width(g.cell_size, g.gap);
}

float ControlPanel::height_dip() const {
    const shell::DesktopGrid g = grid();
    return shell::control_panel_height(g.cell_size, g.gap, shell::control_panel_rows(layout_)) +
           kEditButtonGap + kEditButtonHeight;
}

void ControlPanel::load_layout() {
    const std::filesystem::path file = host_.layouts_dir / "controlpanel.json";
    std::error_code ec;
    std::string error;
    shell::ControlPanelLayout loaded;
    bool loaded_ok = false;
    if (std::filesystem::exists(file, ec)) {
        if (shell::load_control_panel_layout(file, loaded, error)) {
            loaded_ok = true;
        } else {
            spdlog::warn("Control Panel layout load failed: {}; using defaults", error);
        }
    }
    if (!loaded_ok) {
        loaded = shell::default_control_panel_layout();
        if (!shell::save_control_panel_layout(file, loaded, error)) {
            spdlog::warn("Control Panel layout seed failed: {}", error);
        }
    }
    layout_ = std::move(loaded);
    // Extension widgets join the grid at the first free cell.
    std::vector<std::string> ids;
    if (host_.extension_ids) {
        ids = host_.extension_ids();
    }
    if (shell::ensure_control_tiles(layout_, ids)) {
        save_layout();
    }
    layout_loaded_ = true;
    dirty_ = true;
}

void ControlPanel::save_layout() {
    std::string error;
    const std::filesystem::path file = host_.layouts_dir / "controlpanel.json";
    if (!shell::save_control_panel_layout(file, layout_, error)) {
        spdlog::warn("Control Panel layout save failed: {}", error);
    }
}

void ControlPanel::reload() {
    load_layout();
    refresh_media_and_media_volume();
    refresh_states();
}

void ControlPanel::refresh_media_and_media_volume() {
    if (host_.media_state) {
        media_ = host_.media_state();
    }
    platform::VolumeState volume;
    volume_available_ = platform::get_volume(volume);
    if (volume_available_) {
        volume_ = volume.level;
        volume_muted_ = volume.muted;
    }
    brightness_available_ = platform::get_brightness(brightness_) && brightness_ >= 0;
    const platform::ToggleState dark = platform::get_dark_mode();
    if (dark.available) {
        darkmode_ = dark;
    }
    const platform::ToggleState night = platform::get_night_light();
    if (night.available) {
        nightlight_ = night;
    }
}

void ControlPanel::run_job(std::function<void(std::shared_ptr<WorkerState>)> job) {
    if (worker_thread_.joinable()) {
        worker_thread_.join();
    }
    auto state = std::make_shared<WorkerState>();
    worker_ = state;
    auto wake = host_.wake;
    worker_thread_ = std::thread([state, wake, job = std::move(job)] {
        job(state);
        if (wake) {
            wake();
        }
    });
}

void ControlPanel::refresh_states() {
    run_job([](std::shared_ptr<WorkerState> state) {
        const platform::RadioStates radios = platform::get_radio_states();
        const platform::ToggleState focus = platform::get_focus();
        const platform::ToggleState dark = platform::get_dark_mode();
        const platform::ToggleState night = platform::get_night_light();
        std::lock_guard<std::mutex> lock(state->mutex);
        if (state->cancelled) {
            return;
        }
        state->radios = radios;
        state->have_radios = true;
        state->focus = focus;
        state->have_focus = true;
        state->dark = dark;
        state->have_dark = true;
        state->night = night;
        state->have_night = true;
    });
}

void ControlPanel::poll() {
    if (worker_thread_.joinable()) {
        worker_thread_.join();
    }
    if (worker_ == nullptr) {
        return;
    }
    std::lock_guard<std::mutex> lock(worker_->mutex);
    if (worker_->cancelled || worker_->applied) {
        return;
    }
    worker_->applied = true;
    if (worker_->have_radios) {
        wifi_ = worker_->radios.wifi;
        bluetooth_ = worker_->radios.bluetooth;
        airplane_ = worker_->radios.airplane;
        if (!wifi_.available) {
            wifi_.detail = L"Unavailable";
        }
    }
    if (worker_->have_focus) {
        focus_ = worker_->focus;
        if (!focus_.available) {
            focus_.detail = L"Unavailable";
        }
    }
    if (worker_->have_dark && worker_->dark.available) {
        darkmode_ = worker_->dark;
    }
    if (worker_->have_night && worker_->night.available) {
        nightlight_ = worker_->night;
    }
    pending_.clear();
    dirty_ = true;
}

void ControlPanel::set_edit_mode(bool edit) {
    if (!edit && dragging_) {
        dragging_ = false;
        drag_tile_.clear();
    }
    edit_mode_ = edit;
}

void ControlPanel::reset_transient() {
    edit_mode_ = false;
    dragging_ = false;
    drag_tile_.clear();
    slider_drag_.clear();
}

bool ControlPanel::is_extension_id(const std::string& id) const {
    if (builtin_widgets().count(id) > 0) {
        return false;
    }
    if (host_.extension_ids) {
        for (const std::string& ext : host_.extension_ids()) {
            if (ext == id) {
                return true;
            }
        }
    }
    return false;
}

void ControlPanel::toggle_radio(const std::string& id) {
    pending_ = id;
    dirty_ = true;
    const bool wifi_on = id == "wifi" ? !wifi_.on : wifi_.on;
    const bool bt_on = id == "bluetooth" ? !bluetooth_.on : bluetooth_.on;
    bool airplane_on = false;
    if (id == "airplane") {
        airplane_on = !airplane_.on;
    }
    // Turning a radio on while airplane mode is on leaves airplane mode first.
    const bool any_on = id == "airplane" ? !airplane_on : (wifi_on || bt_on);
    run_job([wifi_on, bt_on, airplane_on, any_on, id](std::shared_ptr<WorkerState> state) {
        std::string error;
        const platform::RadioStates before = platform::get_radio_states();
        bool target_wifi = wifi_on;
        bool target_bt = bt_on;
        bool target_airplane = airplane_on;
        if (id == "airplane") {
            target_wifi = !airplane_on && before.wifi.on;
            target_bt = !airplane_on && before.bluetooth.on;
            if (!airplane_on && !before.wifi.available) {
                target_wifi = true;
            }
            if (!airplane_on && !before.bluetooth.available) {
                target_bt = true;
            }
        } else if (airplane_on && any_on) {
            target_airplane = false;
        }
        if (!platform::set_radio(target_wifi, target_bt, target_airplane, error)) {
            spdlog::warn("Control Panel toggle '{}' failed: {}", id, error);
        }
        const platform::RadioStates radios = platform::get_radio_states();
        std::lock_guard<std::mutex> lock(state->mutex);
        state->radios = radios;
        state->have_radios = true;
    });
}

void ControlPanel::toggle_widget(const std::string& id, const island::ui::RectF& rect) {
    (void)rect;
    last_error_.clear();
    if (is_extension_id(id)) {
        // Extension tiles call click() in the app and then request a redraw.
        if (host_.extension_click) {
            host_.extension_click(id);
        }
        return;
    }
    if (id == "wifi" || id == "bluetooth" || id == "airplane") {
        toggle_radio(id);
        return;
    }
    if (id == "darkmode") {
        const bool target = !darkmode_.on;
        pending_ = id;
        dirty_ = true;
        run_job([target](std::shared_ptr<WorkerState> state) {
            platform::set_dark_mode(target);
            const platform::ToggleState dark = platform::get_dark_mode();
            if (dark.available) {
                std::lock_guard<std::mutex> lock(state->mutex);
                state->dark = dark;
                state->have_dark = true;
            }
        });
        return;
    }
    if (id == "nightlight") {
        if (!nightlight_.available) {
            return;
        }
        const bool target = !nightlight_.on;
        pending_ = id;
        dirty_ = true;
        run_job([target](std::shared_ptr<WorkerState> state) {
            platform::set_night_light(target);
            const platform::ToggleState night = platform::get_night_light();
            if (night.available) {
                std::lock_guard<std::mutex> lock(state->mutex);
                state->night = night;
                state->have_night = true;
            }
        });
        return;
    }
    if (id == "focus") {
        const bool target = !focus_.on;
        pending_ = id;
        dirty_ = true;
        run_job([target](std::shared_ptr<WorkerState> state) {
            platform::set_focus(target);
            const platform::ToggleState focus = platform::get_focus();
            if (focus.available) {
                std::lock_guard<std::mutex> lock(state->mutex);
                state->focus = focus;
                state->have_focus = true;
            }
        });
        return;
    }
    if (id == "snip") {
        launch_windows_app(L"shell:AppsFolder\\Microsoft.ScreenSketch_8wekyb3d8bbwe!App");
    } else if (id == "calculator") {
        ShellExecuteW(nullptr, L"open", L"calc.exe", nullptr, nullptr, SW_SHOWNORMAL);
    } else if (id == "clock") {
        launch_windows_app(L"shell:AppsFolder\\Microsoft.WindowsAlarms_8wekyb3d8bbwe!App");
    } else if (id == "camera") {
        launch_windows_app(L"shell:AppsFolder\\Microsoft.WindowsCamera_8wekyb3d8bbwe!App");
    } else if (id == "settings") {
        if (host_.open_settings) {
            host_.open_settings();
        }
    } else if (id == "notes") {
        if (host_.toggle_notes) {
            host_.toggle_notes();
        }
    } else if (id == "launcher") {
        if (host_.toggle_launcher) {
            host_.toggle_launcher();
        }
    } else if (id == "timers") {
        if (host_.start_timers) {
            host_.start_timers();
        }
    }
}

void ControlPanel::launch_windows_app(const wchar_t* target) {
    ShellExecuteW(nullptr, L"open", L"explorer.exe", target, nullptr, SW_SHOWNORMAL);
}

island::ui::RectF ControlPanel::slider_track_rect(const island::ui::RectF& rect,
                                                  bool is_sound) const {
    const float pad = 12.0f;
    const float right_inset = is_sound ? 0.0f : 0.0f;
    const float left = rect.left + pad;
    const float right = rect.right - pad - right_inset;
    const float y = rect.bottom - 20.0f;
    return island::ui::RectF{left, y, right, y + 8.0f};
}

bool ControlPanel::apply_slider(const std::string& id, const island::ui::RectF& rect, float x) {
    const bool is_sound = id == "sound";
    const island::ui::RectF track = slider_track_rect(rect, is_sound);
    const float value = std::clamp((x - track.left) / std::max(1.0f, track.width()), 0.0f, 1.0f);
    if (is_sound) {
        if (!volume_available_) {
            return false;
        }
        if (platform::set_volume(value)) {
            volume_ = value;
            volume_muted_ = false;
        }
    } else {
        if (!brightness_available_) {
            return false;
        }
        const int percent = static_cast<int>(std::lround(value * 100.0f));
        if (platform::set_brightness(percent)) {
            brightness_ = percent;
        }
    }
    dirty_ = true;
    return true;
}

void ControlPanel::on_mouse_down(float x, float y) {
    if (contains(hits_.edit_button, x, y)) {
        set_edit_mode(!edit_mode_);
        if (host_.wake) {
            host_.wake();
        }
        return;
    }
    if (!contains(hits_.panel, x, y)) {
        return;
    }
    const shell::DesktopGrid g = grid();
    for (const shell::ControlPanelTile& tile : layout_.tiles) {
        const island::ui::RectF rect =
            shell::control_tile_rect(tile, kControlPanelPad, kControlPanelPad, g.cell_size, g.gap);
        if (!contains(rect, x, y)) {
            continue;
        }
        if (edit_mode_) {
            if (shell::find_control_tile(layout_, tile.id) != nullptr) {
                drag_tile_ = tile.id;
                dragging_ = true;
                drag_moved_ = false;
                drag_start_ = island::ui::PointF{x, y};
                drag_start_col_ = tile.col;
                drag_start_row_ = tile.row;
            }
            return;
        }
        if (tile.id == "display" || tile.id == "sound") {
            slider_drag_ = tile.id;
            apply_slider(tile.id, rect, x);
            return;
        }
        if (tile.id == "media") {
            const auto buttons = media_button_rects(rect);
            for (int i = 0; i < 3; ++i) {
                if (contains(buttons[static_cast<std::size_t>(i)], x, y)) {
                    if (host_.media_command) {
                        // 0 toggle, 1 next, 2 previous
                        const int command = i == 0 ? 2 : (i == 1 ? 0 : 1);
                        host_.media_command(command);
                    }
                    return;
                }
            }
            return;
        }
        toggle_widget(tile.id, rect);
        return;
    }
}

void ControlPanel::on_mouse_move(float x, float y) {
    if (dragging_) {
        if (!drag_moved_ &&
            (std::fabs(x - drag_start_.x) > 6.0f || std::fabs(y - drag_start_.y) > 6.0f)) {
            drag_moved_ = true;
        }
        if (!drag_moved_) {
            return;
        }
        const shell::DesktopGrid g = grid();
        const shell::ControlPanelTile* tile = shell::find_control_tile(layout_, drag_tile_);
        if (tile == nullptr) {
            return;
        }
        int col = 0;
        int row = 0;
        shell::control_cell_at(x, y, kControlPanelPad, kControlPanelPad, g.cell_size, g.gap,
                               tile->w, tile->h, col, row);
        if (shell::move_control_tile(layout_, drag_tile_, col, row)) {
            dirty_ = true;
            if (host_.wake) {
                host_.wake();
            }
        }
        return;
    }
    if (!slider_drag_.empty()) {
        const shell::DesktopGrid g = grid();
        const shell::ControlPanelTile* tile = shell::find_control_tile(layout_, slider_drag_);
        if (tile == nullptr) {
            slider_drag_.clear();
            return;
        }
        const island::ui::RectF rect =
            shell::control_tile_rect(*tile, kControlPanelPad, kControlPanelPad, g.cell_size, g.gap);
        apply_slider(slider_drag_, rect, x);
        if (host_.wake) {
            host_.wake();
        }
    }
}

void ControlPanel::on_mouse_up(float x, float y) {
    (void)x;
    (void)y;
    if (dragging_) {
        dragging_ = false;
        drag_tile_.clear();
        if (edit_mode_) {
            save_layout();
        }
        if (host_.wake) {
            host_.wake();
        }
    }
    if (!slider_drag_.empty()) {
        slider_drag_.clear();
        refresh_media_and_media_volume();
        if (host_.wake) {
            host_.wake();
        }
    }
}

bool ControlPanel::on_key(unsigned int vk) {
    if (vk == VK_ESCAPE && edit_mode_) {
        set_edit_mode(false);
        if (host_.wake) {
            host_.wake();
        }
        return true;
    }
    return false;
}

void ControlPanel::render_toggle(island::ui::Renderer& renderer, const island::ui::RectF& rect,
                                 const core::Theme& theme, const core::ColorSet& colors,
                                 float exponent, const std::wstring& symbol,
                                 const std::wstring& title, const std::wstring& value, bool on,
                                 bool available, bool compact_tile, bool pending) {
    const float radius = compact_tile ? std::min(rect.width(), rect.height()) * 0.5f
                                      : std::min(theme.radius.card + 4.0f,
                                                 std::min(rect.width(), rect.height()) * 0.5f);
    const core::Color fill = on ? with_alpha(colors.accent, available ? 0.9f : 0.35f)
                                : with_alpha(colors.surface_raised, 0.78f);
    renderer.fill_squircle(rect, radius, exponent, fill);
    const float title_size =
        compact_tile ? theme.typography.caption_size - 1.0f : theme.typography.caption_size + 1.0f;
    const float value_size = theme.typography.caption_size - 1.0f;
    const int weight = theme.typography.weight;
    const int title_weight = theme.typography.title_weight;
    const core::Color icon_color = on ? colors.on_tint : colors.text;
    if (compact_tile) {
        const float icon_size = std::min(rect.width(), rect.height()) * 0.34f;
        const island::ui::RectF icon_rect{rect.left, rect.top + rect.height() * 0.14f, rect.right,
                                          rect.top + rect.height() * 0.14f + rect.height() * 0.36f};
        renderer.draw_symbol(symbol, icon_rect, icon_size,
                             available ? icon_color : colors.text_muted);
        renderer.draw_text(title,
                           island::ui::RectF{rect.left + 4.0f, rect.bottom - 24.0f,
                                             rect.right - 4.0f, rect.bottom - 6.0f},
                           title_size, title_weight, colors.text, island::ui::TextAlign::Center);
        return;
    }
    // Wide tile: icon left, title and value right (reference connectivity tiles).
    const float icon = 22.0f;
    const island::ui::RectF icon_rect{rect.left + 14.0f, rect.top + (rect.height() - icon) * 0.5f,
                                      rect.left + 14.0f + icon,
                                      rect.top + (rect.height() - icon) * 0.5f + icon};
    renderer.draw_symbol(symbol, icon_rect, 18.0f, available ? icon_color : colors.text_muted);
    const float text_left = icon_rect.right + 10.0f;
    const float half = rect.top + rect.height() * 0.5f;
    renderer.draw_text(
        title, island::ui::RectF{text_left, rect.top + 4.0f, rect.right - 10.0f, half + 2.0f},
        title_size, title_weight, colors.text);
    renderer.draw_text(
        pending ? std::wstring(L"\u2026") : value,
        island::ui::RectF{text_left, half - 2.0f, rect.right - 10.0f, rect.bottom - 4.0f},
        value_size, weight, with_alpha(colors.text, 0.82f));
    if (pending) {
        // Progress hint while the radio or toggle call runs: a short tinted bar at the bottom.
        const island::ui::RectF track{text_left, rect.bottom - 8.0f, rect.right - 12.0f,
                                      rect.bottom - 5.0f};
        renderer.fill_squircle(track, 1.5f, exponent, with_alpha(colors.text, 0.22f));
        const float sweep = track.width() * 0.4f;
        renderer.fill_squircle(
            island::ui::RectF{track.left, track.top, track.left + sweep, track.bottom}, 1.5f,
            exponent, colors.accent);
    }
}

void ControlPanel::render_slider(island::ui::Renderer& renderer,
                                 const shell::ControlPanelTile& tile, const island::ui::RectF& rect,
                                 const core::Theme& theme, const core::ColorSet& colors,
                                 float exponent, bool is_sound) {
    const float radius =
        std::min(theme.radius.card + 4.0f, std::min(rect.width(), rect.height()) * 0.5f);
    renderer.fill_squircle(rect, radius, exponent, with_alpha(colors.surface_raised, 0.78f));
    const float title_size = theme.typography.caption_size + 1.0f;
    renderer.draw_text(
        tile.id == "display" ? L"Display" : L"Sound",
        island::ui::RectF{rect.left + 12.0f, rect.top + 6.0f, rect.right - 12.0f, rect.top + 26.0f},
        title_size, theme.typography.title_weight, colors.text);
    const island::ui::RectF track = slider_track_rect(rect, is_sound);
    const bool available = is_sound ? volume_available_ : brightness_available_;
    float value = 0.0f;
    if (is_sound) {
        value = volume_muted_ ? 0.0f : volume_;
    } else if (brightness_available_) {
        value = static_cast<float>(brightness_) / 100.0f;
    }
    value = std::clamp(value, 0.0f, 1.0f);
    renderer.fill_squircle(track, track.height() * 0.5f, exponent,
                           with_alpha(colors.text, available ? 0.22f : 0.1f));
    const float knob_x = track.left + track.width() * value;
    if (knob_x > track.left + 2.0f) {
        renderer.fill_squircle(island::ui::RectF{track.left, track.top, knob_x, track.bottom},
                               track.height() * 0.5f, exponent,
                               available ? colors.accent : with_alpha(colors.text, 0.3f));
    }
    renderer.draw_dot(island::ui::PointF{knob_x, track.center().y}, 7.0f,
                      available ? colors.on_tint : colors.text_muted);
    // Small glyphs at both ends, like the reference sliders.
    renderer.draw_symbol(is_sound ? L"\uE767" : L"\uE706",
                         island::ui::RectF{rect.right - 32.0f, rect.bottom - 34.0f,
                                           rect.right - 12.0f, rect.bottom - 14.0f},
                         14.0f, with_alpha(colors.text, 0.7f));
    renderer.draw_symbol(is_sound ? L"\uE995" : L"\uE706",
                         island::ui::RectF{rect.left + 4.0f, rect.bottom - 34.0f, rect.left + 20.0f,
                                           rect.bottom - 14.0f},
                         12.0f, with_alpha(colors.text, 0.7f));
}

void ControlPanel::render_tile(island::ui::Renderer& renderer, const shell::ControlPanelTile& tile,
                               const island::ui::RectF& rect, const core::Theme& theme,
                               const core::ColorSet& colors, float exponent) {
    const float pad = theme.typography.caption_size;
    const int weight = theme.typography.weight;
    const bool compact_tile = tile.w == 1 && tile.h == 1;
    const float radius = compact_tile ? std::min(rect.width(), rect.height()) * 0.5f
                                      : std::min(theme.radius.card + 4.0f,
                                                 std::min(rect.width(), rect.height()) * 0.5f);
    if (tile.id == "display" || tile.id == "sound") {
        render_slider(renderer, tile, rect, theme, colors, exponent, tile.id == "sound");
        return;
    }
    if (tile.id == "media") {
        renderer.fill_squircle(rect, radius, exponent, with_alpha(colors.surface_raised, 0.78f));
        const std::wstring title = media_.available ? media_.title : L"Media";
        const std::wstring detail = media_.available
                                        ? (media_.detail.empty() ? L"Now playing" : media_.detail)
                                        : L"Nothing playing";
        renderer.draw_text(title,
                           island::ui::RectF{rect.left + pad, rect.top + pad, rect.right - pad,
                                             rect.top + pad + 22.0f},
                           theme.typography.body_size, theme.typography.title_weight, colors.text);
        renderer.draw_text(detail,
                           island::ui::RectF{rect.left + pad, rect.top + pad + 22.0f,
                                             rect.right - pad, rect.top + pad + 42.0f},
                           theme.typography.caption_size, weight, colors.text_muted);
        const auto buttons = media_button_rects(rect);
        const std::array<const wchar_t*, 3> glyphs = {
            L"\uE892", media_.playing ? L"\uE769" : L"\uE768", L"\uE893"};
        for (int i = 0; i < 3; ++i) {
            const island::ui::RectF& b = buttons[static_cast<std::size_t>(i)];
            renderer.fill_squircle(b, theme.radius.control, exponent,
                                   with_alpha(colors.surface, 0.55f));
            renderer.draw_symbol(glyphs[static_cast<std::size_t>(i)], b, i == 1 ? 16.0f : 13.0f,
                                 media_.available ? colors.text : colors.text_muted);
        }
        return;
    }
    if (is_extension_id(tile.id)) {
        ExtensionTile ext;
        if (host_.extension_tile) {
            ext = host_.extension_tile(tile.id);
        }
        const bool error = !ext.error.empty();
        renderer.fill_squircle(rect, radius, exponent,
                               error ? with_alpha(colors.danger, 0.35f)
                                     : (ext.on ? with_alpha(colors.accent, 0.9f)
                                               : with_alpha(colors.surface_raised, 0.78f)));
        const core::Color text_color =
            error ? colors.text : (ext.on ? colors.on_tint : colors.text);
        const std::wstring title = ext.title.empty() ? to_wide(tile.id) : ext.title;
        const std::wstring value =
            error ? L"Error" : (ext.value.empty() ? L"Extension" : ext.value);
        const std::wstring detail = error ? ext.error : ext.detail;
        if (compact_tile) {
            const float icon_size = std::min(rect.width(), rect.height()) * 0.32f;
            renderer.draw_symbol(ext.symbol.empty() ? L"\uE90F" : ext.symbol,
                                 island::ui::RectF{rect.left, rect.top + 8.0f, rect.right,
                                                   rect.top + 8.0f + rect.height() * 0.42f},
                                 icon_size, text_color);
            renderer.draw_text(title,
                               island::ui::RectF{rect.left + 4.0f, rect.bottom - 30.0f,
                                                 rect.right - 4.0f, rect.bottom - 14.0f},
                               theme.typography.caption_size - 1.0f, theme.typography.title_weight,
                               text_color, island::ui::TextAlign::Center);
            renderer.draw_text(value,
                               island::ui::RectF{rect.left + 4.0f, rect.bottom - 16.0f,
                                                 rect.right - 4.0f, rect.bottom - 2.0f},
                               theme.typography.caption_size - 2.0f, weight,
                               with_alpha(text_color, 0.82f), island::ui::TextAlign::Center);
            return;
        }
        renderer.draw_symbol(ext.symbol.empty() ? L"\uE90F" : ext.symbol,
                             island::ui::RectF{rect.left + 14.0f, rect.top + 12.0f,
                                               rect.left + 40.0f, rect.top + 38.0f},
                             18.0f, text_color);
        renderer.draw_text(title,
                           island::ui::RectF{rect.left + 14.0f, rect.top + 40.0f,
                                             rect.right - 12.0f, rect.top + 62.0f},
                           theme.typography.caption_size + 1.0f, theme.typography.title_weight,
                           text_color);
        renderer.draw_text(detail.empty() ? value : detail,
                           island::ui::RectF{rect.left + 14.0f, rect.top + 58.0f,
                                             rect.right - 12.0f, rect.bottom - 8.0f},
                           theme.typography.caption_size - 1.0f, weight,
                           with_alpha(text_color, 0.82f));
        return;
    }
    const auto known = builtin_widgets().find(tile.id);
    const std::wstring symbol = known != builtin_widgets().end() ? known->second.first : L"\uE90F";
    const std::wstring title =
        known != builtin_widgets().end() ? known->second.second : to_wide(tile.id);
    if (tile.id == "wifi" || tile.id == "bluetooth" || tile.id == "airplane" ||
        tile.id == "focus" || tile.id == "darkmode" || tile.id == "nightlight") {
        platform::ToggleState state;
        if (tile.id == "wifi") {
            state = wifi_;
        } else if (tile.id == "bluetooth") {
            state = bluetooth_;
        } else if (tile.id == "airplane") {
            state = airplane_;
        } else if (tile.id == "focus") {
            state = focus_;
        } else if (tile.id == "darkmode") {
            state = darkmode_;
        } else {
            state = nightlight_;
        }
        std::wstring value;
        if (!state.available) {
            value = L"Unavailable";
        } else {
            value = state.on ? L"On" : L"Off";
            if (!state.detail.empty()) {
                value = state.detail;
            }
        }
        render_toggle(renderer, rect, theme, colors, exponent, symbol, title, value, state.on,
                      state.available, compact_tile, pending_ == tile.id);
        return;
    }
    // Utility tiles: centered symbol and label, like the reference bottom row.
    renderer.fill_squircle(rect, radius, exponent, with_alpha(colors.surface_raised, 0.78f));
    const float icon_size = std::min(rect.width(), rect.height()) * 0.32f;
    renderer.draw_symbol(symbol,
                         island::ui::RectF{rect.left, rect.top + 8.0f, rect.right,
                                           rect.top + 8.0f + rect.height() * 0.42f},
                         icon_size, colors.text);
    renderer.draw_text(title,
                       island::ui::RectF{rect.left + 4.0f, rect.bottom - 28.0f, rect.right - 4.0f,
                                         rect.bottom - 8.0f},
                       theme.typography.caption_size - 1.0f, theme.typography.title_weight,
                       colors.text, island::ui::TextAlign::Center);
}

void ControlPanel::render(island::ui::Renderer& renderer, const core::Theme& theme, bool dark,
                          core::GlassMode glass, float dpi) {
    (void)dpi;
    dark_ = dark;
    const core::ColorSet& colors = theme.colors(dark);
    const float exponent = theme.squircle_exponent;
    const shell::DesktopGrid g = grid();
    const float width = shell::control_panel_width(g.cell_size, g.gap);
    const float grid_bottom =
        kControlPanelPad +
        shell::control_panel_height(g.cell_size, g.gap, shell::control_panel_rows(layout_)) -
        kControlPanelPad * 2.0f;
    const float height = grid_bottom + kEditButtonGap + kEditButtonHeight + kControlPanelPad;
    hits_.panel = island::ui::RectF{0.0f, 0.0f, width, height};
    const float button_width = std::min(kEditButtonWidth, width - kControlPanelPad * 2.0f);
    hits_.edit_button = island::ui::RectF{
        (width - button_width) * 0.5f, grid_bottom + kEditButtonGap, (width + button_width) * 0.5f,
        grid_bottom + kEditButtonGap + kEditButtonHeight};

    renderer.draw_squircle_glass(hits_.panel, std::min(theme.radius.panel + 8.0f, width * 0.5f),
                                 exponent, theme, dark, glass);

    for (const shell::ControlPanelTile& tile : layout_.tiles) {
        const island::ui::RectF rect =
            shell::control_tile_rect(tile, kControlPanelPad, kControlPanelPad, g.cell_size, g.gap);
        render_tile(renderer, tile, rect, theme, colors, exponent);
        if (edit_mode_) {
            renderer.fill_squircle(rect, std::min(rect.width(), rect.height()) * 0.5f, exponent,
                                   with_alpha(colors.accent, 0.22f));
        }
    }

    const std::wstring label = edit_mode_ ? L"Done" : L"Edit Controls";
    renderer.fill_squircle(hits_.edit_button, hits_.edit_button.height() * 0.5f, exponent,
                           with_alpha(colors.surface_raised, 0.85f));
    renderer.draw_text(label, hits_.edit_button, theme.typography.caption_size,
                       theme.typography.title_weight, colors.text, island::ui::TextAlign::Center);
    dirty_ = false;
}

} // namespace island::app
