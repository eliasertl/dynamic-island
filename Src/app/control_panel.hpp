#pragma once

#include "island/core/config.hpp"
#include "island/core/theme.hpp"
#include "island/platform/quick_settings.hpp"
#include "island/shell/control_panel.hpp"
#include "island/ui/renderer.hpp"

#include <array>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace island::app {

/// One extension widget shown as a tile in the Control Panel flyout.
struct ExtensionTile {
    std::string id;
    std::wstring title;
    std::wstring value;
    std::wstring detail;
    std::wstring symbol;
    bool on = false;
    std::wstring error;
};

/// Media tile data from the media component.
struct MediaTileState {
    bool available = false;
    bool playing = false;
    std::wstring title;
    std::wstring detail;
    std::shared_ptr<const std::vector<std::uint8_t>> artwork;
};

/// Everything the Control Panel flyout needs from the app.
struct ControlPanelHost {
    std::filesystem::path layouts_dir;
    std::function<void()> wake; // thread-safe: posts to the UI thread and calls poll()
    std::function<void()> open_settings;
    std::function<void()> toggle_notes;
    std::function<void()> toggle_launcher;
    std::function<void()> start_timers;
    std::function<void()> open_world_clock;
    std::function<void()> close_flyout;
    std::function<MediaTileState()> media_state;
    std::function<void(int command)> media_command; // 0 toggle, 1 next, 2 previous
    std::function<std::vector<std::string>()> extension_ids;
    std::function<ExtensionTile(const std::string&)> extension_tile;
    std::function<void(const std::string&)> extension_click;
    // Dark Mode tile: the app colour variant (Settings > Appearance).
    std::function<bool()> app_dark;
    std::function<void(bool dark)> set_app_dark;
    // The flyout height changed (tiles added or removed, error line shown or cleared): the
    // App lays out the window again.
    std::function<void()> layout_changed;
};

/// State and input for the Control Panel flyout window. The App owns the window and backdrop;
/// this class owns grid layout, widget state, the blur-shadow/glass background and painting.
class ControlPanel {
public:
    ControlPanel();
    ~ControlPanel();
    ControlPanel(const ControlPanel&) = delete;
    ControlPanel& operator=(const ControlPanel&) = delete;

    void init(ControlPanelHost host);
    void set_dark(bool dark) {
        dark_ = dark;
    }

    /// Reload layouts\controlpanel.json and widget states. Called when the flyout opens and on
    /// settings or file changes.
    void reload();
    /// Start reading radios and Focus state on a worker thread; wake() is called when done.
    void refresh_states();
    /// Join finished worker results on the UI thread.
    void poll();
    /// Signal from extension runtimes: repaint.
    void mark_dirty() {
        dirty_ = true;
    }
    /// Pull fresh media state (title, artist, artwork) without reloading the layout.
    void refresh_media();

    const shell::ControlPanelLayout& layout() const {
        return layout_;
    }
    bool edit_mode() const {
        return edit_mode_;
    }
    void set_edit_mode(bool edit);
    /// Close transient state (edit mode, drags, focus) when the flyout hides.
    void reset_transient();

    float width_dip() const;
    float height_dip() const;
    shell::DesktopGrid grid() const;

    void render(ui::Renderer& renderer, const core::Theme& theme, bool dark, core::GlassMode glass,
                float dpi);
    void on_mouse_down(float x, float y);
    void on_mouse_move(float x, float y);
    void on_mouse_up(float x, float y);
    /// Keyboard: Esc leaves edit mode; arrows/Tab move the tile focus; Enter or Space activates
    /// the focused tile; Delete removes it and R resizes it in edit mode.
    /// Returns true when it consumed the key.
    bool on_key(unsigned int vk);
    /// Last error from a failed widget action (also shown in the flyout footer).
    const std::wstring& last_error() const {
        return last_error_;
    }

private:
    struct WorkerState;
    struct Hits {
        island::ui::RectF panel;
        island::ui::RectF footer_button;
        island::ui::RectF settings_button;
        island::ui::RectF reset_button;
        island::ui::RectF grid;
        std::map<std::string, island::ui::RectF> tiles;
        std::map<std::string, island::ui::RectF> remove_buttons;
        std::map<std::string, island::ui::RectF> resize_buttons;
        std::vector<std::pair<std::string, island::ui::RectF>> gallery;
        std::array<island::ui::RectF, 3> media{};
        island::ui::RectF mute_button;
        island::ui::RectF output_button;
    };

