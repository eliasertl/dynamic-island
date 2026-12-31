#pragma once

#include "island/core/config.hpp"
#include "island/core/theme.hpp"
#include "island/ui/renderer.hpp"
#include "island/widgets/updates.hpp"

#include <functional>
#include <string>
#include <utility>
#include <vector>

namespace island::app {

/// One component option row in Settings > Components (a value that cycles through choices).
struct ComponentOptionView {
    std::string component;
    std::string key;
    std::string label;
    std::vector<std::string> choices;
    std::string value;
};

/// One icon state of a line element (for example battery "low" or sound "mute").
struct ElementStateView {
    std::string state;
    std::wstring label;
    std::wstring glyph;          // default glyph (single character)
    std::wstring override_glyph; // current override (empty when none)
};

struct ComponentView {
    std::string id;
    std::string title;
    bool enabled = true;
    std::vector<ComponentOptionView> options;
    // Line element controls (apply to island, pill and bar together).
    bool has_slot = false;
    bool shown = true;
    bool can_move_up = false;
    bool can_move_down = false;
    float min_width = 0.0f;
    std::string label_mode = "both"; // "icon", "text" or "both"
    std::vector<ElementStateView> icon_states;
};

struct ExtensionView {
    std::string id;
    std::string name;
    std::string version;
    std::string type;
    std::string author;
    std::string description;
    std::string error;
    bool enabled = false;
    std::vector<std::pair<std::string, bool>> permissions; // name, granted
};

struct UpdateView {
    enum class Status {
        Idle,
        Checking,
        Done,
        Error,
    };
    Status status = Status::Idle;
    std::wstring message;
    bool has_release = false;
    std::wstring version;
    std::wstring date;
    std::vector<island::widgets::MarkdownBlock> notes;
    bool newer = false;
    bool installer_available = false;
    bool downloading = false;
    std::wstring downloaded_file;
};

/// Kept for the App's layout code; the Elements list no longer renders in the Menu bar pane.
struct MenuSlotView {
    std::string id;
    std::wstring title;
    bool hidden = false;
    bool icon_only = false;
    bool separator = false;
    bool enabled = true;
    float min_width = 0.0f;
};

/// One element of the live preview strip. Rects are relative to the preview content rect.
struct PreviewItem {
    std::string id;
    std::wstring title;
    island::ui::RectF rect;
    bool hidden = false;
    bool separator = false;
    bool icon_only = false;
    bool selected = false;
};

/// Everything the Settings window shows. The App builds it from live state on demand.
struct SettingsData {
    island::core::Settings settings;
    std::wstring version;
    std::vector<std::string> themes;
    std::vector<std::string> profiles;
    std::vector<ComponentView> components;
    std::vector<ExtensionView> extensions;
    UpdateView update;
    std::wstring extension_message;
    std::wstring profile_message;
    bool safe_mode = false;

    // Live preview strip (drawn by the App with the real renderer and components).
    std::function<void(island::ui::Renderer&, const island::ui::RectF&)> draw_preview;
    std::vector<PreviewItem> preview_items;  // kept for the App, not rendered as hit targets
    std::vector<PreviewItem> preview_hidden; // kept for the App
    std::string selected_slot;
    std::wstring preview_message;

    // Settings > Menu bar: global row options of the active mode's layout.
    bool bar_mode = false;
    std::string mode_name = "island";
    std::string row_align = "left";
    float bar_height = 28.0f;
    float bar_padding = 0.0f;
    float row_gap = 4.0f;
    float icon_size = 14.0f;
    float text_size = 0.0f;
    std::vector<MenuSlotView> menu_slots;

