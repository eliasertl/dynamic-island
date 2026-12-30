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
constexpr float kFooterButtonHeight = 28.0f;
constexpr float kFooterButtonWidth = 128.0f;
constexpr float kFooterGap = 8.0f;
constexpr float kGalleryTitleHeight = 18.0f;
constexpr float kGalleryChipHeight = 28.0f;
constexpr float kGalleryGap = 4.0f;
constexpr float kGalleryTopGap = 12.0f;

struct BuiltinInfo {
    const char* id;
    const wchar_t* symbol;
    const wchar_t* title;
    int w;
    int h;
};

constexpr BuiltinInfo kBuiltins[] = {
    {"wifi", L"\uE701", L"Wi-Fi", 2, 1},
    {"bluetooth", L"\uE702", L"Bluetooth", 2, 1},
    {"nearby", L"\uE72D", L"Nearby Sharing", 2, 1},
    {"media", L"\uE768", L"Media", 2, 2},
    {"apps", L"\uE71D", L"Apps", 1, 1},
    {"layout", L"\uE80A", L"Layout", 1, 1},
    {"darkmode", L"\uE793", L"Dark Mode", 2, 1},
    {"focus", L"\uE708", L"Focus", 2, 1},
    {"display", L"\uE706", L"Display", 4, 1},
    {"sound", L"\uE767", L"Sound", 4, 1},
    {"notes", L"\uE70B", L"Notes", 1, 1},
    {"timers", L"\uE916", L"Timers", 1, 1},
    {"calculator", L"\uE8EF", L"Calculator", 1, 1},
    {"worldclock", L"\uE774", L"World clock", 1, 1},
};