    bool is_extension_id(const std::string& id) const;
    bool is_builtin(const std::string& id) const;
    void run_job(std::function<void(std::shared_ptr<WorkerState>)> job);
    void toggle_radio(const std::string& id);
    void load_layout();
    void save_layout();
    void refresh_media_and_media_volume();
    void toggle_widget(const std::string& id, const island::ui::RectF& rect);
    void open_snap_layouts();
    void activate_focused();
    void move_focus(int step);
    void show_error(std::wstring error);
    void after_layout_change(bool relayout);
    std::vector<std::string> gallery_ids() const;
    float gallery_height() const;
    island::ui::RectF slider_track_rect(const std::string& id, const island::ui::RectF& rect) const;
    bool apply_slider(const std::string& id, const island::ui::RectF& rect, float x);

    void render_tile(island::ui::Renderer& renderer, const shell::ControlPanelTile& tile,
                     const island::ui::RectF& rect, const core::Theme& theme,
                     const core::ColorSet& colors, float exponent, bool focused);
    void render_toggle(island::ui::Renderer& renderer, const island::ui::RectF& rect,
                       const core::Theme& theme, const core::ColorSet& colors, float exponent,
                       const std::wstring& symbol, const std::wstring& title,
                       const std::wstring& value, bool on, bool available, int tile_w, int tile_h,
                       bool pending, bool hovered, bool pressed);
    void render_slider(island::ui::Renderer& renderer, const shell::ControlPanelTile& tile,
                       const island::ui::RectF& rect, const core::Theme& theme,
                       const core::ColorSet& colors, float exponent, bool is_sound, bool hovered);
    void render_media(island::ui::Renderer& renderer, const island::ui::RectF& rect,
                      const core::Theme& theme, const core::ColorSet& colors, float exponent,
                      bool hovered);
    void render_round(island::ui::Renderer& renderer, const island::ui::RectF& rect,
                      const core::Theme& theme, const core::ColorSet& colors, float exponent,
                      const std::wstring& symbol, bool dim, bool error, bool selected, bool hovered,
                      bool pressed);
    ControlPanelHost host_;
    bool dark_ = false;
    bool dirty_ = true;
    shell::ControlPanelLayout layout_;
    bool edit_mode_ = false;
    core::GlassMode glass_ = core::GlassMode::Off;

    platform::ToggleState wifi_, bluetooth_, nearby_, focus_, darkmode_;
    std::wstring wifi_ssid_;
    bool brightness_available_ = false;
    int brightness_ = -1;
    bool volume_available_ = false;
    float volume_ = 0.0f;
    bool volume_muted_ = false;
    MediaTileState media_;
    std::shared_ptr<const std::vector<std::uint8_t>> artwork_source_;
    std::vector<std::uint8_t> artwork_pixels_;
    bool artwork_valid_ = false;
    std::string pending_; // tile waiting on a worker action (progress indicator)

    std::string drag_tile_;
    bool dragging_ = false;
    bool drag_moved_ = false;
    island::ui::PointF drag_start_{};
    std::string slider_drag_;

    std::string hover_tile_;
    std::string pressed_tile_;
    float hover_x_ = -1000.0f;
    float hover_y_ = -1000.0f;
    std::string focus_tile_;
    bool keyboard_mode_ = false;
    std::wstring last_error_;

    std::shared_ptr<WorkerState> worker_;
    std::thread worker_thread_;
    Hits hits_{};
};

} // namespace island::app
