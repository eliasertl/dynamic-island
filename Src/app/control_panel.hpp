#pragma once

#include "island/core/config.hpp"
#include "island/core/theme.hpp"
#include "island/platform/audio_outputs.hpp"
#include "island/platform/quick_settings.hpp"
#include "island/shell/control_panel.hpp"
#include "island/ui/renderer.hpp"

#include <array>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <filesystem>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <set>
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
    // The flyout height changed (tiles added or removed, error line shown or cleared, Sound
    // expanded): the App lays out the window again.
    std::function<void()> layout_changed;
    // Per-state glyph override (component id, state key) -> glyph; empty when none is set.
    std::function<std::wstring(const std::string& component, const std::string& state)>
        icon_override;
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
    /// Queue a worker read of radios, SSID, Focus and Nearby Sharing; wake() is called when done.
    void refresh_states();
    /// Apply finished worker results on the UI thread. Never waits for the worker.
    void poll();
    /// Signal from extension runtimes: repaint.
    void mark_dirty() {
        dirty_ = true;
    }
    /// Pull fresh media state (title, artist, artwork) without reloading the layout.
    void refresh_media();

    /// Step the hover and press animations; returns true while any of them still runs.
    bool tick();
    bool animating() const {
        return animating_;
    }
    /// Windows "show animations": when off, hover and press states switch at once.
    void set_animations_enabled(bool enabled);

    const shell::ControlPanelLayout& layout() const {
        return layout_;
    }
    bool edit_mode() const {
        return edit_mode_;
    }
    void set_edit_mode(bool edit);
    /// Close transient state (edit mode, drags, focus, hover and press animations) when the
    /// flyout hides.
    void reset_transient();

    float width_dip() const;
    float height_dip() const;
    shell::DesktopGrid grid() const;

    void render(ui::Renderer& renderer, const core::Theme& theme, bool dark, core::GlassMode glass,
                float dpi);
    void on_mouse_down(float x, float y);
    /// Returns true when a hover, press or slider state changed and a repaint is needed.
    bool on_mouse_move(float x, float y);
    bool on_mouse_leave();
    void on_mouse_up(float x, float y);
    /// Mouse wheel over the expanded Sound output list scrolls it. Returns true when the list
    /// scrolled and a repaint is needed.
    bool on_wheel(float delta, float x, float y);
    /// True while the Sound tile is expanded to its 4x4 output list.
    bool sound_expanded() const {
        return sound_expanded_;
    }
    /// Keyboard: Esc leaves edit mode; arrows/Tab move the tile focus; Enter or Space activates
    /// the focused tile; Delete removes it and R resizes it in edit mode.
    /// Returns true when it consumed the key.
    bool on_key(unsigned int vk);
    /// Last error from a failed widget action (also shown in the flyout footer).
    const std::wstring& last_error() const {
        return last_error_;
    }