const BuiltinInfo* builtin_info(std::string_view id) {
    for (const BuiltinInfo& info : kBuiltins) {
        if (id == info.id) {
            return &info;
        }
    }
    return nullptr;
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

island::core::Color white(float alpha = 1.0f) {
    return island::core::Color{1.0f, 1.0f, 1.0f, alpha};
}

island::core::Color black(float alpha = 1.0f) {
    return island::core::Color{0.0f, 0.0f, 0.0f, alpha};
}

std::wstring percent_text(int value) {
    return std::to_wstring(value) + L"%";
}

/// Draw a squircle with a subtle 1 DIP border (outer border colour, inner fill), keeping
/// concentric corner radii (inner = outer - 1).
void draw_tile_surface(island::ui::Renderer& renderer, const island::ui::RectF& rect, float radius,
                       float exponent, const island::core::Color& fill,
                       const island::core::Color& border) {
    renderer.fill_squircle(rect, radius, exponent, border);
    renderer.fill_squircle(rect.inset(1.0f), std::max(0.0f, radius - 1.0f), exponent, fill);
}

float tile_radius(std::string_view id, const island::ui::RectF& rect,
                  const island::core::Theme& theme, bool compact_tile) {
    const float short_side = std::min(rect.width(), rect.height());
    if (compact_tile) {
        return short_side * 0.5f;
    }
    if (id == "display" || id == "sound") {
        return std::min(rect.height() * 0.42f, theme.radius.card * 2.0f);
    }
    if (id == "media") {
        return std::min(rect.width(), rect.height()) * 0.18f + 4.0f;
    }
    if (id == "wifi" || id == "bluetooth" || id == "nearby" || id == "darkmode" || id == "focus") {
        return short_side * 0.5f;
    }
    return std::min(theme.radius.card * 2.0f, short_side * 0.4f);
}

std::array<island::ui::RectF, 3> media_button_rects(const island::ui::RectF& rect) {
    const float size = 34.0f;
    const float gap = 10.0f;
    const float total = size * 3.0f + gap * 2.0f;
    const float left = rect.left + (rect.width() - total) * 0.5f;
    const float top = rect.bottom - size - 14.0f;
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
    std::wstring ssid;
    bool have_focus = false;
    platform::ToggleState focus;
    bool have_nearby = false;
    platform::ToggleState nearby;
    std::string failure;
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

std::vector<std::string> ControlPanel::gallery_ids() const {
    std::vector<std::string> available;
    for (const BuiltinInfo& info : kBuiltins) {
        if (shell::find_control_tile(layout_, info.id) == nullptr) {
            available.emplace_back(info.id);
        }
    }
    if (host_.extension_ids) {
        for (const std::string& id : host_.extension_ids()) {
            if (!is_builtin(id) && shell::find_control_tile(layout_, id) == nullptr) {
                available.push_back(id);
            }
        }
    }
    return available;
}

float ControlPanel::gallery_height() const {
    if (!edit_mode_) {
        return 0.0f;
    }
    const int count = static_cast<int>(gallery_ids().size());
    if (count <= 0) {
        return 0.0f;
    }
    const int rows = (count + 1) / 2;
    return kGalleryTopGap + kGalleryTitleHeight + static_cast<float>(rows) * kGalleryChipHeight +
           static_cast<float>(rows - 1) * kGalleryGap + 6.0f;
}

float ControlPanel::height_dip() const {
    const shell::DesktopGrid g = grid();
    const float grid_height =
        shell::control_panel_height(g.cell_size, g.gap, shell::control_panel_rows(layout_));
    return grid_height + gallery_height() + kFooterGap + kFooterButtonHeight + kControlPanelPad;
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
    }
    // Extension widgets join the grid at the first free cell.
    std::vector<std::string> ids;
    if (host_.extension_ids) {
        ids = host_.extension_ids();
    }
    // Extension tiles are added to a fresh default layout only. A saved layout is used as it
    // is, so a removed extension tile stays removed; the gallery can add it back.
    if (!loaded_ok) {
        shell::ensure_control_tiles(loaded, ids);
        std::string save_error;
        if (!shell::save_control_panel_layout(file, loaded, save_error)) {
            spdlog::warn("Control Panel layout seed failed: {}", save_error);
        }
        spdlog::info("Control Panel layout written with the default tiles");
    }
    layout_ = std::move(loaded);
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

void ControlPanel::after_layout_change(bool relayout) {
    save_layout();
    dirty_ = true;
    if (relayout && host_.layout_changed) {
        host_.layout_changed();
    } else if (host_.wake) {
        host_.wake();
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
    nearby_ = platform::get_nearby_sharing();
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
        const std::wstring ssid = radios.wifi.on ? platform::get_wifi_ssid() : std::wstring();
        const platform::ToggleState focus = platform::get_focus();
        const platform::ToggleState nearby = platform::get_nearby_sharing();
        std::lock_guard<std::mutex> lock(state->mutex);
        if (state->cancelled) {
            return;
        }
        state->radios = radios;
        state->ssid = ssid;
        state->have_radios = true;
        state->focus = focus;
        state->have_focus = true;
        state->nearby = nearby;
        state->have_nearby = true;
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
        wifi_ssid_ = worker_->ssid;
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
    if (worker_->have_nearby) {
        nearby_ = worker_->nearby;
    }
    if (!worker_->failure.empty()) {
        last_error_ = to_wide(worker_->failure);
    }
    pending_.clear();
    dirty_ = true;
}

void ControlPanel::set_edit_mode(bool edit) {
    if (edit_mode_ == edit) {
        return;
    }
    dragging_ = false;
    drag_tile_.clear();
    pressed_tile_.clear();
    edit_mode_ = edit;
    keyboard_mode_ = false;
    focus_tile_.clear();
    last_error_.clear();
    after_layout_change(true);
}

void ControlPanel::reset_transient() {
    edit_mode_ = false;
    dragging_ = false;
    drag_tile_.clear();
    slider_drag_.clear();
    pressed_tile_.clear();
    hover_tile_.clear();
    keyboard_mode_ = false;
    focus_tile_.clear();
    last_error_.clear();
    pending_.clear();
}

bool ControlPanel::is_builtin(const std::string& id) const {
    return builtin_info(id) != nullptr;
}

bool ControlPanel::is_extension_id(const std::string& id) const {
    if (is_builtin(id)) {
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
    last_error_.clear();
    dirty_ = true;
    run_job([id](std::shared_ptr<WorkerState> state) {
        std::string error;
        const platform::RadioStates before = platform::get_radio_states();
        bool target_wifi = before.wifi.on;
        bool target_bt = before.bluetooth.on;
        if (id == "wifi") {
            target_wifi = !before.wifi.on;
            if (!before.wifi.available) {
                target_wifi = true;
            }
        } else if (id == "bluetooth") {
            target_bt = !before.bluetooth.on;
            if (!before.bluetooth.available) {
                target_bt = true;
            }
        }
        std::string failure;
        if (!platform::set_radio(target_wifi, target_bt, false, error)) {
            spdlog::warn("Control Panel toggle '{}' failed: {}", id, error);
            failure = "Could not change the radio state.";
        }
        const platform::RadioStates radios = platform::get_radio_states();
        const std::wstring ssid = radios.wifi.on ? platform::get_wifi_ssid() : std::wstring();
        std::lock_guard<std::mutex> lock(state->mutex);
        state->radios = radios;
        state->ssid = ssid;
        state->have_radios = true;
        state->failure = failure;
    });
}

void ControlPanel::open_snap_layouts() {
    // Windows' own snap layouts flyout (Win+Z). Release the flyout first so it does not
    // cover the zones.
    if (host_.close_flyout) {
        host_.close_flyout();
    }
    INPUT inputs[4]{};
    for (INPUT& input : inputs) {
        input.type = INPUT_KEYBOARD;
    }
    inputs[0].ki.wVk = VK_LWIN;
    inputs[1].ki.wVk = 'Z';
    inputs[2].ki.wVk = 'Z';
    inputs[2].ki.dwFlags = KEYEVENTF_KEYUP;
    inputs[3].ki.wVk = VK_LWIN;
    inputs[3].ki.dwFlags = KEYEVENTF_KEYUP;
    if (SendInput(4, inputs, sizeof(INPUT)) != 4) {
        last_error_ = L"Could not open the snap layouts.";
        dirty_ = true;
    }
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
    if (id == "wifi" || id == "bluetooth") {
        toggle_radio(id);
        return;
    }
    if (id == "nearby") {
        if (!platform::open_settings_page(L"ms-settings:nearbysharing")) {
            last_error_ = L"Could not open Nearby Sharing settings.";
        }
        nearby_ = platform::get_nearby_sharing();
        dirty_ = true;
        return;
    }
    if (id == "darkmode") {
        const bool current = host_.app_dark ? host_.app_dark() : dark_;
        if (host_.set_app_dark) {
            host_.set_app_dark(!current);
        }
        dirty_ = true;
        return;
    }
    if (id == "focus") {
        if (!focus_.available) {
            last_error_ = L"Focus sessions are not available on this Windows build.";
            dirty_ = true;
            return;
        }
        const bool target = !focus_.on;
        pending_ = id;
        dirty_ = true;
        run_job([target](std::shared_ptr<WorkerState> state) {
            std::string failure;
            if (!platform::set_focus(target)) {
                failure = "Could not change the Focus session.";
            }
            const platform::ToggleState focus = platform::get_focus();
            std::lock_guard<std::mutex> lock(state->mutex);
            if (focus.available) {
                state->focus = focus;
                state->have_focus = true;
            }
            state->failure = failure;
        });
        return;
    }
    if (id == "media") {
        if (host_.media_command) {
            host_.media_command(0);
        }
        return;
    }
    if (id == "apps") {
        if (host_.toggle_launcher) {
            host_.toggle_launcher();
        }
    } else if (id == "layout") {
        open_snap_layouts();
    } else if (id == "notes") {
        if (host_.toggle_notes) {
            host_.toggle_notes();
        }
    } else if (id == "timers") {
        if (host_.start_timers) {
            host_.start_timers();
        }
    } else if (id == "calculator") {
        const HINSTANCE result =
            ShellExecuteW(nullptr, L"open", L"calc.exe", nullptr, nullptr, SW_SHOWNORMAL);
        if (reinterpret_cast<INT_PTR>(result) <= 32) {
            last_error_ = L"Could not start Calculator.";
            dirty_ = true;
        }
    } else if (id == "worldclock") {
        if (host_.open_world_clock) {
            host_.open_world_clock();
        }
    }
}

island::ui::RectF ControlPanel::slider_track_rect(const std::string& id,
                                                  const island::ui::RectF& rect) const {
    const float y = rect.bottom - 30.0f;
    if (id == "sound") {
        return island::ui::RectF{rect.left + 44.0f, y, rect.right - 60.0f, y + 8.0f};
    }
    return island::ui::RectF{rect.left + 44.0f, y, rect.right - 44.0f, y + 8.0f};
}

bool ControlPanel::apply_slider(const std::string& id, const island::ui::RectF& rect, float x) {
    const island::ui::RectF track = slider_track_rect(id, rect);
    const float value = std::clamp((x - track.left) / std::max(1.0f, track.width()), 0.0f, 1.0f);
    if (id == "sound") {
        if (!volume_available_) {
            return false;
        }
        if (platform::set_volume(value)) {
            if (volume_muted_) {
                platform::set_mute(false);
            }
            volume_ = value;
            volume_muted_ = false;
        } else {
            last_error_ = L"Could not change the volume.";
        }
    } else {
        if (!brightness_available_) {
            return false;
        }
        const int percent = static_cast<int>(std::lround(value * 100.0f));
        if (platform::set_brightness(percent)) {
            brightness_ = percent;
        } else {
            last_error_ = L"Could not change the brightness.";
        }
    }
    dirty_ = true;
    return true;
}

void ControlPanel::move_focus(int step) {
    if (layout_.tiles.empty()) {
        return;
    }
    int index = -1;
    for (std::size_t i = 0; i < layout_.tiles.size(); ++i) {
        if (layout_.tiles[i].id == focus_tile_) {
            index = static_cast<int>(i);
            break;
        }
    }
    if (index < 0) {
        index = step >= 0 ? 0 : static_cast<int>(layout_.tiles.size()) - 1;
    } else {
        const int count = static_cast<int>(layout_.tiles.size());
        index = ((index + step) % count + count) % count;
    }
    focus_tile_ = layout_.tiles[static_cast<std::size_t>(index)].id;
    keyboard_mode_ = true;
    dirty_ = true;
    if (host_.wake) {
        host_.wake();
    }
}

void ControlPanel::activate_focused() {
    const shell::ControlPanelTile* tile = shell::find_control_tile(layout_, focus_tile_);
    if (tile == nullptr) {
        return;
    }
    const shell::DesktopGrid g = grid();
    const island::ui::RectF rect =
        shell::control_tile_rect(*tile, kControlPanelPad, kControlPanelPad, g.cell_size, g.gap);
    if (tile->id == "media") {
        if (host_.media_command) {
            host_.media_command(0);
        }
        return;
    }
    if (tile->id == "sound") {
        if (volume_available_ && platform::set_mute(!volume_muted_)) {
            refresh_media_and_media_volume();
        } else if (volume_available_) {
            last_error_ = L"Could not change the mute state.";
        }
        dirty_ = true;
        return;
    }
    if (tile->id == "display") {
        return; // sliders need the pointer
    }
    toggle_widget(tile->id, rect);
    if (host_.wake) {
        host_.wake();
    }
}

void ControlPanel::on_mouse_down(float x, float y) {
    keyboard_mode_ = false;
    if (!contains(hits_.panel, x, y)) {
        return;
    }
    if (contains(hits_.footer_button, x, y)) {
        if (!last_error_.empty() && !edit_mode_) {
            last_error_.clear();
            dirty_ = true;
            if (host_.wake) {
                host_.wake();
            }
            return;
        }
        set_edit_mode(!edit_mode_);
        return;
    }
    if (edit_mode_ && contains(hits_.reset_button, x, y)) {
        std::vector<std::string> ids =
            host_.extension_ids ? host_.extension_ids() : std::vector<std::string>{};
        shell::reset_control_panel_layout(layout_, ids);
        focus_tile_.clear();
        last_error_.clear();
        after_layout_change(true);
        return;
    }
    if (edit_mode_) {
        for (const auto& [id, rect] : hits_.gallery) {
            if (contains(rect, x, y)) {
                const BuiltinInfo* info = builtin_info(id);
                const int w = info ? info->w : 1;
                const int h = info ? info->h : 1;
                if (shell::add_control_tile(layout_, id, w, h)) {
                    last_error_.clear();
                    after_layout_change(true);
                } else {
                    last_error_ = L"No room. Remove a tile first.";
                    dirty_ = true;
                    if (host_.wake) {
                        host_.wake();
                    }
                }
                return;
            }
        }
        for (const auto& [id, rect] : hits_.remove_buttons) {
            if (contains(rect, x, y)) {
                if (shell::remove_control_tile(layout_, id)) {
                    if (focus_tile_ == id) {
                        focus_tile_.clear();
                    }
                    last_error_.clear();
                    after_layout_change(true);
                }
                return;
            }
        }
        for (const auto& [id, rect] : hits_.resize_buttons) {
            if (contains(rect, x, y)) {
                const shell::ControlPanelTile* tile = shell::find_control_tile(layout_, id);
                if (tile != nullptr) {
                    const int new_w = tile->w == 2 ? 4 : 2;
                    if (shell::resize_control_tile(layout_, id, new_w, 1)) {
                        last_error_.clear();
                        after_layout_change(true);
                    } else {
                        last_error_ = L"No room for the wider tile.";
                        dirty_ = true;
                        if (host_.wake) {
                            host_.wake();
                        }
                    }
                }
                return;
            }
        }
    }
    for (const auto& [id, rect] : hits_.tiles) {
        if (!contains(rect, x, y)) {
            continue;
        }
        if (edit_mode_) {
            drag_tile_ = id;
            dragging_ = true;
            drag_moved_ = false;
            drag_start_ = island::ui::PointF{x, y};
            focus_tile_ = id;
            pressed_tile_ = id;
            if (host_.wake) {
                host_.wake();
            }
            return;
        }
        if (id == "display" || id == "sound") {
            if (id == "sound" && contains(hits_.mute_button, x, y)) {
                if (volume_available_ && platform::set_mute(!volume_muted_)) {
                    refresh_media_and_media_volume();
                } else if (volume_available_) {
                    last_error_ = L"Could not change the mute state.";
                }
                dirty_ = true;
                if (host_.wake) {
                    host_.wake();
                }
                return;
            }
            if (id == "sound" && contains(hits_.output_button, x, y)) {
                if (!platform::open_settings_page(L"ms-settings:sound")) {
                    last_error_ = L"Could not open the sound settings.";
                    dirty_ = true;
                }
                if (host_.wake) {
                    host_.wake();
                }
                return;
            }
            slider_drag_ = id;
            pressed_tile_ = id;
            apply_slider(id, rect, x);
            if (host_.wake) {
                host_.wake();
            }
            return;
        }
        if (id == "media") {
            for (int i = 0; i < 3; ++i) {
                if (contains(hits_.media[static_cast<std::size_t>(i)], x, y)) {
                    if (host_.media_command) {
                        // Buttons: previous, play/pause, next -> commands 2, 0, 1.
                        const int command = i == 0 ? 2 : (i == 1 ? 0 : 1);
                        host_.media_command(command);
                    }
                    return;
                }
            }
            pressed_tile_ = id;
            if (host_.wake) {
                host_.wake();
            }
            return;
        }
        pressed_tile_ = id;
        toggle_widget(id, rect);
        if (host_.wake) {
            host_.wake();
        }
        return;
    }
}

void ControlPanel::on_mouse_move(float x, float y) {
    keyboard_mode_ = false;
    hover_x_ = x;
    hover_y_ = y;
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
            save_layout();
            if (host_.layout_changed) {
                host_.layout_changed();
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
        return;
    }
    std::string hover;
    for (const auto& [id, rect] : hits_.tiles) {
        if (contains(rect, x, y)) {
            hover = id;
            break;
        }
    }
    if (hover != hover_tile_) {
        hover_tile_ = hover;
        dirty_ = true;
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
        pressed_tile_.clear();
        if (edit_mode_) {
            save_layout();
            if (host_.layout_changed) {
                host_.layout_changed();
            }
        }
        if (host_.wake) {
            host_.wake();
        }
    }
    if (!slider_drag_.empty()) {
        slider_drag_.clear();
        pressed_tile_.clear();
        refresh_media_and_media_volume();
        if (host_.wake) {
            host_.wake();
        }
    }
    if (!pressed_tile_.empty()) {
        pressed_tile_.clear();
        dirty_ = true;
        if (host_.wake) {
            host_.wake();
        }
    }
}

bool ControlPanel::on_key(unsigned int vk) {
    if (vk == VK_ESCAPE && edit_mode_) {
        set_edit_mode(false);
        return true;
    }
    if (vk == VK_TAB || vk == VK_RIGHT || vk == VK_DOWN) {
        move_focus(1);
        return true;
    }
    if (vk == VK_LEFT || vk == VK_UP) {
        move_focus(-1);
        return true;
    }
    if (vk == VK_RETURN || vk == VK_SPACE) {
        if (!focus_tile_.empty()) {
            keyboard_mode_ = true;
            activate_focused();
            return true;
        }
        return false;
    }
    if (edit_mode_ && !focus_tile_.empty()) {
        if (vk == VK_DELETE || vk == VK_BACK) {
            if (shell::remove_control_tile(layout_, focus_tile_)) {
                focus_tile_.clear();
                after_layout_change(true);
            }
            return true;
        }
        if (vk == 'R') {
            const shell::ControlPanelTile* tile = shell::find_control_tile(layout_, focus_tile_);
            if (tile != nullptr && shell::control_tile_can_resize(tile->id)) {
                const int new_w = tile->w == 2 ? 4 : 2;
                if (shell::resize_control_tile(layout_, tile->id, new_w, 1)) {
                    after_layout_change(true);
                } else {
                    last_error_ = L"No room for the wider tile.";
                    dirty_ = true;
                    if (host_.wake) {
                        host_.wake();
                    }
                }
            }
            return true;
        }
    }
    return false;
}

void ControlPanel::render_toggle(island::ui::Renderer& renderer, const island::ui::RectF& rect,
                                 const core::Theme& theme, const core::ColorSet& colors,
                                 float exponent, const std::wstring& symbol,
                                 const std::wstring& title, const std::wstring& value, bool on,
                                 bool available, bool inverted, bool compact_tile, bool pending,
                                 bool hovered, bool pressed) {
    const float radius = compact_tile
                             ? std::min(rect.width(), rect.height()) * 0.5f
                             : (rect.width() <= rect.height() * 2.05f
                                    ? std::min(rect.width(), rect.height()) * 0.5f
                                    : std::min(rect.height() * 0.42f, theme.radius.card * 2.0f));
    const bool light_ink = dark_;
    const core::Color ink = colors.text;
    const core::Color muted = with_alpha(colors.text, 0.72f);
    const core::Color neutral_tile = with_alpha(colors.surface_raised, light_ink ? 0.58f : 0.55f);
    const core::Color border = with_alpha(colors.text, light_ink ? 0.10f : 0.08f);
    core::Color fill = on ? with_alpha(mix(neutral_tile, colors.text, 0.06f), 0.80f) : neutral_tile;
    core::Color title_ink = ink;
    core::Color sub_ink = muted;
    core::Color badge_fill = with_alpha(colors.text, light_ink ? 0.12f : 0.10f);
    core::Color badge_glyph = ink;
    if (on && inverted) {
        // Dark Mode On: the inverted pill from the reference (white in dark, near black in light).
        fill = with_alpha(colors.text, 0.94f);
        title_ink = with_alpha(colors.surface, 1.0f);
        sub_ink = with_alpha(colors.surface, 0.68f);
        badge_fill = with_alpha(colors.surface, 0.16f);
        badge_glyph = with_alpha(colors.surface, 1.0f);
    } else if (on) {
        badge_fill = with_alpha(colors.on_tint, 0.95f);
        badge_glyph = colors.accent;
    }
    if (!available) {
        fill = with_alpha(fill, 0.35f);
        badge_fill = with_alpha(badge_fill, 0.4f);
        badge_glyph = with_alpha(badge_glyph, 0.6f);
        title_ink = with_alpha(title_ink, 0.65f);
        sub_ink = with_alpha(sub_ink, 0.6f);
    }
    if (hovered && available) {
        fill = mix(fill, ink, 0.08f);
    }
    if (pressed) {
        fill = mix(fill, ink, 0.14f);
    }
    draw_tile_surface(renderer, rect, radius, exponent, fill, border);

    const float badge = compact_tile ? rect.height() * 0.46f : rect.height() * 0.62f;
    const float badge_x = rect.left + (compact_tile ? (rect.width() - badge) * 0.5f : 10.0f);
    const float badge_y = rect.top + (rect.height() - badge) * 0.5f;
    const island::ui::RectF badge_rect{badge_x, badge_y, badge_x + badge, badge_y + badge};
    renderer.fill_squircle(badge_rect, badge * 0.5f, exponent, badge_fill);
    renderer.draw_symbol(symbol, badge_rect, badge * 0.50f, badge_glyph);

    if (compact_tile) {
        return;
    }
    const float text_left = badge_rect.right + 10.0f;
    const float title_size =
        theme.typography.body_size +
        (rect.height() >= 60.0f && rect.width() > rect.height() * 2.4f ? 2.0f : 0.0f);
    const float half = rect.top + rect.height() * 0.5f;
    renderer.draw_text(
        title, island::ui::RectF{text_left, rect.top + 7.0f, rect.right - 10.0f, half + 3.0f},
        title_size, theme.typography.title_weight, title_ink);
    renderer.draw_text(
        pending ? std::wstring(L"\u2026") : value,
        island::ui::RectF{text_left, half - 1.0f, rect.right - 10.0f, rect.bottom - 8.0f},
        theme.typography.caption_size + 1.0f, theme.typography.weight, sub_ink);
    if (pending) {
        const island::ui::RectF track{text_left, rect.bottom - 12.0f, rect.right - 14.0f,
                                      rect.bottom - 9.0f};
        renderer.fill_squircle(track, 1.5f, exponent, with_alpha(title_ink, 0.22f));
        renderer.fill_squircle(island::ui::RectF{track.left, track.top,
                                                 track.left + track.width() * 0.4f, track.bottom},
                               1.5f, exponent, colors.accent);
    }
}

void ControlPanel::render_slider(island::ui::Renderer& renderer,
                                 const shell::ControlPanelTile& tile, const island::ui::RectF& rect,
                                 const core::Theme& theme, const core::ColorSet& colors,
                                 float exponent, bool is_sound, bool hovered) {
    const float radius = tile_radius(tile.id, rect, theme, false);
    const core::Color ink = colors.text;
    core::Color fill = with_alpha(colors.surface_raised, dark_ ? 0.55f : 0.58f);
    const core::Color border = with_alpha(colors.text, dark_ ? 0.10f : 0.08f);
    if (hovered) {
        fill = mix(fill, ink, 0.06f);
    }
    draw_tile_surface(renderer, rect, radius, exponent, fill, border);

    const bool available = is_sound ? volume_available_ : brightness_available_;
    float value = 0.0f;
    if (is_sound) {
        value = volume_muted_ ? 0.0f : volume_;
    } else if (brightness_available_) {
        value = static_cast<float>(brightness_) / 100.0f;
    }
    value = std::clamp(value, 0.0f, 1.0f);

    const int percent = static_cast<int>(std::lround(value * 100.0f));
    const std::wstring value_text =
        !available ? L"Unavailable"
                   : (is_sound && volume_muted_ ? L"Muted" : percent_text(percent));
    // In edit mode the remove button sits at the top right; keep the value text clear of it.
    const float value_right = rect.right - (edit_mode_ ? 46.0f : 16.0f);
    renderer.draw_text(tile.id == "display" ? L"Display" : L"Sound",
                       island::ui::RectF{rect.left + 16.0f, rect.top + 6.0f,
                                         rect.right - (edit_mode_ ? 100.0f : 70.0f),
                                         rect.top + 28.0f},
                       theme.typography.body_size + 1.0f, theme.typography.title_weight, ink);
    renderer.draw_text(
        value_text,
        island::ui::RectF{value_right - 140.0f, rect.top + 8.0f, value_right, rect.top + 28.0f},
        theme.typography.caption_size, theme.typography.weight, with_alpha(ink, 0.7f),
        island::ui::TextAlign::Right);

    const island::ui::RectF track = slider_track_rect(tile.id, rect);
    const float track_mid = track.center().y;
    renderer.fill_squircle(track, track.height() * 0.5f, exponent,
                           with_alpha(ink, available ? 0.20f : 0.10f));
    const float knob_x = track.left + track.width() * value;
    if (knob_x > track.left + 1.0f) {
        renderer.fill_squircle(island::ui::RectF{track.left, track.top, knob_x, track.bottom},
                               track.height() * 0.5f, exponent,
                               available && !(is_sound && volume_muted_) ? colors.accent
                                                                         : with_alpha(ink, 0.35f));
    }
    draw_tile_surface(
        renderer,
        island::ui::RectF{knob_x - 8.0f, track_mid - 8.0f, knob_x + 8.0f, track_mid + 8.0f}, 8.0f,
        exponent, available ? colors.on_tint : with_alpha(ink, 0.5f),
        with_alpha(black(1.0f), 0.12f));

    // End glyphs, like the reference sliders.
    if (is_sound) {
        renderer.draw_symbol(L"\uE767",
                             island::ui::RectF{rect.left + 12.0f, track_mid - 12.0f,
                                               rect.left + 36.0f, track_mid + 12.0f},
                             14.0f, with_alpha(ink, 0.9f));
        const island::ui::RectF mute = hits_.mute_button;
        draw_tile_surface(renderer, mute, mute.height() * 0.5f, exponent,
                          with_alpha(ink, volume_muted_ ? 0.92f : 0.14f), with_alpha(ink, 0.10f));
        renderer.draw_symbol(volume_muted_ ? L"\uE74F" : L"\uE995", mute, 14.0f,
                             volume_muted_ ? with_alpha(colors.surface, 1.0f)
                                           : with_alpha(ink, 0.9f));
        // Output device list (Windows sound settings) chevron.
        const island::ui::RectF output = hits_.output_button;
        draw_tile_surface(renderer, output, output.height() * 0.5f, exponent,
                          with_alpha(ink, hovered ? 0.16f : 0.10f), with_alpha(ink, 0.08f));
        renderer.draw_symbol(L"\uE70D", output, 10.0f, with_alpha(ink, 0.85f));
    } else {
        renderer.draw_symbol(L"\uE706",
                             island::ui::RectF{rect.left + 12.0f, track_mid - 10.0f,
                                               rect.left + 32.0f, track_mid + 10.0f},
                             12.0f, with_alpha(ink, 0.85f));
        renderer.draw_symbol(L"\uE706",
                             island::ui::RectF{rect.right - 36.0f, track_mid - 12.0f,
                                               rect.right - 12.0f, track_mid + 12.0f},
                             17.0f, with_alpha(ink, 0.9f));
    }
}

void ControlPanel::render_media(island::ui::Renderer& renderer, const island::ui::RectF& rect,
                                const core::Theme& theme, const core::ColorSet& colors,
                                float exponent, bool hovered) {
    const float radius = tile_radius("media", rect, theme, false);
    core::Color fill = with_alpha(colors.surface_raised, dark_ ? 0.55f : 0.58f);
    const core::Color border = with_alpha(colors.text, dark_ ? 0.10f : 0.08f);
    if (hovered) {
        fill = mix(fill, colors.text, 0.05f);
    }
    draw_tile_surface(renderer, rect, radius, exponent, fill, border);
    const core::Color ink = colors.text;
    const core::Color muted = with_alpha(colors.text, 0.68f);
    const float art = std::min(48.0f, rect.width() * 0.36f);
    const island::ui::RectF art_rect{rect.left + 14.0f, rect.top + 14.0f, rect.left + 14.0f + art,
                                     rect.top + 14.0f + art};
    const island::ui::RectF art_inner = art_rect.inset(1.0f);
    renderer.fill_squircle(art_rect, art * 0.30f, exponent,
                           media_.available ? with_alpha(colors.accent, 0.85f)
                                            : with_alpha(colors.text, 0.12f));
    renderer.draw_symbol(L"\uE768", art_inner, art * 0.42f,
                         media_.available ? colors.on_tint : with_alpha(ink, 0.55f));
    const float text_left = art_rect.right + 10.0f;
    const std::wstring title = media_.available ? media_.title : L"Not Playing";
    const std::wstring detail =
        media_.available ? (media_.detail.empty() ? L"Now playing" : media_.detail) : L"Media";
    renderer.draw_text(
        title, island::ui::RectF{text_left, rect.top + 14.0f, rect.right - 12.0f, rect.top + 36.0f},
        theme.typography.body_size, theme.typography.title_weight, ink);
    renderer.draw_text(
        detail,
        island::ui::RectF{text_left, rect.top + 34.0f, rect.right - 12.0f, rect.top + 54.0f},
        theme.typography.caption_size, theme.typography.weight, muted);

    const auto buttons = media_button_rects(rect);
    const std::array<const wchar_t*, 3> glyphs = {L"\uE892", media_.playing ? L"\uE769" : L"\uE768",
                                                  L"\uE893"};
    for (int i = 0; i < 3; ++i) {
        const island::ui::RectF& b = buttons[static_cast<std::size_t>(i)];
        draw_tile_surface(renderer, b, b.height() * 0.5f, exponent,
                          with_alpha(ink, i == 1 && media_.available ? 0.20f : 0.10f),
                          with_alpha(ink, 0.08f));
        renderer.draw_symbol(glyphs[static_cast<std::size_t>(i)], b, i == 1 ? 17.0f : 14.0f,
                             media_.available ? with_alpha(ink, 0.95f) : with_alpha(ink, 0.38f));
    }
}

void ControlPanel::render_round(island::ui::Renderer& renderer, const island::ui::RectF& rect,
                                const core::Theme& theme, const core::ColorSet& colors,
                                float exponent, const std::wstring& symbol,
                                const std::wstring& title, bool dim, bool error, bool selected,
                                bool hovered, bool pressed) {
    (void)exponent;
    const float radius = std::min(rect.width(), rect.height()) * 0.5f;
    const core::Color ink = colors.text;
    core::Color fill = error ? with_alpha(colors.danger, 0.30f)
                             : with_alpha(colors.surface_raised, dark_ ? 0.55f : 0.58f);
    core::Color border =
        error ? with_alpha(colors.danger, 0.85f) : with_alpha(colors.text, dark_ ? 0.10f : 0.08f);
    if (selected) {
        border = with_alpha(colors.accent, 0.95f);
    }
    if (hovered) {
        fill = mix(fill, ink, 0.07f);
    }
    if (pressed) {
        fill = mix(fill, ink, 0.13f);
    }
    if (dim) {
        fill = with_alpha(fill, 0.35f);
    }
    // Round tiles are true circles: exponent 2 with a half-side radius.
    draw_tile_surface(renderer, rect, radius, 2.0f, fill, border);
    const float icon = std::min(rect.width(), rect.height()) * 0.34f;
    const float top = rect.top + rect.height() * 0.16f;
    renderer.draw_symbol(symbol,
                         island::ui::RectF{rect.left, top, rect.right, top + rect.height() * 0.40f},
                         icon, dim ? with_alpha(ink, 0.5f) : with_alpha(ink, 0.95f));
    renderer.draw_text(title,
                       island::ui::RectF{rect.left + 4.0f, rect.bottom - 24.0f, rect.right - 4.0f,
                                         rect.bottom - 7.0f},
                       theme.typography.caption_size - 1.0f, theme.typography.title_weight,
                       dim ? with_alpha(ink, 0.55f) : ink, island::ui::TextAlign::Center);
}

void ControlPanel::render_tile(island::ui::Renderer& renderer, const shell::ControlPanelTile& tile,
                               const island::ui::RectF& rect, const core::Theme& theme,
                               const core::ColorSet& colors, float exponent, bool focused) {
    const bool compact_tile = tile.w == 1 && tile.h == 1;
    const bool hovered = hover_tile_ == tile.id;
    const bool pressed = pressed_tile_ == tile.id;
    const bool ring = focused && keyboard_mode_;

    if (ring && !edit_mode_) {
        const float radius = tile_radius(tile.id, rect, theme, compact_tile);
        renderer.fill_squircle(island::ui::RectF{rect.left - 3.0f, rect.top - 3.0f,
                                                 rect.right + 3.0f, rect.bottom + 3.0f},
                               radius + 3.0f, compact_tile ? 2.0f : exponent,
                               with_alpha(colors.accent, 0.95f));
    }
    if (tile.id == "display" || tile.id == "sound") {
        const island::ui::RectF track = slider_track_rect(tile.id, rect);
        if (tile.id == "sound") {
            hits_.mute_button = island::ui::RectF{rect.right - 46.0f, track.center().y - 14.0f,
                                                  rect.right - 18.0f, track.center().y + 14.0f};
            hits_.output_button = island::ui::RectF{rect.right - 32.0f, rect.top + 6.0f,
                                                    rect.right - 12.0f, rect.top + 26.0f};
        }
        render_slider(renderer, tile, rect, theme, colors, exponent, tile.id == "sound", hovered);
        return;
    }
    if (tile.id == "media") {
        const auto buttons = media_button_rects(rect);
        for (int i = 0; i < 3; ++i) {
            hits_.media[static_cast<std::size_t>(i)] = buttons[static_cast<std::size_t>(i)];
        }
        render_media(renderer, rect, theme, colors, exponent, hovered);
        return;
    }
    if (is_extension_id(tile.id)) {
        ExtensionTile ext;
        if (host_.extension_tile) {
            ext = host_.extension_tile(tile.id);
        }
        const bool error = !ext.error.empty();
        const std::wstring title =
            error ? L"Error" : (ext.title.empty() ? to_wide(tile.id) : ext.title);
        if (compact_tile) {
            render_round(renderer, rect, theme, colors, exponent,
                         ext.symbol.empty() ? L"\uE90F" : ext.symbol, title, false, error, ring,
                         hovered, pressed);
            return;
        }
        const float radius = tile_radius(tile.id, rect, theme, false);
        const float badge = rect.height() * 0.62f;
        const island::ui::RectF badge_rect{
            rect.left + 10.0f, rect.top + (rect.height() - badge) * 0.5f, rect.left + 10.0f + badge,
            rect.top + (rect.height() - badge) * 0.5f + badge};
        core::Color fill =
            error ? with_alpha(colors.danger, 0.35f)
                  : (ext.on ? with_alpha(colors.accent, 0.88f)
                            : with_alpha(colors.surface_raised, dark_ ? 0.55f : 0.58f));
        if (hovered) {
            fill = mix(fill, colors.text, 0.07f);
        }
        draw_tile_surface(renderer, rect, radius, exponent, fill,
                          with_alpha(colors.text, dark_ ? 0.10f : 0.08f));
        renderer.fill_squircle(badge_rect, badge * 0.5f, exponent,
                               ext.on ? with_alpha(colors.on_tint, 0.95f)
                                      : with_alpha(colors.text, 0.10f));
        renderer.draw_symbol(ext.symbol.empty() ? L"\uE90F" : ext.symbol, badge_rect, badge * 0.5f,
                             ext.on ? colors.accent : colors.text);
        const float text_left = badge_rect.right + 10.0f;
        const core::Color text_color = ext.on ? colors.on_tint : colors.text;
        const std::wstring value =
            error ? ext.error
                  : (ext.value.empty() ? (ext.detail.empty() ? L"Extension" : ext.detail)
                                       : ext.value);
        renderer.draw_text(
            title,
            island::ui::RectF{text_left, rect.top + 8.0f, rect.right - 10.0f, rect.top + 30.0f},
            theme.typography.body_size, theme.typography.title_weight, text_color);
        renderer.draw_text(value,
                           island::ui::RectF{text_left, rect.top + 28.0f, rect.right - 10.0f,
                                             rect.center().y + 12.0f},
                           theme.typography.caption_size, theme.typography.weight,
                           with_alpha(text_color, 0.8f));
        return;
    }
    if (tile.id == "wifi" || tile.id == "bluetooth" || tile.id == "nearby" ||
        tile.id == "darkmode" || tile.id == "focus") {
        const BuiltinInfo* info = builtin_info(tile.id);
        platform::ToggleState state;
        bool on = false;
        bool available = true;
        std::wstring value;
        if (tile.id == "wifi") {
            state = wifi_;
            available = state.available;
            on = state.on;
            if (!available) {
                value = L"Unavailable";
            } else if (!on) {
                value = L"Off";
            } else {
                value = wifi_ssid_.empty() ? L"On" : wifi_ssid_;
            }
        } else if (tile.id == "bluetooth") {
            state = bluetooth_;
            available = state.available;
            on = state.on;
            value = !available ? L"Unavailable" : (on ? L"On" : L"Off");
        } else if (tile.id == "nearby") {
            available = nearby_.available;
            on = nearby_.on;
            value = !available ? L"Set up" : (on ? L"On" : L"Off");
        } else if (tile.id == "darkmode") {
            on = host_.app_dark ? host_.app_dark() : dark_;
            value = on ? L"On" : L"Off";
        } else {
            state = focus_;
            available = state.available;
            on = state.on;
            value =
                !available
                    ? L"Unavailable"
                    : (on ? (state.detail.empty() || state.detail == L"On" ? L"On" : state.detail)
                          : L"Off");
        }
        render_toggle(renderer, rect, theme, colors, exponent, info->symbol, info->title, value, on,
                      available, tile.id == "darkmode", compact_tile, pending_ == tile.id, hovered,
                      pressed);
        return;
    }
    const BuiltinInfo* info = builtin_info(tile.id);
    render_round(
        renderer, rect, theme, colors, exponent, info != nullptr ? info->symbol : L"\uE90F",
        info != nullptr ? info->title : to_wide(tile.id), false, false, ring, hovered, pressed);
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
    const float gallery_h = gallery_height();
    const float footer_top = grid_bottom + gallery_h + kFooterGap;
    const float height = footer_top + kFooterButtonHeight + kControlPanelPad;
    hits_ = Hits{};
    hits_.panel = island::ui::RectF{0.0f, 0.0f, width, height};
    hits_.grid = island::ui::RectF{kControlPanelPad, kControlPanelPad, width - kControlPanelPad,
                                   grid_bottom};
    const float inner_left = kControlPanelPad;
    const float inner_width = width - kControlPanelPad * 2.0f;
    hits_.footer_button =
        island::ui::RectF{(width - kFooterButtonWidth) * 0.5f, footer_top,
                          (width + kFooterButtonWidth) * 0.5f, footer_top + kFooterButtonHeight};
    hits_.reset_button = island::ui::RectF{inner_left, footer_top, inner_left + 108.0f,
                                           footer_top + kFooterButtonHeight};
    if (edit_mode_) {
        hits_.footer_button =
            island::ui::RectF{width - kControlPanelPad - 108.0f, footer_top,
                              width - kControlPanelPad, footer_top + kFooterButtonHeight};
    }

    renderer.draw_squircle_glass(hits_.panel, std::min(theme.radius.panel + 8.0f, width * 0.5f),
                                 exponent, theme, dark, glass);

    for (const shell::ControlPanelTile& tile : layout_.tiles) {
        const island::ui::RectF rect =
            shell::control_tile_rect(tile, kControlPanelPad, kControlPanelPad, g.cell_size, g.gap);
        hits_.tiles[tile.id] = rect;
        if (edit_mode_) {
            hits_.remove_buttons[tile.id] = island::ui::RectF{rect.right - 30.0f, rect.top + 8.0f,
                                                              rect.right - 8.0f, rect.top + 30.0f};
            if (shell::control_tile_can_resize(tile.id)) {
                hits_.resize_buttons[tile.id] = island::ui::RectF{
                    rect.right - 52.0f, rect.bottom - 30.0f, rect.right - 8.0f, rect.bottom - 8.0f};
            }
        }
        if (edit_mode_) {
            // Accent outline under the tile content marks edit mode.
            const bool round = tile.w == 1 && tile.h == 1;
            const float radius = tile_radius(tile.id, rect, theme, round);
            renderer.fill_squircle(island::ui::RectF{rect.left - 2.0f, rect.top - 2.0f,
                                                     rect.right + 2.0f, rect.bottom + 2.0f},
                                   radius + 2.0f, round ? 2.0f : exponent,
                                   with_alpha(colors.accent, 0.85f));
        }
        render_tile(renderer, tile, rect, theme, colors, exponent, tile.id == focus_tile_);
    }

    if (edit_mode_) {
        // Per-tile controls above the tile content.
        for (const shell::ControlPanelTile& tile : layout_.tiles) {
            const auto it = hits_.tiles.find(tile.id);
            if (it == hits_.tiles.end()) {
                continue;
            }
            const auto remove_it = hits_.remove_buttons.find(tile.id);
            if (remove_it != hits_.remove_buttons.end()) {
                const island::ui::RectF button = remove_it->second;
                draw_tile_surface(renderer, button, button.height() * 0.5f, exponent,
                                  with_alpha(colors.surface, 0.92f),
                                  with_alpha(colors.accent, 0.9f));
                const float cx = button.center().x;
                const float cy = button.center().y;
                const float arm = 4.5f;
                renderer.fill_squircle(island::ui::RectF{cx - arm, cy - 1.0f, cx + arm, cy + 1.0f},
                                       1.0f, exponent, colors.text);
            }
            const auto resize_it = hits_.resize_buttons.find(tile.id);
            if (resize_it != hits_.resize_buttons.end()) {
                const island::ui::RectF button = resize_it->second;
                draw_tile_surface(renderer, button, button.height() * 0.5f, exponent,
                                  with_alpha(colors.surface, 0.90f),
                                  with_alpha(colors.accent, 0.9f));
                renderer.draw_text(tile.w == 2 ? L"2\u00D71" : L"4\u00D71", button,
                                   theme.typography.caption_size - 3.0f,
                                   theme.typography.title_weight, colors.text,
                                   island::ui::TextAlign::Center);
            }
        }
        // Gallery: tiles that are not on the grid yet.
        const std::vector<std::string> available = gallery_ids();
        if (!available.empty()) {
            float gy = grid_bottom + kGalleryTopGap;
            renderer.draw_text(L"Add tile",
                               island::ui::RectF{inner_left, gy, inner_left + inner_width,
                                                 gy + kGalleryTitleHeight},
                               theme.typography.caption_size, theme.typography.title_weight,
                               with_alpha(colors.text, 0.75f));
            gy += kGalleryTitleHeight;
            const float chip_width = (inner_width - kGalleryGap) * 0.5f;
            for (std::size_t i = 0; i < available.size(); ++i) {
                const int col = static_cast<int>(i % 2);
                const int row = static_cast<int>(i / 2);
                const island::ui::RectF chip{
                    inner_left + static_cast<float>(col) * (chip_width + kGalleryGap),
                    gy + static_cast<float>(row) * (kGalleryChipHeight + kGalleryGap),
                    inner_left + static_cast<float>(col) * (chip_width + kGalleryGap) + chip_width,
                    gy + static_cast<float>(row) * (kGalleryChipHeight + kGalleryGap) +
                        kGalleryChipHeight};
                const bool hot = contains(chip, hover_x_, hover_y_);
                draw_tile_surface(renderer, chip, chip.height() * 0.5f, exponent,
                                  with_alpha(colors.surface_raised, hot ? 0.85f : 0.6f),
                                  with_alpha(colors.text, 0.10f));
                const BuiltinInfo* info = builtin_info(available[i]);
                std::wstring label =
                    info != nullptr ? std::wstring(info->title) : to_wide(available[i]);
                if (is_extension_id(available[i]) && host_.extension_tile) {
                    const ExtensionTile ext = host_.extension_tile(available[i]);
                    if (!ext.title.empty()) {
                        label = ext.title;
                    }
                }
                renderer.draw_text(label, chip, theme.typography.caption_size,
                                   theme.typography.weight, colors.text,
                                   island::ui::TextAlign::Center);
                hits_.gallery.emplace_back(available[i], chip);
            }
        }
    }

    // Footer: Edit Controls / Done (+ Reset in edit mode), or an error pill.
    const bool show_error = !last_error_.empty() && !edit_mode_;
    const float footer_radius = kFooterButtonHeight * 0.5f;
    if (edit_mode_) {
        draw_tile_surface(renderer, hits_.reset_button, footer_radius, exponent,
                          with_alpha(colors.surface_raised, 0.6f), with_alpha(colors.text, 0.10f));
        renderer.draw_text(L"Reset", hits_.reset_button, theme.typography.caption_size,
                           theme.typography.title_weight, colors.text,
                           island::ui::TextAlign::Center);
    }
    const island::ui::RectF footer = hits_.footer_button;
    if (show_error) {
        draw_tile_surface(renderer, footer, footer_radius, exponent,
                          with_alpha(colors.danger, 0.24f), with_alpha(colors.danger, 0.75f));
        renderer.draw_text(last_error_, footer.inset(6.0f), theme.typography.caption_size - 1.0f,
                           theme.typography.weight, colors.text, island::ui::TextAlign::Center);
    } else {
        const std::wstring label = edit_mode_ ? L"Done" : L"Edit Controls";
        draw_tile_surface(renderer, footer, footer_radius, exponent,
                          with_alpha(colors.surface_raised, 0.62f), with_alpha(colors.text, 0.10f));
        renderer.draw_text(label, footer, theme.typography.caption_size,
                           theme.typography.title_weight, colors.text,
                           island::ui::TextAlign::Center);
    }
    if (edit_mode_ && !last_error_.empty()) {
        renderer.draw_text(last_error_,
                           island::ui::RectF{inner_left + 112.0f, footer_top, footer.left - 6.0f,
                                             footer_top + kFooterButtonHeight},
                           theme.typography.caption_size - 1.0f, theme.typography.weight,
                           with_alpha(colors.danger, 0.95f), island::ui::TextAlign::Right);
    }
    dirty_ = false;
}

} // namespace island::app
