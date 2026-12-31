#include "settings_window.hpp"

#include "island/core/layout.hpp"
#include "island/core/text.hpp"

#include <windows.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cwchar>

namespace island::app {
namespace {

island::core::Color with_alpha(island::core::Color color, float alpha) {
    color.a = alpha;
    return color;
}

bool rect_contains(const island::ui::RectF& rect, float x, float y) {
    return x >= rect.left && x <= rect.right && y >= rect.top && y <= rect.bottom;
}

std::wstring to_wide(std::string_view text) {
    return island::core::utf8_to_wide(text);
}

std::wstring percent_label(float value) {
    wchar_t buffer[16]{};
    swprintf_s(buffer, L"%d%%", static_cast<int>(std::lround(value * 100.0f)));
    return buffer;
}

std::wstring px_label(float value) {
    wchar_t buffer[24]{};
    swprintf_s(buffer, L"%d px", static_cast<int>(std::lround(value)));
    return buffer;
}

std::string extension_type_label(const std::string& type) {
    if (type == "component") {
        return "Component";
    }
    if (type == "controlPanelWidget") {
        return "Control Panel widget";
    }
    if (type == "desktopWidget") {
        return "Desktop widget";
    }
    if (type == "notificationAdapter") {
        return "Notification adapter";
    }
    if (type == "launcherActions") {
        return "Launcher actions";
    }
    if (type == "appSupport") {
        return "App support";
    }
    return type;
}

constexpr float kTitleHeight = 44.0f;
constexpr float kTabTop = 46.0f;
constexpr float kTabHeight = 30.0f;
constexpr float kTabGap = 4.0f;
constexpr float kTabPad = 22.0f;
constexpr float kPreviewTop = 86.0f;
constexpr float kTrayHeight = 72.0f;
constexpr float kPreviewMargin = 16.0f;
constexpr float kLabelColumn = 296.0f;
constexpr float kRowHeight = 44.0f;

/// Thin 2 DIP focus frame around a control (drawn after the control content, outline only).
void draw_focus_frame(island::ui::Renderer& renderer, const island::ui::RectF& rect,
                      const island::core::Theme& theme, const island::core::Color& color) {
    const island::ui::RectF outer{rect.left - 3.0f, rect.top - 3.0f, rect.right + 3.0f,
                                  rect.bottom + 3.0f};
    const float t = 2.0f;
    const float r = theme.radius.control + 2.0f;
    renderer.fill_squircle(island::ui::RectF{outer.left, outer.top, outer.right, outer.top + t}, r,
                           theme.squircle_exponent, color);
    renderer.fill_squircle(
        island::ui::RectF{outer.left, outer.bottom - t, outer.right, outer.bottom}, r,
        theme.squircle_exponent, color);
    renderer.fill_squircle(island::ui::RectF{outer.left, outer.top, outer.left + t, outer.bottom},
                           r, theme.squircle_exponent, color);
    renderer.fill_squircle(island::ui::RectF{outer.right - t, outer.top, outer.right, outer.bottom},
                           r, theme.squircle_exponent, color);
}

const float kWidthSteps[] = {0.0f, 24.0f, 48.0f, 72.0f, 96.0f, 120.0f, 160.0f, 200.0f, 240.0f};

} // namespace

struct SettingsWindow::RenderCtx {
    island::ui::Renderer& r;
    const island::core::Theme& theme;
    const island::core::ColorSet& colors;
    const SettingsData& data;
    bool dark = false;
    float left = 24.0f;
    float right = 836.0f;
    float top = 56.0f;
    float bottom = 580.0f;
    float y = 0.0f;
    bool first_section = true;
};

const std::vector<std::string>& SettingsWindow::pane_names() {
    static const std::vector<std::string> names = {"Components", "Menu bar",   "Accounts",
                                                   "Shortcuts",  "Appearance", "Extensions",
                                                   "Updates",    "About"};
    return names;
}

island::ui::RectF SettingsWindow::preview_tray_rect(float width) {
    return island::ui::RectF{kPreviewMargin, kPreviewTop,
                             std::max(kPreviewMargin + 120.0f, width - kPreviewMargin),
                             kPreviewTop + kTrayHeight};
}

island::ui::RectF SettingsWindow::preview_content_rect(float width) {
    return preview_tray_rect(width).inset(8.0f);
}

SettingsWindow::SettingsWindow() = default;

void SettingsWindow::init(SettingsActions actions, float dpi) {
    actions_ = std::move(actions);
    dpi_ = dpi;
}

void SettingsWindow::set_pane(const std::string& pane) {
    for (const std::string& name : pane_names()) {
        if (name == pane) {
            pane_ = pane;
            break;
        }
    }
    scroll_ = 0.0f;
    focus_index_ = -1;
    keyboard_mode_ = false;
    tab_scroll_ = 0.0f;
    cancel_edit();
}

void SettingsWindow::reset() {
    scroll_ = 0.0f;
    cancel_edit();
    slider_drag_.clear();
    drag_slot_.clear();
    focus_index_ = -1;
    keyboard_mode_ = false;
    tab_scroll_ = 0.0f;
}

void SettingsWindow::cancel_edit() {
    editing_ = EditField::None;
    edit_buffer_.clear();
    edit_target_.clear();
}

void SettingsWindow::commit_edit() {
    const std::wstring buffer = edit_buffer_;
    const EditField field = editing_;
    const std::wstring target = edit_target_;
    cancel_edit();
    const std::string text = island::core::wide_to_utf8(buffer);
    switch (field) {
    case EditField::LauncherTrigger:
        if (!text.empty() && actions_.set_launcher_trigger) {
            actions_.set_launcher_trigger(text);
        }
        break;
    case EditField::FlyoutTrigger:
        if (!text.empty() && actions_.set_flyout_trigger) {
            actions_.set_flyout_trigger(text);
        }
        break;
    case EditField::ProfileNew:
        if (!text.empty() && actions_.profile_create) {
            actions_.profile_create(text);
        }
        break;
    case EditField::ProfileRename:
        if (!text.empty() && actions_.profile_rename) {
            const std::string from = island::core::wide_to_utf8(target);
            if (profile_selected_ == from) {
                profile_selected_ = text;
            }
            actions_.profile_rename(from, text);
        }
        break;
    case EditField::None:
        break;
    }
}

void SettingsWindow::add_hit(const island::ui::RectF& rect, std::function<void()> action) {
    // Preview controls live above the scrolling content and are not clipped by its bounds.
    // Scrolling-content hits are clamped to the visible band, so a scrolled-out control cannot
    // be clicked through the tabs or the preview tray.
    island::ui::RectF clipped = rect;
    if (!in_preview_) {
        if (rect.bottom < content_top_ || rect.top > content_bottom_) {
            return;
        }
        clipped.top = std::max(rect.top, content_top_);
        clipped.bottom = std::min(rect.bottom, content_bottom_);
    }
    Hit hit;
    hit.rect = clipped;
    hit.action = std::move(action);
    hits_.push_back(std::move(hit));
}

void SettingsWindow::draw_button(RenderCtx& ctx, float x, float y, float width,
                                 const std::wstring& label, bool primary,
                                 std::function<void()> action) {
    const island::ui::RectF rect{x, y, x + width, y + 28.0f};
    ctx.r.fill_squircle(rect, ctx.theme.radius.control, ctx.theme.squircle_exponent,
                        primary ? with_alpha(ctx.colors.accent, 0.92f)
                                : with_alpha(ctx.colors.surface_raised, 0.85f));
    ctx.r.draw_text(label, rect, ctx.theme.typography.caption_size,
                    ctx.theme.typography.title_weight,
                    primary ? ctx.colors.on_tint : ctx.colors.text, island::ui::TextAlign::Center);
    if (action) {
        add_hit(rect, std::move(action));
    }
}

void SettingsWindow::draw_small_button(RenderCtx& ctx, float x, float y, float width, float height,
                                       const std::wstring& label, bool active, bool enabled,
                                       std::function<void()> action) {
    const island::ui::RectF rect{x, y, x + width, y + height};
    const island::core::Color fill =
        active ? with_alpha(ctx.colors.accent, enabled ? 0.90f : 0.35f)
               : with_alpha(ctx.colors.surface_raised, enabled ? 0.80f : 0.35f);
    ctx.r.fill_squircle(rect, ctx.theme.radius.control, ctx.theme.squircle_exponent, fill);
    const island::core::Color ink =
        active ? ctx.colors.on_tint : (enabled ? ctx.colors.text : ctx.colors.text_muted);
    ctx.r.draw_text(label, rect, ctx.theme.typography.caption_size - 1.0f,
                    ctx.theme.typography.title_weight, ink, island::ui::TextAlign::Center);
    if (action && enabled) {
        add_hit(rect, std::move(action));
    }
}

void SettingsWindow::draw_segmented(RenderCtx& ctx, float x, float y, float width,
                                    const std::vector<std::wstring>& labels, int selected,
                                    const std::function<void(int)>& on_select) {
    if (labels.empty()) {
        return;
    }
    const float gap = 4.0f;
    const float segment =
        (width - gap * static_cast<float>(labels.size() - 1)) / static_cast<float>(labels.size());
    for (std::size_t i = 0; i < labels.size(); ++i) {
        const float left = x + static_cast<float>(i) * (segment + gap);
        const island::ui::RectF rect{left, y, left + segment, y + 28.0f};
        const bool active = static_cast<int>(i) == selected;
        ctx.r.fill_squircle(rect, ctx.theme.radius.control, ctx.theme.squircle_exponent,
                            active ? with_alpha(ctx.colors.accent, 0.92f)
                                   : with_alpha(ctx.colors.surface_raised, 0.78f));
        ctx.r.draw_text(labels[i], rect, ctx.theme.typography.caption_size,
                        active ? ctx.theme.typography.title_weight : ctx.theme.typography.weight,
                        active ? ctx.colors.on_tint : ctx.colors.text,
                        island::ui::TextAlign::Center);
        if (on_select) {
            add_hit(rect, [on_select, index = static_cast<int>(i)] { on_select(index); });
        }
    }
}

void SettingsWindow::draw_toggle(RenderCtx& ctx, float x, float y, bool on,
                                 std::function<void()> action) {
    const island::ui::RectF track{x, y, x + 40.0f, y + 22.0f};
    ctx.r.fill_squircle(track, 11.0f, ctx.theme.squircle_exponent,
                        on ? ctx.colors.accent : with_alpha(ctx.colors.separator, 0.9f));
    const float knob_x = on ? track.right - 11.0f : track.left + 11.0f;
    ctx.r.draw_dot(island::ui::PointF{knob_x, track.center().y}, 8.0f, ctx.colors.on_tint);
    ctx.r.draw_text(on ? L"On" : L"Off",
                    island::ui::RectF{track.right + 6.0f, y - 4.0f, track.right + 40.0f, y + 26.0f},
                    ctx.theme.typography.caption_size, ctx.theme.typography.weight,
                    ctx.colors.text_muted);
    if (action) {
        add_hit(island::ui::RectF{x - 4.0f, y - 8.0f, x + 76.0f, y + 30.0f}, std::move(action));
    }
}

void SettingsWindow::draw_slider(RenderCtx& ctx, float x, float y, float width,
                                 const std::string& id, float value, bool available) {
    const island::ui::RectF track{x, y - 3.0f, x + width, y + 3.0f};
    value = std::clamp(value, 0.0f, 1.0f);
    ctx.r.fill_squircle(track, 3.0f, ctx.theme.squircle_exponent,
                        with_alpha(ctx.colors.text, available ? 0.22f : 0.1f));
    const float knob_x = track.left + track.width() * value;
    if (knob_x > track.left + 2.0f) {
        ctx.r.fill_squircle(island::ui::RectF{track.left, track.top, knob_x, track.bottom}, 3.0f,
                            ctx.theme.squircle_exponent,
                            available ? ctx.colors.accent : with_alpha(ctx.colors.text, 0.3f));
    }
    ctx.r.draw_dot(island::ui::PointF{knob_x, track.center().y}, 7.0f,
                   available ? ctx.colors.on_tint : ctx.colors.text_muted);
    const island::ui::RectF hit{x - 8.0f, y - 16.0f, x + width + 8.0f, y + 16.0f};
    if (hit.bottom >= content_top_ && hit.top <= content_bottom_) {
        Hit h;
        h.rect = island::ui::RectF{hit.left, std::max(hit.top, content_top_), hit.right,
                                   std::min(hit.bottom, content_bottom_)};
        h.slider = id;
        h.slider_value = value;
        hits_.push_back(std::move(h));
    }
}

void SettingsWindow::draw_text_field(RenderCtx& ctx, float x, float y, float width, EditField field,
                                     const std::wstring& label, const std::wstring& value) {
    const island::ui::RectF rect{x, y, x + width, y + 30.0f};
    const bool active = editing_ == field;
    ctx.r.fill_squircle(rect, ctx.theme.radius.control, ctx.theme.squircle_exponent,
                        with_alpha(ctx.colors.surface_raised, active ? 0.95f : 0.7f));
    if (active) {
        ctx.r.fill_squircle(
            island::ui::RectF{rect.left + 8.0f, rect.bottom - 1.5f, rect.right - 8.0f, rect.bottom},
            0.75f, ctx.theme.squircle_exponent, ctx.colors.accent);
    }
    const std::wstring shown = active ? edit_buffer_ : value;
    if (shown.empty()) {
        ctx.r.draw_text(
            label, island::ui::RectF{rect.left + 10.0f, rect.top, rect.right - 10.0f, rect.bottom},
            ctx.theme.typography.caption_size, ctx.theme.typography.weight, ctx.colors.text_muted);
    } else {
        ctx.r.draw_text(
            shown, island::ui::RectF{rect.left + 10.0f, rect.top, rect.right - 10.0f, rect.bottom},
            ctx.theme.typography.body_size, ctx.theme.typography.weight, ctx.colors.text);
    }
    if (active) {
        edit_field_rect_ = rect;
        const float text_width = ctx.r.measure_text(edit_buffer_, ctx.theme.typography.body_size,
                                                    ctx.theme.typography.weight);
        const float caret_x = std::min(rect.left + 10.0f + text_width + 2.0f, rect.right - 6.0f);
        ctx.r.fill_squircle(
            island::ui::RectF{caret_x, rect.top + 6.0f, caret_x + 1.5f, rect.bottom - 6.0f}, 0.75f,
            ctx.theme.squircle_exponent, ctx.colors.accent);
    }
    const island::ui::RectF hit{rect.left, rect.top, rect.right, rect.bottom};
    if (hit.bottom >= content_top_ && hit.top <= content_bottom_) {
        Hit h;
        h.rect = island::ui::RectF{hit.left, std::max(hit.top, content_top_), hit.right,
                                   std::min(hit.bottom, content_bottom_)};
        h.action = [this, field, value, rect] {
            if (editing_ != field) {
                editing_ = field;
                edit_buffer_ = value;
                edit_target_.clear();
            }
            edit_field_rect_ = rect;
        };
        hits_.push_back(std::move(h));
    }
}

void SettingsWindow::draw_small(RenderCtx& ctx, float x, float y, float width,
                                const std::wstring& text, const island::core::Color& color,
                                bool wrap) {
    ctx.r.draw_text(text, island::ui::RectF{x, y, x + width, y + 80.0f},
                    ctx.theme.typography.caption_size - 1.0f, ctx.theme.typography.weight, color,
                    island::ui::TextAlign::Left, L"", wrap);
}

void SettingsWindow::draw_section(RenderCtx& ctx, const std::wstring& title,
                                  const std::wstring& description) {
    if (!ctx.first_section) {
        ctx.y += 12.0f;
        ctx.r.fill_squircle(island::ui::RectF{ctx.left, ctx.y, ctx.right, ctx.y + 1.0f}, 0.5f,
                            ctx.theme.squircle_exponent, with_alpha(ctx.colors.separator, 0.5f));
        ctx.y += 12.0f;
    }
    ctx.first_section = false;
    ctx.r.draw_text(title, island::ui::RectF{ctx.left, ctx.y, ctx.right, ctx.y + 24.0f},
                    ctx.theme.typography.body_size + 2.0f, ctx.theme.typography.title_weight,
                    ctx.colors.text);
    ctx.y += 24.0f;
    if (!description.empty()) {
        draw_small(ctx, ctx.left, ctx.y, ctx.right - ctx.left, description, ctx.colors.text_muted,
                   true);
        const float measured = ctx.r.measure_text(
            description, ctx.theme.typography.caption_size - 1.0f, ctx.theme.typography.weight);
        const float lines =
            std::max(1.0f, std::ceil(measured / std::max(80.0f, ctx.right - ctx.left)));
        ctx.y += lines * (ctx.theme.typography.caption_size + 4.0f);
    }
    ctx.y += 6.0f;
}

void SettingsWindow::draw_row_text(RenderCtx& ctx, float x, float row_top, float width,
                                   const std::wstring& label, const std::wstring& description) {
    ctx.r.draw_text(label, island::ui::RectF{x, row_top + 4.0f, x + width, row_top + 28.0f},
                    ctx.theme.typography.body_size, ctx.theme.typography.weight, ctx.colors.text);
    if (!description.empty()) {
        ctx.r.draw_text(description,
                        island::ui::RectF{x, row_top + 25.0f, x + width, row_top + 62.0f},
                        ctx.theme.typography.caption_size - 1.0f, ctx.theme.typography.weight,
                        ctx.colors.text_muted, island::ui::TextAlign::Left, L"", true);
    }
}

float SettingsWindow::draw_option_row(RenderCtx& ctx, const std::wstring& label,
                                      const std::wstring& description,
                                      const std::function<void(float)>& draw_control) {
    const float row_top = ctx.y;
    const float label_width = std::min(kLabelColumn, ctx.right - ctx.left);
    draw_row_text(ctx, ctx.left, row_top, label_width - 12.0f, label, description);
    if (draw_control) {
        draw_control(row_top);
    }
    ctx.y += description.empty() ? kRowHeight : kRowHeight + 18.0f;
    return row_top;
}

void SettingsWindow::render_title(RenderCtx& ctx) {
    const std::wstring title = L"Settings - " + to_wide(pane_);
    ctx.r.draw_text(title, island::ui::RectF{20.0f, 0.0f, width_ - 80.0f, kTitleHeight},
                    ctx.theme.typography.title_size + 2.0f, ctx.theme.typography.title_weight,
                    ctx.colors.text);
    const island::ui::RectF close{width_ - 44.0f, 8.0f, width_ - 12.0f, 40.0f};
    ctx.r.fill_squircle(close, ctx.theme.radius.control, ctx.theme.squircle_exponent,
                        with_alpha(ctx.colors.surface_raised, 0.6f));
    ctx.r.draw_symbol(L"\uE711", close, 12.0f, ctx.colors.text);
    Hit close_hit;
    close_hit.rect = close;
    close_hit.action = [this] {
        if (actions_.close_window) {
            actions_.close_window();
        }
    };
    hits_.push_back(std::move(close_hit));
}

void SettingsWindow::render_tabs(RenderCtx& ctx) {
    const auto& names = pane_names();
    const float font = ctx.theme.typography.body_size;
    const int weight = ctx.theme.typography.weight;
    std::vector<float> widths(names.size(), 0.0f);
    float total = 0.0f;
    for (std::size_t i = 0; i < names.size(); ++i) {
        widths[i] =
            std::max(64.0f, ctx.r.measure_text(to_wide(names[i]), font, weight) + kTabPad * 2.0f);
        total += widths[i] + (i + 1 < names.size() ? kTabGap : 0.0f);
    }
    const float area_left = kPreviewMargin;
    const float area_right = width_ - kPreviewMargin;
    const bool overflow = total > area_right - area_left;
    const float arrow_width = overflow ? 24.0f : 0.0f;
    const float view_left = area_left + (overflow ? arrow_width + 4.0f : 0.0f);
    const float view_right = area_right - (overflow ? arrow_width + 4.0f : 0.0f);
    tab_scroll_ = std::clamp(tab_scroll_, 0.0f, std::max(0.0f, total - (view_right - view_left)));

    if (overflow) {
        const island::ui::RectF left_button{area_left, kTabTop, area_left + arrow_width,
                                            kTabTop + kTabHeight};
        const island::ui::RectF right_button{area_right - arrow_width, kTabTop, area_right,
                                             kTabTop + kTabHeight};
        for (int direction = -1; direction <= 1; direction += 2) {
            const island::ui::RectF& button = direction < 0 ? left_button : right_button;
            const bool can = direction < 0 ? tab_scroll_ > 0.0f
                                           : tab_scroll_ < total - (view_right - view_left) - 0.5f;
            ctx.r.fill_squircle(button, ctx.theme.radius.control, ctx.theme.squircle_exponent,
                                with_alpha(ctx.colors.surface_raised, can ? 0.7f : 0.3f));
            ctx.r.draw_symbol(direction < 0 ? L"\uE76B" : L"\uE76C", button, 10.0f,
                              can ? ctx.colors.text : ctx.colors.text_muted);
            if (can) {
                Hit hit;
                hit.rect = button;
                hit.action = [this, direction] {
                    tab_scroll_ =
                        std::max(0.0f, tab_scroll_ + static_cast<float>(direction) * 120.0f);
                    if (actions_.request_redraw) {
                        actions_.request_redraw();
                    }
                };
                hits_.push_back(std::move(hit));
            }
        }
    }

    ctx.r.push_clip(island::ui::RectF{view_left - 2.0f, kTabTop - 2.0f, view_right + 2.0f,
                                      kTabTop + kTabHeight + 2.0f});
    float x = view_left - tab_scroll_;
    for (std::size_t i = 0; i < names.size(); ++i) {
        const island::ui::RectF rect{x, kTabTop, x + widths[i], kTabTop + kTabHeight};
        const bool active = names[i] == pane_;
        if (rect.right > view_left && rect.left < view_right) {
            ctx.r.fill_squircle(rect, ctx.theme.radius.control, ctx.theme.squircle_exponent,
                                active ? with_alpha(ctx.colors.accent, 0.90f)
                                       : with_alpha(ctx.colors.surface_raised, 0.50f));
            ctx.r.draw_text(to_wide(names[i]), rect, font,
                            active ? ctx.theme.typography.title_weight : weight,
                            active ? ctx.colors.on_tint : with_alpha(ctx.colors.text, 0.85f),
                            island::ui::TextAlign::Center);
            const std::string target = names[i];
            // Clip the tab hit to the visible strip so it never covers the scroll arrows.
            const float hit_left = std::max(rect.left, view_left);
            const float hit_right = std::min(rect.right, view_right);
            if (hit_right > hit_left) {
                Hit hit;
                hit.rect = island::ui::RectF{hit_left, rect.top, hit_right, rect.bottom};
                hit.action = [this, target] {
                    if (actions_.set_pane) {
                        actions_.set_pane(target);
                    } else {
                        set_pane(target);
                    }
                };
                hits_.push_back(std::move(hit));
            }
        }
        x += widths[i] + kTabGap;
    }
    ctx.r.pop_clip();
}

void SettingsWindow::render_preview(RenderCtx& ctx) {
    in_preview_ = true;
    preview_hits_.clear();
    hidden_hits_.clear();
    const island::ui::RectF tray = preview_tray_rect(width_);
    preview_rect_ = tray;
    preview_content_ = preview_content_rect(width_);
    // The Settings window is opaque, so the preview tray is a solid raised surface.
    ctx.r.fill_squircle(tray, ctx.theme.radius.card, ctx.theme.squircle_exponent,
                        ctx.colors.surface_raised);
    ctx.r.fill_squircle(island::ui::RectF{tray.left, tray.top, tray.right, tray.top + 1.0f}, 0.5f,
                        ctx.theme.squircle_exponent, ctx.colors.separator);
    if (ctx.data.draw_preview) {
        ctx.r.push_clip(preview_content_);
        ctx.data.draw_preview(ctx.r, preview_content_);
        ctx.r.pop_clip();
        // Selection frame and drop indicator.
        for (const PreviewItem& item : ctx.data.preview_items) {
            if (item.hidden) {
                continue;
            }
            const island::ui::RectF rect{
                preview_content_.left + item.rect.left, preview_content_.top + item.rect.top,
                preview_content_.left + item.rect.right, preview_content_.top + item.rect.bottom};
            preview_hits_.emplace_back(item.id, rect);
            if (item.selected) {
                draw_focus_frame(ctx.r, rect, ctx.theme, with_alpha(ctx.colors.accent, 0.95f));
            }
        }
        if (drop_indicator_x_ >= 0.0f) {
            const float x = preview_content_.left + drop_indicator_x_;
            ctx.r.fill_squircle(island::ui::RectF{x - 1.0f, preview_content_.top - 4.0f, x + 1.0f,
                                                  preview_content_.bottom + 4.0f},
                                1.0f, ctx.theme.squircle_exponent, ctx.colors.accent);
        }
    } else if (!ctx.data.preview_message.empty()) {
        ctx.r.draw_text(ctx.data.preview_message, preview_content_,
                        ctx.theme.typography.caption_size, ctx.theme.typography.weight,
                        ctx.colors.text_muted, island::ui::TextAlign::Center);
    }

    float row_y = tray.bottom + 4.0f;
    // Hidden elements: listed as chips; click or drag back into the strip restores them.
    if (!ctx.data.preview_hidden.empty()) {
        const float row_height = 28.0f;
        float x = tray.left + 8.0f;
        ctx.r.draw_text(L"Hidden", island::ui::RectF{x, row_y, x + 52.0f, row_y + row_height},
                        ctx.theme.typography.caption_size - 1.0f, ctx.theme.typography.title_weight,
                        ctx.colors.text_muted);
        x += 54.0f;
        for (const PreviewItem& item : ctx.data.preview_hidden) {
            const float chip_width =
                std::clamp(ctx.r.measure_text(item.title, ctx.theme.typography.caption_size - 1.0f,
                                              ctx.theme.typography.weight) +
                               22.0f,
                           48.0f, 150.0f);
            if (x + chip_width > tray.right - 8.0f) {
                break;
            }
            const island::ui::RectF chip{x, row_y, x + chip_width, row_y + row_height};
            ctx.r.fill_squircle(chip, chip.height() * 0.5f, ctx.theme.squircle_exponent,
                                with_alpha(ctx.colors.surface_raised, 0.72f));
            ctx.r.draw_text(item.title, chip, ctx.theme.typography.caption_size - 1.0f,
                            ctx.theme.typography.weight, ctx.colors.text,
                            island::ui::TextAlign::Center);
            hidden_hits_.emplace_back(item.id, chip);
            x += chip_width + 6.0f;
        }
        row_y += row_height + 2.0f;
    }

    // Options for the selected element (selected by a click in the preview or the list).
    if (!ctx.data.selected_slot.empty()) {
        const PreviewItem* selected = nullptr;
        for (const PreviewItem& item : ctx.data.preview_items) {
            if (item.id == ctx.data.selected_slot) {
                selected = &item;
                break;
            }
        }
        if (selected == nullptr) {
            for (const PreviewItem& item : ctx.data.preview_hidden) {
                if (item.id == ctx.data.selected_slot) {
                    selected = &item;
                    break;
                }
            }
        }
        if (selected != nullptr) {
            const float row_height = 30.0f;
            float x = tray.left + 8.0f;
            const std::wstring label = L"Selected: " + selected->title;
            ctx.r.draw_text(label, island::ui::RectF{x, row_y, x + 190.0f, row_y + row_height},
                            ctx.theme.typography.caption_size, ctx.theme.typography.title_weight,
                            ctx.colors.text);
            x += 196.0f;
            const std::string id = selected->id;
            const bool hidden = selected->hidden;
            float bx = x;
            if (!selected->separator) {
                draw_small_button(ctx, bx, row_y + 2.0f, 78.0f, 26.0f, L"Icon only",
                                  selected->icon_only, true,
                                  [this, id, icon = selected->icon_only] {
                                      if (actions_.set_slot_icon_only) {
                                          actions_.set_slot_icon_only(id, !icon);
                                      }
                                  });
                bx += 84.0f;
                draw_small_button(ctx, bx, row_y + 2.0f, 62.0f, 26.0f, hidden ? L"Show" : L"Hide",
                                  false, true, [this, id, hidden] {
                                      if (actions_.set_slot_hidden) {
                                          actions_.set_slot_hidden(id, !hidden);
                                      }
                                  });
                bx += 68.0f;
            } else {
                draw_small_button(ctx, bx, row_y + 2.0f, 70.0f, 26.0f, L"Remove", false, true,
                                  [this, id] {
                                      if (actions_.remove_slot) {
                                          actions_.remove_slot(id);
                                      }
                                  });
                bx += 76.0f;
            }
            draw_small_button(ctx, bx, row_y + 2.0f, 30.0f, 26.0f, L"\u2039", false, true,
                              [this, id] {
                                  if (actions_.set_slot_order_step) {
                                      actions_.set_slot_order_step(id, -1);
                                  }
                              });
            bx += 34.0f;
            draw_small_button(ctx, bx, row_y + 2.0f, 30.0f, 26.0f, L"\u203A", false, true,
                              [this, id] {
                                  if (actions_.set_slot_order_step) {
                                      actions_.set_slot_order_step(id, 1);
                                  }
                              });
            row_y += row_height + 4.0f;
        }
    }
    in_preview_ = false;
    content_top_ = std::max(tray.bottom, row_y) + 10.0f;
}

void SettingsWindow::render_components(RenderCtx& ctx) {
    draw_section(ctx, L"Components",
                 L"Built-in components are part of the app. Changes apply at once to the bar, "
                 L"island and pill.");
    for (const ComponentView& component : ctx.data.components) {
        const std::string id = component.id;
        const bool enabled = component.enabled;
        float right = ctx.right - 170.0f;
        // Option cycle buttons (for example Format: 24h). Drawn right to left of the toggle.
        std::vector<ComponentOptionView> shown;
        for (auto it = component.options.rbegin(); it != component.options.rend(); ++it) {
            if (!it->choices.empty()) {
                shown.push_back(*it);
            }
        }
        draw_option_row(
            ctx, to_wide(component.title), L"Show on the bar, island and pill.",
            [&](float row_top) {
                float rx = right;
                for (const ComponentOptionView& option : shown) {
                    std::size_t index = 0;
                    for (std::size_t i = 0; i < option.choices.size(); ++i) {
                        if (option.choices[i] == option.value) {
                            index = i;
                            break;
                        }
                    }
                    const std::wstring display_value =
                        option.key == "units" ? (option.value == "f" ? L"\u00B0F" : L"\u00B0C")
                                              : to_wide(option.value);
                    const std::wstring label = to_wide(option.label) + L": " + display_value;
                    const float width = std::clamp(
                        ctx.r.measure_text(label, ctx.theme.typography.caption_size - 1.0f,
                                           ctx.theme.typography.title_weight) +
                            20.0f,
                        76.0f, 210.0f);
                    rx -= width;
                    const ComponentOptionView opt = option;
                    const std::string next = opt.choices[(index + 1) % opt.choices.size()];
                    draw_small_button(ctx, rx, row_top + 9.0f, width, 26.0f, label, false, true,
                                      [this, opt, next] {
                                          if (actions_.set_component_option) {
                                              actions_.set_component_option(opt.component, opt.key,
                                                                            next);
                                          }
                                      });
                    rx -= 6.0f;
                }
            });
        draw_toggle(ctx, ctx.right - 82.0f, ctx.y - (kRowHeight + 18.0f) + 11.0f, enabled,
                    [this, id, enabled] {
                        if (actions_.set_component_enabled) {
                            actions_.set_component_enabled(id, !enabled);
                        }
                    });
    }
    ctx.y += 4.0f;
    draw_small(ctx, ctx.left, ctx.y, ctx.right - ctx.left,
               L"Notifications: replacement is not set up yet (arrives with M6).",
               ctx.colors.text_muted);
    ctx.y += 34.0f;
}

void SettingsWindow::render_menu_bar(RenderCtx& ctx) {
    const SettingsData& data = ctx.data;
    draw_section(
        ctx, L"Row",
        data.bar_mode
            ? L"Bar options apply to Bar mode only. Island and pill keep their row centred."
            : L"Bar thickness, padding and row alignment apply in Bar mode. Switch to Bar "
              L"in Appearance to change them.");

    if (data.bar_mode) {
        int align = data.row_align == "center" ? 1 : (data.row_align == "right" ? 2 : 0);
        draw_option_row(ctx, L"Row alignment", L"Where the element row sits inside the bar.",
                        [&](float row_top) {
                            draw_segmented(ctx, ctx.left + kLabelColumn, row_top + 6.0f, 300.0f,
                                           {L"Left", L"Center", L"Right"}, align,
                                           [this](int index) {
                                               if (!actions_.set_row_align) {
                                                   return;
                                               }
                                               actions_.set_row_align(index == 0   ? "left"
                                                                      : index == 1 ? "center"
                                                                                   : "right");
                                           });
                        });

        const float max_height = island::core::kMaxBarHeight - island::core::kMinBarHeight;
        draw_option_row(
            ctx, L"Bar thickness", L"Height of the bar at 100 %, scaled by DPI.",
            [&](float row_top) {
                const float slider_x = ctx.left + kLabelColumn;
                const float value = std::clamp(
                    (data.bar_height - island::core::kMinBarHeight) / max_height, 0.0f, 1.0f);
                ctx.r.draw_text(
                    px_label(data.bar_height),
                    island::ui::RectF{slider_x, row_top + 2.0f, slider_x + 340.0f, row_top + 22.0f},
                    ctx.theme.typography.caption_size, ctx.theme.typography.title_weight,
                    ctx.colors.text);
                draw_slider(ctx, slider_x, row_top + 32.0f, 260.0f, "barHeight", value, true);
            });

        const float max_padding = island::core::kMaxBarPadding;
        draw_option_row(
            ctx, L"Top and bottom padding", L"Space inside the bar above and below items.",
            [&](float row_top) {
                const float slider_x = ctx.left + kLabelColumn;
                const float value = std::clamp(data.bar_padding / max_padding, 0.0f, 1.0f);
                ctx.r.draw_text(
                    px_label(data.bar_padding),
                    island::ui::RectF{slider_x, row_top + 2.0f, slider_x + 340.0f, row_top + 22.0f},
                    ctx.theme.typography.caption_size, ctx.theme.typography.title_weight,
                    ctx.colors.text);
                draw_slider(ctx, slider_x, row_top + 32.0f, 260.0f, "barPadding", value, true);
            });
    }

    draw_section(
        ctx, L"Spacing and size",
        L"Harmonic steps at 100 %: spacing 4, 8, 12 or 16; icon and text sizes scale with DPI.");

    const std::vector<float> gaps = {4.0f, 8.0f, 12.0f, 16.0f};
    int gap_index = 0;
    for (int i = 0; i < static_cast<int>(gaps.size()); ++i) {
        if (std::fabs(gaps[static_cast<std::size_t>(i)] - data.row_gap) <
            std::fabs(gaps[static_cast<std::size_t>(gap_index)] - data.row_gap)) {
            gap_index = i;
        }
    }
    draw_option_row(ctx, L"Element spacing", L"Gap between neighbouring elements in the row.",
                    [&](float row_top) {
                        draw_segmented(ctx, ctx.left + kLabelColumn, row_top + 6.0f, 340.0f,
                                       {L"4 px", L"8 px", L"12 px", L"16 px"}, gap_index,
                                       [this, gaps](int index) {
                                           if (actions_.set_layout_option) {
                                               actions_.set_layout_option(
                                                   "rowGap", gaps[static_cast<std::size_t>(index)]);
                                           }
                                       });
                    });

    const std::vector<std::pair<std::wstring, float>> icons = {
        {L"12 px", 12.0f}, {L"16 px", 16.0f}, {L"20 px", 20.0f}};
    int icon_index = 1;
    for (std::size_t i = 0; i < icons.size(); ++i) {
        if (std::fabs(icons[i].second - data.icon_size) <
            std::fabs(icons[static_cast<std::size_t>(icon_index)].second - data.icon_size)) {
            icon_index = static_cast<int>(i);
        }
    }
    draw_option_row(ctx, L"Icon size", L"Glyph size inside compact elements.", [&](float row_top) {
        std::vector<std::wstring> labels;
        for (const auto& entry : icons) {
            labels.push_back(entry.first);
        }
        draw_segmented(ctx, ctx.left + kLabelColumn, row_top + 6.0f, 260.0f, labels, icon_index,
                       [this, icons](int index) {
                           if (actions_.set_layout_option) {
                               actions_.set_layout_option(
                                   "iconSize", icons[static_cast<std::size_t>(index)].second);
                           }
                       });
    });

    const float effective_text = data.text_size > 0.0f ? data.text_size : 12.0f;
    const std::vector<float> text_sizes = {11.0f, 12.0f, 13.0f, 14.0f};
    int text_index = 1;
    for (std::size_t i = 0; i < text_sizes.size(); ++i) {
        if (std::fabs(text_sizes[i] - effective_text) <
            std::fabs(text_sizes[static_cast<std::size_t>(text_index)] - effective_text)) {
            text_index = static_cast<int>(i);
        }
    }
    draw_option_row(ctx, L"Text size", L"Label size inside compact elements.", [&](float row_top) {
        draw_segmented(ctx, ctx.left + kLabelColumn, row_top + 6.0f, 340.0f,
                       {L"11 px", L"12 px", L"13 px", L"14 px"}, text_index,
                       [this, text_sizes](int index) {
                           if (actions_.set_layout_option) {
                               actions_.set_layout_option(
                                   "textSize", text_sizes[static_cast<std::size_t>(index)]);
                           }
                       });
    });

    draw_section(ctx, L"Elements",
                 L"Show or hide elements, switch them to icon only, resize them or change their "
                 L"order. Hidden elements stay listed here.");
    for (const MenuSlotView& slot : data.menu_slots) {
        const float row_top = ctx.y;
        const bool selected = slot.id == data.selected_slot;
        const island::ui::RectF row_rect{ctx.left - 6.0f, row_top - 2.0f, ctx.right,
                                         row_top + 46.0f};
        if (selected) {
            ctx.r.fill_squircle(row_rect, ctx.theme.radius.control, ctx.theme.squircle_exponent,
                                with_alpha(ctx.colors.accent, 0.14f));
            ctx.r.fill_squircle(island::ui::RectF{row_rect.left, row_rect.top + 8.0f,
                                                  row_rect.left + 3.0f, row_rect.bottom - 8.0f},
                                1.5f, ctx.theme.squircle_exponent, ctx.colors.accent);
        }
        std::wstring description;
        if (slot.separator) {
            description = L"Spacer";
        } else if (slot.hidden) {
            description = L"Hidden";
        } else if (slot.icon_only) {
            description = L"Icon only";
        } else {
            description = L"Icon and label";
        }
        if (!slot.separator && !slot.enabled) {
            description += L"  \u00B7  component off";
        }
        draw_row_text(ctx, ctx.left, row_top, ctx.right - ctx.left - 300.0f, slot.title,
                      description);
        {
            Hit hit;
            hit.rect = island::ui::RectF{ctx.left, row_top, ctx.right - 290.0f, row_top + 44.0f};
            const std::string id = slot.id;
            hit.action = [this, id] {
                if (actions_.select_slot) {
                    actions_.select_slot(id);
                }
            };
            if (hit.rect.bottom >= content_top_ && hit.rect.top <= content_bottom_) {
                hits_.push_back(std::move(hit));
            }
        }
        float rx = ctx.right;
        const std::string id = slot.id;
        draw_small_button(ctx, rx - 26.0f, row_top + 10.0f, 26.0f, 24.0f, L"\u2193", false, true,
                          [this, id] {
                              if (actions_.set_slot_order_step) {
                                  actions_.set_slot_order_step(id, 1);
                              }
                          });
        draw_small_button(ctx, rx - 56.0f, row_top + 10.0f, 26.0f, 24.0f, L"\u2191", false, true,
                          [this, id] {
                              if (actions_.set_slot_order_step) {
                                  actions_.set_slot_order_step(id, -1);
                              }
                          });
        rx -= 66.0f;
        if (slot.separator) {
            draw_small_button(ctx, rx - 64.0f, row_top + 10.0f, 64.0f, 24.0f, L"Remove", false,
                              true, [this, id] {
                                  if (actions_.remove_slot) {
                                      actions_.remove_slot(id);
                                  }
                              });
            rx -= 72.0f;
        } else {
            draw_small_button(ctx, rx - 62.0f, row_top + 10.0f, 62.0f, 24.0f,
                              slot.hidden ? L"Show" : L"Hide", slot.hidden, true,
                              [this, id, hidden = slot.hidden] {
                                  if (actions_.set_slot_hidden) {
                                      actions_.set_slot_hidden(id, !hidden);
                                  }
                              });
            rx -= 70.0f;
            draw_small_button(ctx, rx - 78.0f, row_top + 10.0f, 78.0f, 24.0f, L"Icon only",
                              slot.icon_only, true, [this, id, icon = slot.icon_only] {
                                  if (actions_.set_slot_icon_only) {
                                      actions_.set_slot_icon_only(id, !icon);
                                  }
                              });
            rx -= 86.0f;
            int step = 0;
            for (int i = 0; i < static_cast<int>(std::size(kWidthSteps)); ++i) {
                if (slot.min_width >= kWidthSteps[i] - 0.5f) {
                    step = i;
                }
            }
            draw_small_button(
                ctx, rx - 26.0f, row_top + 10.0f, 26.0f, 24.0f, L"+", false,
                step < static_cast<int>(std::size(kWidthSteps)) - 1, [this, id, step] {
                    if (actions_.set_slot_min_width) {
                        actions_.set_slot_min_width(
                            id, kWidthSteps[std::min(
                                    step + 1, static_cast<int>(std::size(kWidthSteps)) - 1)]);
                    }
                });
            const std::wstring width_label =
                slot.min_width <= 0.5f ? L"Auto" : px_label(slot.min_width);
            ctx.r.draw_text(
                width_label,
                island::ui::RectF{rx - 68.0f, row_top + 10.0f, rx - 30.0f, row_top + 34.0f},
                ctx.theme.typography.caption_size - 1.0f, ctx.theme.typography.weight,
                ctx.colors.text_muted, island::ui::TextAlign::Center);
            draw_small_button(ctx, rx - 98.0f, row_top + 10.0f, 26.0f, 24.0f, L"\u2212", false,
                              step > 0, [this, id, step] {
                                  if (actions_.set_slot_min_width) {
                                      actions_.set_slot_min_width(
                                          id, kWidthSteps[std::max(0, step - 1)]);
                                  }
                              });
        }
        ctx.y += 50.0f;
    }

    ctx.y += 4.0f;
    const std::string after = data.selected_slot;
    draw_button(ctx, ctx.left, ctx.y, 128.0f, L"Add separator", false, [this, after] {
        if (actions_.add_separator_after) {
            actions_.add_separator_after(after);
        }
    });
    draw_button(ctx, ctx.left + 136.0f, ctx.y, 132.0f, L"Reset to defaults", false, [this] {
        if (actions_.reset_layout) {
            actions_.reset_layout();
        }
    });
    ctx.y += 38.0f;
    draw_small(ctx, ctx.left, ctx.y, ctx.right - ctx.left,
               L"Drag elements in the preview strip to reorder them or pull them out of the strip "
               L"to hide them. In a left-aligned bar, drag an element to the right half to move "
               L"it to the right side. Use the list buttons for size, order and visibility.",
               ctx.colors.text_muted, true);
    ctx.y += 46.0f;
}

void SettingsWindow::render_accounts(RenderCtx& ctx) {
    draw_section(ctx, L"Accounts", L"Accounts arrive with M7.");
    draw_small(ctx, ctx.left, ctx.y, ctx.right - ctx.left,
               L"No accounts are connected yet. This pane will hold account setup and sign-in "
               L"options in a later milestone.",
               ctx.colors.text_muted, true);
    ctx.y += 52.0f;
}

void SettingsWindow::render_shortcuts(RenderCtx& ctx) {
    draw_section(ctx, L"Triggers",
                 L"Click a field, type a key or combo (for example Win, "
                 L"Ctrl+Space or Ctrl+Alt+C), then press Enter. Esc cancels.");
    draw_option_row(ctx, L"Launcher trigger", L"Opens the App Launcher.", [&](float row_top) {
        draw_text_field(ctx, ctx.left + kLabelColumn, row_top + 5.0f, 280.0f,
                        EditField::LauncherTrigger, L"Win",
                        to_wide(ctx.data.settings.launcher_trigger));
    });
    draw_option_row(ctx, L"Control Panel flyout", L"Opens or closes the Control Panel flyout.",
                    [&](float row_top) {
                        draw_text_field(ctx, ctx.left + kLabelColumn, row_top + 5.0f, 280.0f,
                                        EditField::FlyoutTrigger, L"Ctrl+Alt+C",
                                        to_wide(ctx.data.settings.flyout_trigger));
                    });
}

void SettingsWindow::render_appearance(RenderCtx& ctx) {
    const island::core::Settings& settings = ctx.data.settings;

    draw_section(ctx, L"Glass",
                 L"One glass setting for the top surface and the Control Panel "
                 L"flyout. This window stays opaque; its preview shows the chosen glass.");
    int glass_index = 0;
    if (settings.glass_mode == island::core::GlassMode::Blur) {
        glass_index = 1;
    } else if (settings.glass_mode == island::core::GlassMode::Liquid) {
        glass_index = 2;
    }
    draw_option_row(ctx, L"Glass mode",
                    L"Off is a solid surface. Blur frosts the backdrop. "
                    L"Liquid adds the bent rim; the bar uses plain blur in this mode.",
                    [&](float row_top) {
                        draw_segmented(ctx, ctx.left + kLabelColumn, row_top + 6.0f, 300.0f,
                                       {L"Off", L"Blur", L"Liquid"}, glass_index,
                                       [this](int index) {
                                           if (!actions_.set_glass_mode) {
                                               return;
                                           }
                                           actions_.set_glass_mode(
                                               index == 0   ? island::core::GlassMode::Off
                                               : index == 1 ? island::core::GlassMode::Blur
                                                            : island::core::GlassMode::Liquid);
                                       });
                    });

    float strength =
        settings.glass_strength >= 0.0f ? settings.glass_strength : ctx.theme.glass.strength;
    strength = std::clamp(strength, 0.0f, 1.0f);
    draw_option_row(
        ctx, L"Glass strength", L"Overrides the theme glass value.", [&](float row_top) {
            const float slider_x = ctx.left + kLabelColumn;
            draw_slider(ctx, slider_x, row_top + 20.0f, 260.0f, "glassStrength", strength, true);
            ctx.r.draw_text(percent_label(strength),
                            island::ui::RectF{slider_x + 276.0f, row_top + 8.0f, slider_x + 330.0f,
                                              row_top + 34.0f},
                            ctx.theme.typography.caption_size, ctx.theme.typography.title_weight,
                            ctx.colors.text_muted);
        });

    draw_section(ctx, L"Theme",
                 L"Theme files are JSON tokens; the theme list includes your "
                 L"edits from the themes folder.");
    const std::vector<std::string>& themes = ctx.data.themes;
    std::size_t theme_index = 0;
    for (std::size_t i = 0; i < themes.size(); ++i) {
        if (themes[i] == settings.theme) {
            theme_index = i;
            break;
        }
    }
    draw_option_row(ctx, L"Theme", L"", [&](float row_top) {
        const float x = ctx.left + kLabelColumn;
        draw_button(ctx, x, row_top + 8.0f, 32.0f, L"<", false, [this] {
            if (actions_.set_theme) {
                actions_.set_theme("__prev__");
            }
        });
        ctx.r.draw_text(to_wide(themes.empty() ? settings.theme : themes[theme_index]),
                        island::ui::RectF{x + 36.0f, row_top + 4.0f, x + 240.0f, row_top + 38.0f},
                        ctx.theme.typography.body_size, ctx.theme.typography.title_weight,
                        ctx.colors.text, island::ui::TextAlign::Center);
        draw_button(ctx, x + 244.0f, row_top + 8.0f, 32.0f, L">", false, [this] {
            if (actions_.set_theme) {
                actions_.set_theme("__next__");
            }
        });
        // Colour swatches from the active theme (accent, text, surface, raised surface).
        const island::core::Color swatches[] = {ctx.colors.accent, ctx.colors.text,
                                                ctx.colors.surface, ctx.colors.surface_raised};
        for (int i = 0; i < 4; ++i) {
            const float cx = x + 300.0f + static_cast<float>(i) * 22.0f;
            const island::ui::RectF swatch{cx, row_top + 14.0f, cx + 16.0f, row_top + 30.0f};
            ctx.r.fill_squircle(island::ui::RectF{swatch.left - 1.5f, swatch.top - 1.5f,
                                                  swatch.right + 1.5f, swatch.bottom + 1.5f},
                                5.0f, ctx.theme.squircle_exponent,
                                with_alpha(ctx.colors.separator, 0.8f));
            ctx.r.fill_squircle(swatch, 4.0f, ctx.theme.squircle_exponent, swatches[i]);
        }
    });

    draw_section(ctx, L"Window",
                 L"Mode picks the top surface. Island and pill show the same "
                 L"one-line row; Pill floats over windows.");
    int mode_index = settings.mode == island::core::AppMode::Island
                         ? 0
                         : (settings.mode == island::core::AppMode::Pill ? 1 : 2);
    draw_option_row(ctx, L"Mode", L"", [&](float row_top) {
        draw_segmented(ctx, ctx.left + kLabelColumn, row_top + 6.0f, 300.0f,
                       {L"Island", L"Pill", L"Bar"}, mode_index, [this](int index) {
                           if (!actions_.set_mode) {
                               return;
                           }
                           actions_.set_mode(index == 0   ? island::core::AppMode::Island
                                             : index == 1 ? island::core::AppMode::Pill
                                                          : island::core::AppMode::Bar);
                       });
    });
    int bar_index =
        settings.bar_notification_position == island::core::BarNotificationPosition::Center
            ? 0
            : (settings.bar_notification_position == island::core::BarNotificationPosition::Left
                   ? 1
                   : 2);
    draw_option_row(ctx, L"Notifications below bar", L"Bar mode only.", [&](float row_top) {
        draw_segmented(ctx, ctx.left + kLabelColumn, row_top + 6.0f, 300.0f,
                       {L"Center", L"Left", L"Right"}, bar_index, [this](int index) {
                           if (!actions_.set_bar_position) {
                               return;
                           }
                           actions_.set_bar_position(
                               index == 0   ? island::core::BarNotificationPosition::Center
                               : index == 1 ? island::core::BarNotificationPosition::Left
                                            : island::core::BarNotificationPosition::Right);
                       });
    });

    draw_section(ctx, L"Light and dark",
                 L"The Dark Mode tile in the Control Panel flyout "
                 L"follows this setting. Auto follows Windows.");
    int variant_index =
        settings.theme_variant == "light" ? 1 : (settings.theme_variant == "dark" ? 2 : 0);
    draw_option_row(ctx, L"Appearance", L"", [&](float row_top) {
        draw_segmented(
            ctx, ctx.left + kLabelColumn, row_top + 6.0f, 300.0f, {L"Auto", L"Light", L"Dark"},
            variant_index, [this](int index) {
                if (!actions_.set_theme_variant) {
                    return;
                }
                actions_.set_theme_variant(index == 0 ? "auto" : index == 1 ? "light" : "dark");
            });
    });

    draw_section(ctx, L"Profiles",
                 L"Profiles hold settings, layouts and themes. Export writes "
                 L"settings, layouts, themes and the active profile; secrets "
                 L"and accounts are never exported.");
    if (profile_selected_.empty() || std::find(ctx.data.profiles.begin(), ctx.data.profiles.end(),
                                               profile_selected_) == ctx.data.profiles.end()) {
        profile_selected_ = settings.active_profile;
    }
    float pill_x = ctx.left + kLabelColumn;
    float pill_y = ctx.y;
    const float pill_right = ctx.right - 4.0f;
    for (const std::string& profile : ctx.data.profiles) {
        const std::wstring label = to_wide(profile);
        const float width = std::clamp(ctx.r.measure_text(label, ctx.theme.typography.caption_size,
                                                          ctx.theme.typography.weight) +
                                           24.0f,
                                       56.0f, 180.0f);
        if (pill_x + width > pill_right) {
            pill_x = ctx.left + kLabelColumn;
            pill_y += 34.0f;
        }
        const island::ui::RectF rect{pill_x, pill_y, pill_x + width, pill_y + 28.0f};
        const bool active = profile == settings.active_profile;
        ctx.r.fill_squircle(rect, ctx.theme.radius.control, ctx.theme.squircle_exponent,
                            active ? with_alpha(ctx.colors.accent, 0.9f)
                                   : with_alpha(ctx.colors.surface_raised, 0.8f));
        ctx.r.draw_text(label, rect, ctx.theme.typography.caption_size, ctx.theme.typography.weight,
                        active ? ctx.colors.on_tint : ctx.colors.text,
                        island::ui::TextAlign::Center);
        add_hit(rect, [this, profile] {
            profile_selected_ = profile;
            if (actions_.profile_switch) {
                actions_.profile_switch(profile);
            }
        });
        pill_x += width + 6.0f;
    }
    ctx.y = pill_y + 38.0f;
    float bx = ctx.left + kLabelColumn;
    draw_button(ctx, bx, ctx.y, 64.0f, L"New", false, [this] {
        editing_ = EditField::ProfileNew;
        edit_buffer_.clear();
        edit_target_.clear();
    });
    bx += 72.0f;
    draw_button(ctx, bx, ctx.y, 76.0f, L"Duplicate", false,
                [this, active = settings.active_profile] {
                    if (actions_.profile_duplicate) {
                        actions_.profile_duplicate(active);
                    }
                });
    bx += 84.0f;
    draw_button(ctx, bx, ctx.y, 68.0f, L"Rename", false, [this, active = settings.active_profile] {
        editing_ = EditField::ProfileRename;
        edit_buffer_ = to_wide(active);
        edit_target_ = to_wide(active);
    });
    bx += 76.0f;
    draw_button(ctx, bx, ctx.y, 68.0f, L"Delete", false, [this, selected = profile_selected_] {
        if (actions_.profile_delete) {
            actions_.profile_delete(selected);
        }
    });
    bx += 76.0f;
    draw_button(ctx, bx, ctx.y, 68.0f, L"Export", false, [this] {
        if (actions_.export_profile) {
            actions_.export_profile();
        }
    });
    bx += 76.0f;
    draw_button(ctx, bx, ctx.y, 68.0f, L"Import", false, [this] {
        if (actions_.import_profile) {
            actions_.import_profile();
        }
    });
    ctx.y += 38.0f;
    if (!ctx.data.profile_message.empty()) {
        draw_small(ctx, ctx.left + kLabelColumn, ctx.y - 4.0f, ctx.right - ctx.left - kLabelColumn,
                   ctx.data.profile_message, ctx.colors.danger, true);
        ctx.y += 24.0f;
    }
    if (editing_ == EditField::ProfileNew || editing_ == EditField::ProfileRename) {
        const bool rename = editing_ == EditField::ProfileRename;
        draw_text_field(ctx, ctx.left + kLabelColumn, ctx.y, 280.0f, editing_,
                        rename ? L"New name for the active profile" : L"Name for the new profile",
                        edit_buffer_);
        draw_small(ctx, ctx.left + kLabelColumn + 292.0f, ctx.y + 6.0f,
                   ctx.right - ctx.left - kLabelColumn - 292.0f, L"Enter confirms, Esc cancels.",
                   ctx.colors.text_muted);
        ctx.y += 40.0f;
    }
    draw_small(ctx, ctx.left, ctx.y, ctx.right - ctx.left,
               L"Primary monitor and per-monitor placement arrive with M5.", ctx.colors.text_muted,
               true);
    ctx.y += 32.0f;
}

void SettingsWindow::render_extensions(RenderCtx& ctx) {
    draw_section(ctx, L"Extensions",
                 L"Extensions are installed add-ons. Built-in components do "
                 L"not need an extension.");
    draw_button(ctx, ctx.left, ctx.y, 150.0f, L"Install extension", true, [this] {
        if (actions_.extension_install) {
            actions_.extension_install();
        }
    });
    ctx.y += 36.0f;
    if (!ctx.data.extension_message.empty()) {
        draw_small(ctx, ctx.left, ctx.y, ctx.right - ctx.left, ctx.data.extension_message,
                   ctx.colors.text_muted, true);
        ctx.y += 26.0f;
    }
    if (ctx.data.extensions.empty()) {
        draw_small(ctx, ctx.left, ctx.y + 6.0f, ctx.right - ctx.left,
                   L"No extensions installed. Install from a folder or zip with a manifest.json "
                   L"at its root, for example the samples in Sdk\\lua and Sdk\\cpp.",
                   ctx.colors.text_muted, true);
        ctx.y += 60.0f;
        return;
    }
    for (const ExtensionView& ext : ctx.data.extensions) {
        const float card_top = ctx.y;
        float card_height = 74.0f;
        const bool has_error = !ext.error.empty();
        if (has_error) {
            card_height += 24.0f;
        }
        if (!ext.permissions.empty()) {
            card_height += 30.0f;
        }
        if (card_top + card_height >= content_top_ && card_top <= content_bottom_) {
            ctx.r.fill_squircle(
                island::ui::RectF{ctx.left, card_top, ctx.right, card_top + card_height},
                ctx.theme.radius.card, ctx.theme.squircle_exponent,
                with_alpha(ctx.colors.surface_raised, 0.5f));
        }
        ctx.r.draw_text(to_wide(ext.name.empty() ? ext.id : ext.name),
                        island::ui::RectF{ctx.left + 12.0f, card_top + 4.0f, ctx.right - 180.0f,
                                          card_top + 28.0f},
                        ctx.theme.typography.body_size, ctx.theme.typography.title_weight,
                        ctx.colors.text);
        const std::wstring meta = L"v" + to_wide(ext.version) + L"  " +
                                  to_wide(extension_type_label(ext.type)) +
                                  (ext.author.empty() ? L"" : L"  " + to_wide(ext.author));
        ctx.r.draw_text(meta,
                        island::ui::RectF{ctx.left + 12.0f, card_top + 24.0f, ctx.right - 12.0f,
                                          card_top + 44.0f},
                        ctx.theme.typography.caption_size - 1.0f, ctx.theme.typography.weight,
                        ctx.colors.text_muted);
        if (!ext.description.empty()) {
            ctx.r.draw_text(to_wide(ext.description),
                            island::ui::RectF{ctx.left + 12.0f, card_top + 42.0f,
                                              ctx.right - 220.0f, card_top + 62.0f},
                            ctx.theme.typography.caption_size - 1.0f, ctx.theme.typography.weight,
                            ctx.colors.text_muted);
        }
        float y = card_top + 62.0f;
        if (!ext.permissions.empty()) {
            float chip_x = ctx.left + 12.0f;
            for (const auto& [name, granted] : ext.permissions) {
                const float width =
                    ctx.r.measure_text(to_wide(name), ctx.theme.typography.caption_size - 1.0f,
                                       ctx.theme.typography.weight) +
                    20.0f;
                const island::ui::RectF chip{chip_x, y, chip_x + width, y + 22.0f};
                ctx.r.fill_squircle(chip, ctx.theme.radius.badge, ctx.theme.squircle_exponent,
                                    granted ? with_alpha(ctx.colors.accent, 0.75f)
                                            : with_alpha(ctx.colors.separator, 0.7f));
                ctx.r.draw_text(to_wide(name), chip, ctx.theme.typography.caption_size - 1.0f,
                                ctx.theme.typography.weight,
                                granted ? ctx.colors.on_tint : ctx.colors.text_muted,
                                island::ui::TextAlign::Center);
                const std::string id = ext.id;
                const std::string permission = name;
                const bool next = !granted;
                if (chip.bottom >= content_top_ && chip.top <= content_bottom_) {
                    Hit hit;
                    hit.rect = chip;
                    hit.action = [this, id, permission, next] {
                        if (actions_.extension_permission) {
                            actions_.extension_permission(id, permission, next);
                        }
                    };
                    hits_.push_back(std::move(hit));
                }
                chip_x += width + 6.0f;
            }
            y += 28.0f;
        }
        if (has_error) {
            ctx.r.draw_text(to_wide(ext.error),
                            island::ui::RectF{ctx.left + 12.0f, y, ctx.right - 12.0f, y + 22.0f},
                            ctx.theme.typography.caption_size - 1.0f, ctx.theme.typography.weight,
                            ctx.colors.danger);
        }
        const std::string id = ext.id;
        const bool enabled = ext.enabled;
        draw_button(ctx, ctx.right - 168.0f, card_top + 8.0f, 80.0f,
                    enabled ? L"Disable" : L"Enable", !enabled, [this, id, enabled] {
                        if (actions_.extension_enable) {
                            actions_.extension_enable(id, !enabled);
                        }
                    });
        draw_button(ctx, ctx.right - 82.0f, card_top + 8.0f, 72.0f, L"Remove", false, [this, id] {
            if (actions_.extension_remove) {
                actions_.extension_remove(id);
            }
        });
        ctx.y = card_top + card_height + 8.0f;
    }
}

void SettingsWindow::render_updates(RenderCtx& ctx) {
    draw_section(ctx, L"Updates",
                 L"Checks run only when you click the button. Nothing installs "
                 L"without your click.");
    draw_row_text(ctx, ctx.left, ctx.y, 280.0f, L"Current version", L"");
    ctx.r.draw_text(
        ctx.data.version,
        island::ui::RectF{ctx.left + kLabelColumn, ctx.y + 2.0f, ctx.right, ctx.y + 32.0f},
        ctx.theme.typography.body_size, ctx.theme.typography.weight, ctx.colors.text);
    ctx.y += kRowHeight;

    const UpdateView& update = ctx.data.update;
    const bool checking = update.status == UpdateView::Status::Checking;
    draw_button(ctx, ctx.left + kLabelColumn, ctx.y, 150.0f,
                checking ? L"Checking..." : L"Check for updates", false, [this, checking] {
                    if (!checking && actions_.update_check) {
                        actions_.update_check();
                    }
                });
    ctx.y += 36.0f;
    if (!update.message.empty()) {
        draw_small(ctx, ctx.left, ctx.y, ctx.right - ctx.left, update.message,
                   update.status == UpdateView::Status::Error ? ctx.colors.danger
                                                              : ctx.colors.text_muted,
                   true);
        ctx.y += 26.0f;
    }
    if (!update.has_release) {
        return;
    }
    ctx.r.fill_squircle(island::ui::RectF{ctx.left, ctx.y, ctx.right, ctx.y + 1.0f}, 0.5f,
                        ctx.theme.squircle_exponent, with_alpha(ctx.colors.separator, 0.7f));
    ctx.y += 10.0f;
    const std::wstring heading = L"Latest release: v" + update.version +
                                 (update.date.empty() ? L"" : L"  (" + update.date + L")");
    ctx.r.draw_text(heading, island::ui::RectF{ctx.left, ctx.y, ctx.right, ctx.y + 26.0f},
                    ctx.theme.typography.body_size, ctx.theme.typography.title_weight,
                    ctx.colors.text);
    ctx.y += 30.0f;

    const float notes_width = ctx.right - ctx.left;
    for (const island::widgets::MarkdownBlock& block : update.notes) {
        float size = ctx.theme.typography.body_size;
        int weight = ctx.theme.typography.weight;
        std::wstring text = block.text;
        bool code = false;
        switch (block.kind) {
        case island::widgets::MarkdownBlock::Kind::Heading:
            size = ctx.theme.typography.body_size + (block.level <= 1 ? 3.0f : 1.0f);
            weight = ctx.theme.typography.title_weight;
            break;
        case island::widgets::MarkdownBlock::Kind::Bullet:
            text = L"\u2022  " + text;
            break;
        case island::widgets::MarkdownBlock::Kind::Code:
            code = true;
            size = ctx.theme.typography.caption_size;
            break;
        case island::widgets::MarkdownBlock::Kind::Paragraph:
        default:
            break;
        }
        if (text.empty()) {
            continue;
        }
        const float measured =
            ctx.r.measure_text(text, size, weight, code ? L"Cascadia Mono" : L"");
        const int lines =
            std::max(1, static_cast<int>(std::ceil(measured / std::max(80.0f, notes_width))));
        const float height = static_cast<float>(lines) * (size + 4.0f);
        ctx.r.draw_text(text, island::ui::RectF{ctx.left, ctx.y, ctx.right, ctx.y + height + 6.0f},
                        size, weight, code ? ctx.colors.text_muted : ctx.colors.text,
                        island::ui::TextAlign::Left, L"", true);
        ctx.y +=
            height + (block.kind == island::widgets::MarkdownBlock::Kind::Heading ? 8.0f : 6.0f);
    }
    ctx.y += 6.0f;
    if (update.newer) {
        if (update.installer_available) {
            draw_button(ctx, ctx.left, ctx.y, 150.0f,
                        update.downloading ? L"Downloading..." : L"Update", true,
                        [this, downloading = update.downloading] {
                            if (!downloading && actions_.update_install) {
                                actions_.update_install();
                            }
                        });
            ctx.y += 36.0f;
            if (!update.downloaded_file.empty()) {
                draw_small(ctx, ctx.left, ctx.y, ctx.right - ctx.left,
                           L"Installer started: " + update.downloaded_file, ctx.colors.text_muted,
                           true);
                ctx.y += 24.0f;
            }
        } else {
            draw_small(ctx, ctx.left, ctx.y, ctx.right - ctx.left,
                       L"No installer is available for this release.", ctx.colors.text_muted, true);
            ctx.y += 24.0f;
        }
    }
}

void SettingsWindow::render_about(RenderCtx& ctx) {
    draw_section(ctx, L"About",
                 L"dynamic-island is a standalone Windows 11 app. Components are "
                 L"built in; extensions are installed add-ons.");
    struct Line {
        const wchar_t* label;
        std::wstring value;
    };
    const std::vector<Line> lines = {
        {L"Version", ctx.data.version},
        {L"License", L"MIT"},
        {L"Project", L"github.com/eliasertl/dynamic-island"},
        {L"Safe mode",
         ctx.data.safe_mode ? L"On: the dock hook and extensions are off for this run" : L"Off"},
    };
    for (const Line& line : lines) {
        draw_row_text(ctx, ctx.left, ctx.y, 280.0f, line.label, L"");
        ctx.r.draw_text(
            line.value,
            island::ui::RectF{ctx.left + kLabelColumn, ctx.y + 2.0f, ctx.right, ctx.y + 32.0f},
            ctx.theme.typography.body_size, ctx.theme.typography.weight, ctx.colors.text);
        ctx.y += kRowHeight;
    }
    const bool overlay = ctx.data.settings.performance_overlay;
    draw_option_row(ctx, L"Performance overlay",
                    L"Shows frames per second and resource use under "
                    L"the top surface.",
                    [&](float row_top) {
                        draw_toggle(ctx, ctx.left + kLabelColumn, row_top + 11.0f, overlay,
                                    [this, overlay] {
                                        if (actions_.set_overlay) {
                                            actions_.set_overlay(!overlay);
                                        }
                                    });
                    });
    const bool autostart = ctx.data.settings.autostart;
    draw_option_row(ctx, L"Start with Windows", L"Launches dynamic-island when you sign in.",
                    [&](float row_top) {
                        draw_toggle(ctx, ctx.left + kLabelColumn, row_top + 11.0f, autostart,
                                    [this, autostart] {
                                        if (actions_.set_autostart) {
                                            actions_.set_autostart(!autostart);
                                        }
                                    });
                    });
}

void SettingsWindow::render(island::ui::Renderer& renderer, float width, float height,
                            const island::core::Theme& theme, bool dark, float dpi,
                            const SettingsData& data) {
    (void)dpi;
    width_ = width;
    height_ = height;
    hits_.clear();
    preview_hits_.clear();
    hidden_hits_.clear();
    const island::core::ColorSet& colors = theme.colors(dark);
    const float exponent = theme.squircle_exponent;
    // Settings is always opaque in every glass mode; only the preview strip draws glass (D-045).
    const island::ui::RectF panel{0.0f, 0.0f, width, height};
    renderer.fill_squircle(panel, theme.radius.panel, exponent, colors.separator);
    renderer.fill_squircle(panel.inset(1.0f), std::max(0.0f, theme.radius.panel - 1.0f), exponent,
                           colors.surface);
    content_bottom_ = height - 14.0f;
    content_left_ = 24.0f;
    content_right_ = width - 28.0f;
    content_top_ = 260.0f;

    RenderCtx ctx{renderer, theme, colors, data};
    ctx.dark = dark;
    render_title(ctx);
    render_tabs(ctx);

    // The preview strip draws before the scrollable content because it fixes content_top_.
    ctx.left = content_left_;
    ctx.right = content_right_;
    ctx.top = kTitleHeight;
    ctx.bottom = content_bottom_;
    render_preview(ctx);

    ctx.left = content_left_;
    ctx.right = content_right_;
    ctx.top = content_top_;
    ctx.bottom = content_bottom_;
    ctx.y = content_top_ - scroll_;
    renderer.push_clip(island::ui::RectF{content_left_ - 10.0f, content_top_, width - 12.0f,
                                         content_bottom_ + 4.0f});
    if (pane_ == "Components") {
        render_components(ctx);
    } else if (pane_ == "Menu bar") {
        render_menu_bar(ctx);
    } else if (pane_ == "Accounts") {
        render_accounts(ctx);
    } else if (pane_ == "Shortcuts") {
        render_shortcuts(ctx);
    } else if (pane_ == "Appearance") {
        render_appearance(ctx);
    } else if (pane_ == "Extensions") {
        render_extensions(ctx);
    } else if (pane_ == "Updates") {
        render_updates(ctx);
    } else {
        render_about(ctx);
    }
    renderer.pop_clip();
    const float content_height = ctx.y + scroll_ - content_top_;
    const float visible = content_bottom_ - content_top_;
    max_scroll_ = std::max(0.0f, content_height - visible);
    scroll_ = std::clamp(scroll_, 0.0f, max_scroll_);
    if (max_scroll_ > 0.0f) {
        const float track_height = visible;
        const float thumb_height =
            std::max(24.0f, track_height * visible / std::max(1.0f, content_height));
        const float thumb_top =
            content_top_ + (track_height - thumb_height) * (scroll_ / max_scroll_);
        renderer.fill_squircle(
            island::ui::RectF{width - 10.0f, thumb_top, width - 6.0f, thumb_top + thumb_height},
            2.0f, exponent, with_alpha(colors.text_muted, 0.5f));
    }
    // Keyboard focus frame on top of everything.
    if (keyboard_mode_ && focus_index_ >= 0 && focus_index_ < static_cast<int>(hits_.size())) {
        draw_focus_frame(renderer, hits_[static_cast<std::size_t>(focus_index_)].rect, theme,
                         with_alpha(colors.accent, 0.95f));
    }
}

float SettingsWindow::apply_slider_value(const std::string& id, float x) {
    if (slider_rect_.width() <= 0.0f) {
        return 0.0f;
    }
    const float value = std::clamp((x - slider_rect_.left) / slider_rect_.width(), 0.0f, 1.0f);
    if (id == "glassStrength" && actions_.set_glass_strength) {
        actions_.set_glass_strength(value);
    } else if (id == "barHeight" && actions_.set_layout_option) {
        const float height = island::core::kMinBarHeight +
                             value * (island::core::kMaxBarHeight - island::core::kMinBarHeight);
        actions_.set_layout_option("barHeight", std::round(height));
    } else if (id == "barPadding" && actions_.set_layout_option) {
        actions_.set_layout_option("barPadding", std::round(value * island::core::kMaxBarPadding));
    }
    return value;
}

void SettingsWindow::ensure_focus_visible() {
    if (focus_index_ < 0 || focus_index_ >= static_cast<int>(hits_.size())) {
        return;
    }
    const island::ui::RectF& rect = hits_[static_cast<std::size_t>(focus_index_)].rect;
    const float visible_top = content_top_;
    const float visible_bottom = content_bottom_;
    // Hit rects are already in window coordinates for the current scroll offset.
    if (rect.top < visible_top) {
        scroll_ = std::max(0.0f, scroll_ + rect.top - visible_top - 12.0f);
    } else if (rect.bottom > visible_bottom) {
        scroll_ = scroll_ + rect.bottom - visible_bottom + 12.0f;
    }
    scroll_ = std::clamp(scroll_, 0.0f, max_scroll_);
}

void SettingsWindow::on_mouse_down(float x, float y) {
    keyboard_mode_ = false;
    // Commit an active edit when the click lands outside the field being edited.
    if (editing_ != EditField::None) {
        const island::ui::RectF field = edit_field_rect_;
        const bool on_field =
            x >= field.left && x <= field.right && y >= field.top && y <= field.bottom;
        if (!on_field) {
            commit_edit();
        }
    }
    // Hidden element chips under the preview: click restores, drag into the strip restores.
    for (const auto& [id, rect] : hidden_hits_) {
        if (rect_contains(rect, x, y)) {
            drag_slot_ = id;
            drag_from_hidden_ = true;
            drag_moved_ = false;
            drag_hidden_applied_ = false;
            drag_start_ = island::ui::PointF{x, y};
            if (actions_.select_slot) {
                actions_.select_slot(id);
            }
            return;
        }
    }
    // Preview items: click selects, drag reorders; pull out of the strip to hide.
    for (const auto& [id, rect] : preview_hits_) {
        if (rect_contains(rect, x, y)) {
            if (actions_.select_slot) {
                actions_.select_slot(id);
            }
            drag_slot_ = id;
            drag_from_hidden_ = false;
            drag_moved_ = false;
            drag_hidden_applied_ = false;
            drag_start_ = island::ui::PointF{x, y};
            drag_neighbor_.clear();
            return;
        }
    }
    for (auto it = hits_.rbegin(); it != hits_.rend(); ++it) {
        const Hit& hit = *it;
        if (x < hit.rect.left || x > hit.rect.right || y < hit.rect.top || y > hit.rect.bottom) {
            continue;
        }
        if (!hit.slider.empty()) {
            slider_drag_ = hit.slider;
            slider_rect_ = hit.rect.inset(8.0f);
            apply_slider_value(hit.slider, x);
            return;
        }
        if (hit.action) {
            const std::function<void()> action = hit.action;
            action();
            return;
        }
    }
}

bool SettingsWindow::on_mouse_move(float x, float y) {
    if (!slider_drag_.empty()) {
        apply_slider_value(slider_drag_, x);
        return true;
    }
    if (drag_slot_.empty()) {
        return false;
    }
    if (!drag_moved_ &&
        (std::fabs(x - drag_start_.x) > 4.0f || std::fabs(y - drag_start_.y) > 4.0f)) {
        drag_moved_ = true;
    }
    if (!drag_moved_) {
        return false;
    }
    const bool in_content = rect_contains(preview_content_.inset(-6.0f), x, y);
    if (drag_from_hidden_) {
        if (in_content && !drag_hidden_applied_) {
            drag_hidden_applied_ = true;
            if (actions_.preview_set_hidden) {
                actions_.preview_set_hidden(drag_slot_, false);
            }
            drag_slot_.clear();
            drop_indicator_x_ = -1.0f;
            return true;
        }
        return false;
    }
    // Pull the element out of the strip (well above or below it) to hide it.
    const float out_margin = 14.0f;
    if (y < preview_content_.top - out_margin || y > preview_rect_.bottom + out_margin) {
        if (!drag_hidden_applied_) {
            drag_hidden_applied_ = true;
            const std::string id = drag_slot_;
            drag_slot_.clear();
            drop_indicator_x_ = -1.0f;
            if (actions_.preview_set_hidden) {
                actions_.preview_set_hidden(id, true);
            }
            return true;
        }
        return false;
    }
    // Reorder: find the closest other element to the pointer.
    const std::string moving = drag_slot_;
    std::string neighbor;
    bool place_after = false;
    float best_distance = 1e9f;
    float indicator = -1.0f;
    for (const auto& [id, rect] : preview_hits_) {
        if (id == moving) {
            continue;
        }
        const float center = rect.center().x;
        const float distance = std::fabs(x - center);
        if (distance < best_distance) {
            best_distance = distance;
            neighbor = id;
            place_after = x > center;
            indicator = (place_after ? rect.right : rect.left) - preview_content_.left;
        }
    }
    drop_indicator_x_ = indicator;
    if (!neighbor.empty() && (neighbor != drag_neighbor_ || place_after != drag_place_after_)) {
        drag_neighbor_ = neighbor;
        drag_place_after_ = place_after;
        if (actions_.preview_reorder) {
            const float fraction =
                (x - preview_content_.left) / std::max(1.0f, preview_content_.width());
            actions_.preview_reorder(moving, neighbor, place_after, fraction);
        }
    }
    if (actions_.request_redraw) {
        actions_.request_redraw();
    }
    return true;
}

void SettingsWindow::on_mouse_up(float x, float y) {
    (void)x;
    (void)y;
    slider_drag_.clear();
    if (!drag_slot_.empty()) {
        if (drag_from_hidden_ && !drag_moved_ && actions_.preview_set_hidden) {
            // A plain click on a hidden chip brings the element back.
            actions_.preview_set_hidden(drag_slot_, false);
        }
    }
    drag_slot_.clear();
    drag_from_hidden_ = false;
    drag_moved_ = false;
    drag_hidden_applied_ = false;
    drag_neighbor_.clear();
    drop_indicator_x_ = -1.0f;
}

void SettingsWindow::on_wheel(float delta, float x, float y) {
    if (max_scroll_ <= 0.0f || delta == 0.0f) {
        return;
    }
    if (y < content_top_ && x >= kPreviewMargin && x <= width_ - kPreviewMargin) {
        return; // wheel on the preview strip does not scroll the pane
    }
    scroll_ = std::clamp(scroll_ - delta * 60.0f, 0.0f, max_scroll_);
    if (actions_.request_redraw) {
        actions_.request_redraw();
    }
}

bool SettingsWindow::on_key(unsigned int vk) {
    if (vk == VK_ESCAPE) {
        if (editing_ != EditField::None) {
            cancel_edit();
        } else if (actions_.close_window) {
            actions_.close_window();
        }
        return true;
    }
    if (editing_ != EditField::None) {
        if (vk == VK_RETURN) {
            commit_edit();
            return true;
        }
        if (vk == VK_BACK) {
            if (!edit_buffer_.empty()) {
                edit_buffer_.pop_back();
            }
            return true;
        }
        return true; // swallow other keys while editing
    }
    const bool shift = (GetKeyState(VK_SHIFT) & 0x8000) != 0;
    if (vk == VK_TAB) {
        if (hits_.empty()) {
            return true;
        }
        keyboard_mode_ = true;
        const int count = static_cast<int>(hits_.size());
        if (focus_index_ < 0) {
            focus_index_ = shift ? count - 1 : 0;
        } else {
            focus_index_ = ((focus_index_ + (shift ? -1 : 1)) % count + count) % count;
        }
        ensure_focus_visible();
        if (actions_.request_redraw) {
            actions_.request_redraw();
        }
        return true;
    }
    if (vk == VK_RETURN || vk == VK_SPACE) {
        if (keyboard_mode_ && focus_index_ >= 0 && focus_index_ < static_cast<int>(hits_.size())) {
            const Hit& hit = hits_[static_cast<std::size_t>(focus_index_)];
            if (!hit.slider.empty()) {
                return true;
            }
            if (hit.action) {
                const std::function<void()> action = hit.action;
                action();
                return true;
            }
        }
        return false;
    }
    if (keyboard_mode_ && focus_index_ >= 0 && focus_index_ < static_cast<int>(hits_.size()) &&
        (vk == VK_LEFT || vk == VK_RIGHT)) {
        const Hit& hit = hits_[static_cast<std::size_t>(focus_index_)];
        if (!hit.slider.empty()) {
            slider_rect_ = hit.rect.inset(8.0f);
            const float next =
                std::clamp(hit.slider_value + (vk == VK_RIGHT ? 0.05f : -0.05f), 0.0f, 1.0f);
            apply_slider_value(hit.slider, slider_rect_.left + slider_rect_.width() * next);
            if (actions_.request_redraw) {
                actions_.request_redraw();
            }
            return true;
        }
    }
    if (vk == VK_UP || vk == VK_DOWN || vk == VK_PRIOR || vk == VK_NEXT || vk == VK_HOME ||
        vk == VK_END) {
        const float page = std::max(80.0f, content_bottom_ - content_top_ - 40.0f);
        if (vk == VK_UP) {
            scroll_ -= 48.0f;
        } else if (vk == VK_DOWN) {
            scroll_ += 48.0f;
        } else if (vk == VK_PRIOR) {
            scroll_ -= page;
        } else if (vk == VK_NEXT) {
            scroll_ += page;
        } else if (vk == VK_HOME) {
            scroll_ = 0.0f;
        } else {
            scroll_ = max_scroll_;
        }
        scroll_ = std::clamp(scroll_, 0.0f, max_scroll_);
        if (actions_.request_redraw) {
            actions_.request_redraw();
        }
        return true;
    }
    return false;
}

void SettingsWindow::on_char(wchar_t ch) {
    if (editing_ == EditField::None) {
        return;
    }
    if (ch == L'\r' || ch == L'\n') {
        commit_edit();
        return;
    }
    if (ch == L'\b') {
        if (!edit_buffer_.empty()) {
            edit_buffer_.pop_back();
        }
        return;
    }
    if (ch >= 32 && edit_buffer_.size() < 64) {
        edit_buffer_.push_back(ch);
    }
}

} // namespace island::app