private:
    struct Motion {
        float value = 0.0f;
        float target = 0.0f;
    };
    struct WorkerResult {
        enum class Kind {
            Refresh,
            Radio,
            Focus,
            Nearby,
            Ssid,
            Action,
            Outputs,
        };
        Kind kind = Kind::Refresh;
        std::uint64_t seq = 0;       // radio sequence for Radio/Ssid, focus sequence for Focus
        std::uint64_t focus_seq = 0; // Refresh: focus sequence when the job was queued
        std::uint64_t outputs_seq = 0; // Outputs: generation of the output list request
        int attempt = 0;             // Ssid: retry number (1-based)
        std::string error;
        std::vector<platform::AudioOutput> outputs;
        bool have_radios = false;
        platform::RadioStates radios;
        std::wstring ssid;
        bool have_focus = false;
        platform::ToggleState focus;
        bool have_nearby = false;
        platform::ToggleState nearby;
    };
    struct DelayedJob {
        std::chrono::steady_clock::time_point due;
        std::function<void()> job;
    };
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
        island::ui::RectF outputs_area;
        // Expanded Sound output list rows: (index in outputs_, rect).
        std::vector<std::pair<std::size_t, island::ui::RectF>> output_rows;
    };

    bool is_extension_id(const std::string& id) const;
    bool is_builtin(const std::string& id) const;
    void start_worker();
    void enqueue_job(std::function<void()> job, bool urgent);
    void enqueue_job_delayed(std::function<void()> job, std::chrono::milliseconds delay);
    void push_result(WorkerResult result);
    void toggle_radio(const std::string& id);
    void load_layout();
    void refresh_media_and_media_volume();
    void refresh_nearby();
    void maybe_schedule_ssid_retry();
    void schedule_ssid_retry(int attempt);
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

    // Pointer elements and hover/press animation (D-051).
    static std::string tile_key(const std::string& id);
    static std::string ctl_key(const std::string& name);
    std::string tile_at(float x, float y) const;
    std::string control_at(float x, float y) const;
    std::string element_at(float x, float y) const;
    bool set_target(std::map<std::string, Motion>& motions, const std::string& key, float target);
    bool update_hover_targets(const std::string& tile, const std::string& control);
    void advance_motions();
    void update_animating();
    float hover_value(const std::string& key) const;
    float press_value(const std::string& key) const;
    void clear_motions();
    void perform_element(const std::string& key);

    void render_tile(island::ui::Renderer& renderer, const shell::ControlPanelTile& tile,
                     const island::ui::RectF& rect, const core::Theme& theme,
                     const core::ColorSet& colors, float exponent, bool focused);
    void render_toggle(island::ui::Renderer& renderer, const island::ui::RectF& rect,
                       const core::Theme& theme, const core::ColorSet& colors, float exponent,
                       const std::wstring& symbol, const std::wstring& title,
                       const std::wstring& value, bool on, bool available, int tile_w, int tile_h,
                       bool pending, float hover, float press);
    void render_slider(island::ui::Renderer& renderer, const shell::ControlPanelTile& tile,
                       const island::ui::RectF& rect, const core::Theme& theme,
                       const core::ColorSet& colors, float exponent, bool is_sound, float hover,
                       bool draw_bg = true, float layer_alpha = 1.0f,
                       bool draw_output = true);
    void render_slider_bg(island::ui::Renderer& renderer, const shell::ControlPanelTile& tile,
                          const island::ui::RectF& rect, const core::Theme& theme, float exponent,
                          float hover);
    void render_sound_outputs(island::ui::Renderer& renderer, const shell::ControlPanelTile& tile,
                              const island::ui::RectF& rect, const core::Theme& theme,
                              const core::ColorSet& colors, float exponent, float hover,
                              bool draw_bg, float layer_alpha, bool draw_output = true);
    void expand_sound();
    void collapse_sound();
    void request_outputs();
    void set_default_output(std::size_t index);
    shell::ControlPanelLayout effective_layout() const;
    std::wstring state_icon(const std::string& component, const std::string& state,
                            const std::wstring& fallback) const;
    void render_media(island::ui::Renderer& renderer, const island::ui::RectF& rect,
                      const core::Theme& theme, const core::ColorSet& colors, float exponent,
                      float hover);
    void render_round(island::ui::Renderer& renderer, const island::ui::RectF& rect,
                      const core::Theme& theme, const core::ColorSet& colors, float exponent,
                      const std::wstring& symbol, bool dim, bool error, bool selected, float hover,
                      float press);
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
    // Sound tile 4x4 output menu (not saved to the layout).
    bool sound_expanded_ = false;
    float expand_motion_ = 0.0f;
    float expand_target_ = 0.0f;
    float sound_morph_t_ = 0.0f; // render interpolation 0 = 4x1, 1 = 4x4
    float sound_shape_exp_ = 2.0f; // squircle exponent morphs from capsule to theme
    std::vector<platform::AudioOutput> outputs_;
    bool outputs_loading_ = false;
    std::wstring outputs_error_;
    int outputs_scroll_ = 0;
    std::uint64_t outputs_seq_ = 0;
    MediaTileState media_;
    std::shared_ptr<const std::vector<std::uint8_t>> artwork_source_;
    std::vector<std::uint8_t> artwork_pixels_;
    bool artwork_valid_ = false;
    std::set<std::string> pending_; // tiles waiting on a worker action (slim progress bar)

    std::string drag_tile_;
    bool dragging_ = false;
    bool drag_moved_ = false;
    island::ui::PointF drag_start_{};
    std::string slider_drag_;

    std::string hover_tile_;
    std::string hover_control_;
    std::string press_target_;
    std::map<std::string, Motion> hover_motions_;
    std::map<std::string, Motion> press_motions_;
    bool animating_ = false;
    bool animations_enabled_ = true;
    std::chrono::steady_clock::time_point last_motion_step_{};

    std::string focus_tile_;
    bool keyboard_mode_ = false;
    std::wstring last_error_;

    // One persistent worker thread runs radio/Focus/shell work; the UI thread never joins it.
    std::mutex worker_mutex_;
    std::condition_variable worker_cv_;
    std::deque<std::function<void()>> worker_urgent_;
    std::deque<std::function<void()>> worker_jobs_;
    std::deque<DelayedJob> worker_delayed_;
    bool ssid_retry_active_ = false;
    bool worker_started_ = false;
    bool worker_stop_ = false;
    std::thread worker_thread_;
    std::mutex results_mutex_;
    std::vector<WorkerResult> results_;
    std::atomic<std::uint64_t> radio_seq_{0};
    std::atomic<std::uint64_t> focus_seq_{0};

    Hits hits_{};
};

} // namespace island::app