    // Separators of the active layout (Components > Layout section).
    std::vector<std::string> layout_separators;
};

/// Actions from the Settings window back to the App. All of them persist and redraw.
struct SettingsActions {
    std::function<void()> request_redraw;
    std::function<void(const std::string&)> set_pane;
    std::function<void(island::core::GlassMode)> set_glass_mode;
    std::function<void(float)> set_glass_strength;
    std::function<void(const std::string&)> set_theme;
    std::function<void(const std::string&)> set_theme_variant;
    std::function<void(island::core::AppMode)> set_mode;
    std::function<void(island::core::BarNotificationPosition)> set_bar_position;
    std::function<void(const std::string&)> set_launcher_trigger;
    std::function<void(const std::string&)> set_flyout_trigger;
    std::function<void(const std::string&, const std::string&, const std::string&)>
        set_component_option;
    std::function<void(const std::string&, bool)> set_component_enabled;
    std::function<void(bool)> set_overlay;
    std::function<void(bool)> set_autostart;
    std::function<void(const std::string&)> profile_switch;
    std::function<void(const std::string&)> profile_create;
    std::function<void(const std::string&, const std::string&)> profile_rename;
    std::function<void(const std::string&)> profile_duplicate;
    std::function<void(const std::string&)> profile_delete;
    std::function<void()> export_profile;
    std::function<void()> import_profile;
    std::function<void()> extension_install;
    std::function<void(const std::string&)> extension_remove;
    std::function<void(const std::string&, bool)> extension_enable;
    std::function<void(const std::string&, const std::string&, bool)> extension_permission;
    std::function<void()> update_check;
    std::function<void()> update_install;
    std::function<void()> close_window;

    // Menu bar pane (global row options of the active mode layout).
    std::function<void(const std::string&)> select_slot;
    std::function<void(const std::string&, const std::string&, bool, float)> preview_reorder;
    std::function<void(const std::string&, bool)> preview_set_hidden;
    std::function<void(const std::string&, bool)> set_slot_hidden;
    std::function<void(const std::string&, bool)> set_slot_icon_only;
    std::function<void(const std::string&, float)> set_slot_min_width;
    std::function<void(const std::string&, int)> set_slot_order_step;
    std::function<void(const std::string&)> add_separator_after;
    std::function<void(const std::string&)> remove_slot;
    std::function<void()> reset_layout;
    std::function<void(const std::string&, float)> set_layout_option;
    std::function<void(const std::string&)> set_row_align;

    // Components pane: per-element settings shared by island, pill and bar.
    std::function<void(const std::string&, bool)> set_element_hidden;
    std::function<void(const std::string&, const std::string&)> set_element_label_mode;
    std::function<void(const std::string&, int)> move_element_step;
    std::function<void(const std::string&, float)> set_element_min_width;
    std::function<void(const std::string&, const std::string&, const std::string&)>
        set_element_icon_override; // component, state, glyph ("" resets)
    std::function<void(const std::string&)> reset_component;
    std::function<void(const std::string&)> remove_separator;
};

/// Custom-drawn Settings window content (island_ui): tabs, live preview strip, component
/// cards and options, keyboard focus, hit testing and the icon glyph picker. The App owns the
/// native window and draws the preview.
class SettingsWindow {
public:
    SettingsWindow();

    void init(SettingsActions actions, float dpi);
    void set_pane(const std::string& pane);
    const std::string& pane() const {
        return pane_;
    }
    /// Reset transient state (edit fields, scroll, focus, picker) when the window opens.
    void reset();

    void render(island::ui::Renderer& renderer, float width, float height,
                const island::core::Theme& theme, bool dark, float dpi, const SettingsData& data);
    void on_mouse_down(float x, float y);
    /// Returns true when a slider or the picker grid scrolled and a repaint is needed.
    bool on_mouse_move(float x, float y);
    void on_mouse_up(float x, float y);
    void on_wheel(float delta, float x, float y);
    /// Returns true when the key was consumed. Esc closes the picker or cancels an edit first.
    bool on_key(unsigned int vk);
    void on_char(wchar_t ch);

    static const std::vector<std::string>& pane_names();
    static island::ui::RectF preview_tray_rect(float width);
    static island::ui::RectF preview_content_rect(float width);

private:
    struct RenderCtx;
    struct Hit {
        island::ui::RectF rect;
        std::string slider; // non-empty: drag updates this slider
        float slider_value = 0.0f;
        std::function<void()> action;
        bool focusable = true;
    };
    enum class EditField {
        None,
        LauncherTrigger,
        FlyoutTrigger,
        ProfileNew,
        ProfileRename,
        GlyphSearch,
        GlyphHex,
    };

    void render_title(RenderCtx& ctx);
    void render_tabs(RenderCtx& ctx);
    void render_preview(RenderCtx& ctx);
    void render_components(RenderCtx& ctx);
    void render_component_card(RenderCtx& ctx, const ComponentView& component);
    void render_glyph_picker(RenderCtx& ctx);
    void render_menu_bar(RenderCtx& ctx);
    void render_accounts(RenderCtx& ctx);
    void render_shortcuts(RenderCtx& ctx);
    void render_appearance(RenderCtx& ctx);
    void render_extensions(RenderCtx& ctx);
    void render_updates(RenderCtx& ctx);
    void render_about(RenderCtx& ctx);

    void add_hit(const island::ui::RectF& rect, std::function<void()> action);
    void draw_button(RenderCtx& ctx, float x, float y, float width, const std::wstring& label,
                     bool primary, std::function<void()> action);
    void draw_small_button(RenderCtx& ctx, float x, float y, float width, float height,
                           const std::wstring& label, bool active, bool enabled,
                           std::function<void()> action);
    void draw_segmented(RenderCtx& ctx, float x, float y, float width,
                        const std::vector<std::wstring>& labels, int selected,
                        const std::function<void(int)>& on_select);
    void draw_toggle(RenderCtx& ctx, float x, float y, bool on, std::function<void()> action);
    void draw_slider(RenderCtx& ctx, float x, float y, float width, const std::string& id,
                     float value, bool available);
    void draw_text_field(RenderCtx& ctx, float x, float y, float width, EditField field,
                         const std::wstring& label, const std::wstring& value);
    void draw_plain_field(RenderCtx& ctx, const island::ui::RectF& rect, EditField field,
                          const std::wstring& value, const std::wstring& placeholder);
    void draw_section(RenderCtx& ctx, const std::wstring& title, const std::wstring& description);
    void draw_row_text(RenderCtx& ctx, float x, float row_top, float width,
                       const std::wstring& label, const std::wstring& description);
    float draw_option_row(RenderCtx& ctx, const std::wstring& label,
                          const std::wstring& description,
                          const std::function<void(float)>& draw_control);
    void draw_small(RenderCtx& ctx, float x, float y, float width, const std::wstring& text,
                    const island::core::Color& color, bool wrap = false);
    float apply_slider_value(const std::string& id, float x);
    void commit_edit();
    void cancel_edit();
    void ensure_focus_visible();
    void open_picker(const std::string& component, const std::wstring& component_title,
                     const ElementStateView& state);
    void close_picker();
    bool apply_hex_override();
    island::ui::RectF picker_panel_rect(float width, float height) const;
    island::ui::RectF picker_grid_rect(float width, float height) const;

    SettingsActions actions_;
    float dpi_ = 96.0f;
    std::string pane_ = "Appearance";
    std::string profile_selected_;
    std::vector<Hit> hits_;
    std::vector<std::pair<std::string, island::ui::RectF>> preview_hits_;
    std::vector<std::pair<std::string, island::ui::RectF>> hidden_hits_;
    island::ui::RectF preview_rect_{};
    island::ui::RectF preview_content_{};
    float content_top_ = 240.0f;
    float content_bottom_ = 560.0f;
    bool in_preview_ = false;
    bool in_picker_ = false;
    float content_left_ = 24.0f;
    float content_right_ = 836.0f;
    float scroll_ = 0.0f;
    float max_scroll_ = 0.0f;
    island::ui::RectF slider_rect_{};
    std::string slider_drag_;
    EditField editing_ = EditField::None;
    island::ui::RectF edit_field_rect_{};
    std::wstring edit_buffer_;
    std::wstring edit_target_;
    float width_ = 860.0f;
    float height_ = 600.0f;
    float tab_scroll_ = 0.0f;
    int focus_index_ = -1;
    bool keyboard_mode_ = false;

    // Glyph picker state.
    bool picker_open_ = false;
    std::string picker_component_;
    std::string picker_state_;
    std::wstring picker_component_title_;
    std::wstring picker_state_label_;
    std::wstring picker_search_;
    std::wstring picker_hex_;
    int picker_scroll_ = 0;
    int picker_filtered_count_ = 0;
};

} // namespace island::app
