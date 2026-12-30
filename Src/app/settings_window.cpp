#include "settings_window.hpp"

#include "island/core/text.hpp"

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

std::wstring to_wide(std::string_view text) {
    return island::core::utf8_to_wide(text);
}

std::wstring percent_label(float value) {
    wchar_t buffer[16]{};
    swprintf_s(buffer, L"%d%%", static_cast<int>(std::lround(value * 100.0f)));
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

constexpr float kSidebarWidth = 180.0f;
constexpr float kTitleHeight = 46.0f;
constexpr float kRowHeight = 40.0f;
constexpr float kGap = 8.0f;

} // namespace

struct SettingsWindow::RenderCtx {
    island::ui::Renderer& r;
    const island::core::Theme& theme;
    const island::core::ColorSet& colors;
    const SettingsData& data;
    float left = 204.0f;
    float right = 836.0f;
    float top = 56.0f;
    float bottom = 580.0f;
    float y = 0.0f;
};

const std::vector<std::string>& SettingsWindow::pane_names() {
    static const std::vector<std::string> names = {"Components", "Shortcuts", "Appearance",
                                                   "Extensions", "Updates",   "About"};
    return names;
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
    cancel_edit();
}

void SettingsWindow::reset() {
    scroll_ = 0.0f;
    cancel_edit();
    slider_drag_.clear();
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
    if (rect.bottom < content_top_ || rect.top > content_bottom_) {
        return;
    }
    Hit hit;
    hit.rect = rect;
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
                                   : with_alpha(ctx.colors.surface_raised, 0.8f));
        ctx.r.draw_text(labels[i], rect, ctx.theme.typography.caption_size,
                        ctx.theme.typography.weight, active ? ctx.colors.on_tint : ctx.colors.text,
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
        add_hit(island::ui::RectF{x - 4.0f, y - 6.0f, x + 76.0f, y + 28.0f}, std::move(action));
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
    const island::ui::RectF hit{x - 8.0f, y - 14.0f, x + width + 8.0f, y + 14.0f};
    if (hit.bottom >= content_top_ && hit.top <= content_bottom_) {
        Hit h;
        h.rect = hit;
        h.slider = id;
        hits_.push_back(std::move(h));
    }
}

void SettingsWindow::draw_row_label(RenderCtx& ctx, float x, float y, const std::wstring& text) {
    ctx.r.draw_text(text, island::ui::RectF{x, y - 2.0f, x + 180.0f, y + 30.0f},
                    ctx.theme.typography.body_size, ctx.theme.typography.weight, ctx.colors.text);
}

void SettingsWindow::draw_small(RenderCtx& ctx, float x, float y, float width,
                                const std::wstring& text, const island::core::Color& color,
                                bool wrap) {
    ctx.r.draw_text(text, island::ui::RectF{x, y, x + width, y + 80.0f},
                    ctx.theme.typography.caption_size - 1.0f, ctx.theme.typography.weight, color,
                    island::ui::TextAlign::Left, L"", wrap);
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
        h.rect = hit;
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

void SettingsWindow::render_title(RenderCtx& ctx) {
    const std::wstring title = L"Settings - " + to_wide(pane_);
    ctx.r.draw_text(title, island::ui::RectF{20.0f, 6.0f, width_ - 80.0f, kTitleHeight - 6.0f},
                    ctx.theme.typography.title_size + 2.0f, ctx.theme.typography.title_weight,
                    ctx.colors.text);
    const island::ui::RectF close{width_ - 44.0f, 8.0f, width_ - 12.0f, 40.0f};
    ctx.r.fill_squircle(close, ctx.theme.radius.control, ctx.theme.squircle_exponent,
                        with_alpha(ctx.colors.surface_raised, 0.6f));
    ctx.r.draw_symbol(L"\uE711", close, 12.0f, ctx.colors.text);
    // The title bar sits above the scrollable content clip, so this hit goes in directly.
    Hit close_hit;
    close_hit.rect = close;
    close_hit.action = [this] {
        if (actions_.close_window) {
            actions_.close_window();
        }
    };
    hits_.push_back(std::move(close_hit));
}

void SettingsWindow::render_sidebar(RenderCtx& ctx) {
    ctx.r.fill_squircle(
        island::ui::RectF{10.0f, kTitleHeight + 4.0f, kSidebarWidth - 4.0f, height_ - 14.0f},
        ctx.theme.radius.card, ctx.theme.squircle_exponent,
        with_alpha(ctx.colors.surface_raised, 0.45f));
    float y = kTitleHeight + 16.0f;
    for (const std::string& name : pane_names()) {
        const island::ui::RectF rect{18.0f, y, kSidebarWidth - 20.0f, y + 34.0f};
        const bool active = name == pane_;
        if (active) {
            ctx.r.fill_squircle(rect, ctx.theme.radius.control, ctx.theme.squircle_exponent,
                                with_alpha(ctx.colors.accent, 0.85f));
        }
        ctx.r.draw_text(
            to_wide(name),
            island::ui::RectF{rect.left + 12.0f, rect.top, rect.right - 8.0f, rect.bottom},
            ctx.theme.typography.body_size,
            active ? ctx.theme.typography.title_weight : ctx.theme.typography.weight,
            active ? ctx.colors.on_tint : ctx.colors.text);
        const std::string target = name;
        add_hit(rect, [this, target] {
            if (actions_.set_pane) {
                actions_.set_pane(target);
            } else {
                set_pane(target);
            }
        });
        y += 38.0f;
    }
}

void SettingsWindow::render_components(RenderCtx& ctx) {
    for (const ComponentView& component : ctx.data.components) {
        const float row_top = ctx.y;
        draw_row_label(ctx, ctx.left, row_top + 4.0f, to_wide(component.title));
        float right = ctx.right - 90.0f;
        // Option cycle buttons (for example Format: 24h).
        for (const ComponentOptionView& option : component.options) {
            if (option.choices.empty()) {
                continue;
            }
            std::size_t index = 0;
            for (std::size_t i = 0; i < option.choices.size(); ++i) {
                if (option.choices[i] == option.value) {
                    index = i;
                    break;
                }
            }
            const std::wstring label = to_wide(option.label) + L": " + to_wide(option.value);
            const float button_width =
                std::clamp(ctx.r.measure_text(label, ctx.theme.typography.caption_size,
                                              ctx.theme.typography.weight) +
                               24.0f,
                           96.0f, 240.0f);
            const float bx = right - button_width;
            draw_button(ctx, bx, row_top + 5.0f, button_width, label, false, nullptr);
            const ComponentOptionView opt = option;
            const std::size_t next = (index + 1) % option.choices.size();
            Hit hit;
            hit.rect = island::ui::RectF{bx, row_top + 5.0f, bx + button_width, row_top + 33.0f};
            hit.action = [this, opt, next] {
                if (actions_.set_component_option) {
                    actions_.set_component_option(opt.component, opt.key, opt.choices[next]);
                }
            };
            if (hit.rect.bottom >= content_top_ && hit.rect.top <= content_bottom_) {
                hits_.push_back(std::move(hit));
            }
            right -= button_width + 8.0f;
        }
        const std::string id = component.id;
        const bool enabled = component.enabled;
        draw_toggle(ctx, ctx.right - 78.0f, row_top + 9.0f, enabled, [this, id, enabled] {
            if (actions_.set_component_enabled) {
                actions_.set_component_enabled(id, !enabled);
            }
        });
        ctx.r.fill_squircle(island::ui::RectF{ctx.left, row_top + kRowHeight - 1.0f, ctx.right,
                                              row_top + kRowHeight},
                            0.5f, ctx.theme.squircle_exponent,
                            with_alpha(ctx.colors.separator, 0.6f));
        ctx.y += kRowHeight;
    }
    draw_small(ctx, ctx.left, ctx.y + 6.0f, ctx.right - ctx.left,
               L"Notifications: replacement is not set up yet (arrives with M6).",
               ctx.colors.text_muted);
    ctx.y += 30.0f;
}

void SettingsWindow::render_shortcuts(RenderCtx& ctx) {
    draw_row_label(ctx, ctx.left, ctx.y + 4.0f, L"Launcher trigger");
    draw_text_field(ctx, ctx.left + 190.0f, ctx.y + 2.0f, 280.0f, EditField::LauncherTrigger,
                    L"Win", to_wide(ctx.data.settings.launcher_trigger));
    ctx.y += kRowHeight + 4.0f;
    draw_row_label(ctx, ctx.left, ctx.y + 4.0f, L"Control Panel flyout");
    draw_text_field(ctx, ctx.left + 190.0f, ctx.y + 2.0f, 280.0f, EditField::FlyoutTrigger,
                    L"Ctrl+Alt+C", to_wide(ctx.data.settings.flyout_trigger));
    ctx.y += kRowHeight + 4.0f;
    draw_small(ctx, ctx.left, ctx.y + 4.0f, ctx.right - ctx.left,
               L"Click a field, type a key or combo (for example Win, Ctrl+Space or Ctrl+Alt+C), "
               L"then press Enter. Esc cancels.",
               ctx.colors.text_muted, true);
    ctx.y += 54.0f;
}

void SettingsWindow::render_appearance(RenderCtx& ctx) {
    const island::core::Settings& settings = ctx.data.settings;
    // Glass mode.
    draw_row_label(ctx, ctx.left, ctx.y + 4.0f, L"Glass mode");
    int glass_index = 0;
    if (settings.glass_mode == island::core::GlassMode::Blur) {
        glass_index = 1;
    } else if (settings.glass_mode == island::core::GlassMode::Liquid) {
        glass_index = 2;
    }
    draw_segmented(ctx, ctx.left + 190.0f, ctx.y + 4.0f, 360.0f, {L"Off", L"Blur", L"Liquid"},
                   glass_index, [this](int index) {
                       if (!actions_.set_glass_mode) {
                           return;
                       }
                       switch (index) {
                       case 0:
                           actions_.set_glass_mode(island::core::GlassMode::Off);
                           break;
                       case 1:
                           actions_.set_glass_mode(island::core::GlassMode::Blur);
                           break;
                       default:
                           actions_.set_glass_mode(island::core::GlassMode::Liquid);
                           break;
                       }
                   });
    ctx.y += kRowHeight + 4.0f;

    // Glass strength slider (theme token override).
    float strength =
        settings.glass_strength >= 0.0f ? settings.glass_strength : ctx.theme.glass.strength;
    strength = std::clamp(strength, 0.0f, 1.0f);
    draw_row_label(ctx, ctx.left, ctx.y + 4.0f, L"Glass strength");
    draw_slider(ctx, ctx.left + 190.0f, ctx.y + 18.0f, 300.0f, "glassStrength", strength, true);
    ctx.r.draw_text(
        percent_label(strength),
        island::ui::RectF{ctx.left + 504.0f, ctx.y - 2.0f, ctx.left + 560.0f, ctx.y + 30.0f},
        ctx.theme.typography.caption_size, ctx.theme.typography.weight, ctx.colors.text_muted);
    ctx.y += kRowHeight + 4.0f;

    // Theme picker: previous, name, next.
    const std::vector<std::string>& themes = ctx.data.themes;
    std::size_t theme_index = 0;
    for (std::size_t i = 0; i < themes.size(); ++i) {
        if (themes[i] == settings.theme) {
            theme_index = i;
            break;
        }
    }
    draw_row_label(ctx, ctx.left, ctx.y + 4.0f, L"Theme");
    draw_button(ctx, ctx.left + 190.0f, ctx.y + 4.0f, 32.0f, L"<", false, [this] {
        if (actions_.set_theme) {
            actions_.set_theme("__prev__");
        }
    });
    ctx.r.draw_text(
        to_wide(themes.empty() ? settings.theme : themes[theme_index]),
        island::ui::RectF{ctx.left + 228.0f, ctx.y - 2.0f, ctx.left + 420.0f, ctx.y + 34.0f},
        ctx.theme.typography.body_size, ctx.theme.typography.weight, ctx.colors.text,
        island::ui::TextAlign::Center);
    draw_button(ctx, ctx.left + 426.0f, ctx.y + 4.0f, 32.0f, L">", false, [this] {
        if (actions_.set_theme) {
            actions_.set_theme("__next__");
        }
    });
    ctx.y += kRowHeight + 4.0f;

    // Mode.
    int mode_index = settings.mode == island::core::AppMode::Island
                         ? 0
                         : (settings.mode == island::core::AppMode::Pill ? 1 : 2);
    draw_row_label(ctx, ctx.left, ctx.y + 4.0f, L"Mode");
    draw_segmented(ctx, ctx.left + 190.0f, ctx.y + 4.0f, 360.0f, {L"Island", L"Pill", L"Bar"},
                   mode_index, [this](int index) {
                       if (!actions_.set_mode) {
                           return;
                       }
                       actions_.set_mode(index == 0   ? island::core::AppMode::Island
                                         : index == 1 ? island::core::AppMode::Pill
                                                      : island::core::AppMode::Bar);
                   });
    ctx.y += kRowHeight + 4.0f;

    // Bar notification position.
    int bar_index =
        settings.bar_notification_position == island::core::BarNotificationPosition::Center
            ? 0
            : (settings.bar_notification_position == island::core::BarNotificationPosition::Left
                   ? 1
                   : 2);
    draw_row_label(ctx, ctx.left, ctx.y + 4.0f, L"Notifications below bar");
    draw_segmented(ctx, ctx.left + 190.0f, ctx.y + 4.0f, 360.0f, {L"Center", L"Left", L"Right"},
                   bar_index, [this](int index) {
                       if (!actions_.set_bar_position) {
                           return;
                       }
                       actions_.set_bar_position(
                           index == 0   ? island::core::BarNotificationPosition::Center
                           : index == 1 ? island::core::BarNotificationPosition::Left
                                        : island::core::BarNotificationPosition::Right);
                   });
    ctx.y += kRowHeight + 10.0f;

    // Profiles.
    draw_row_label(ctx, ctx.left, ctx.y + 2.0f, L"Profiles");
    if (profile_selected_.empty() || std::find(ctx.data.profiles.begin(), ctx.data.profiles.end(),
                                               profile_selected_) == ctx.data.profiles.end()) {
        profile_selected_ = settings.active_profile;
    }
    float px = ctx.left + 190.0f;
    float py = ctx.y;
    const float pill_right = ctx.right - 4.0f;
    for (const std::string& profile : ctx.data.profiles) {
        const std::wstring label = to_wide(profile);
        const float width = std::clamp(ctx.r.measure_text(label, ctx.theme.typography.caption_size,
                                                          ctx.theme.typography.weight) +
                                           24.0f,
                                       56.0f, 180.0f);
        if (px + width > pill_right) {
            px = ctx.left + 190.0f;
            py += 34.0f;
        }
        const island::ui::RectF rect{px, py, px + width, py + 28.0f};
        const bool active = profile == settings.active_profile;
        ctx.r.fill_squircle(rect, ctx.theme.radius.control, ctx.theme.squircle_exponent,
                            active ? with_alpha(ctx.colors.accent, 0.9f)
                                   : with_alpha(ctx.colors.surface_raised, 0.8f));
        ctx.r.draw_text(label, rect, ctx.theme.typography.caption_size, ctx.theme.typography.weight,
                        active ? ctx.colors.on_tint : ctx.colors.text,
                        island::ui::TextAlign::Center);
        const std::string target = profile;
        add_hit(rect, [this, target] {
            profile_selected_ = target;
            if (actions_.profile_switch) {
                actions_.profile_switch(target);
            }
        });
        px += width + 6.0f;
    }
    ctx.y = py + 38.0f;
    float bx = ctx.left + 190.0f;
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
    ctx.y += 38.0f;
    if (!ctx.data.profile_message.empty()) {
        draw_small(ctx, ctx.left + 190.0f, ctx.y - 4.0f, ctx.right - ctx.left - 190.0f,
                   ctx.data.profile_message, ctx.colors.danger, true);
        ctx.y += 22.0f;
    }
    if (editing_ == EditField::ProfileNew || editing_ == EditField::ProfileRename) {
        const bool rename = editing_ == EditField::ProfileRename;
        draw_text_field(ctx, ctx.left + 190.0f, ctx.y, 280.0f, editing_,
                        rename ? L"New name for the active profile" : L"Name for the new profile",
                        edit_buffer_);
        draw_small(ctx, ctx.left + 480.0f, ctx.y + 6.0f, ctx.right - ctx.left - 480.0f,
                   L"Enter confirms, Esc cancels.", ctx.colors.text_muted);
        ctx.y += 40.0f;
    }
    float ex = ctx.left + 190.0f;
    draw_button(ctx, ex, ctx.y, 76.0f, L"Export", false, [this] {
        if (actions_.export_profile) {
            actions_.export_profile();
        }
    });
    ex += 84.0f;
    draw_button(ctx, ex, ctx.y, 76.0f, L"Import", false, [this] {
        if (actions_.import_profile) {
            actions_.import_profile();
        }
    });
    ctx.y += 40.0f;
    draw_small(ctx, ctx.left + 190.0f, ctx.y, ctx.right - ctx.left - 190.0f,
               L"Export writes settings, layouts, themes and the active profile. Secrets and "
               L"accounts are never exported.",
               ctx.colors.text_muted, true);
    ctx.y += 36.0f;
    draw_small(ctx, ctx.left, ctx.y, ctx.right - ctx.left,
               L"Primary monitor and per-monitor placement arrive with M5.", ctx.colors.text_muted,
               true);
    ctx.y += 30.0f;
}

void SettingsWindow::render_extensions(RenderCtx& ctx) {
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
        // Buttons at the top right of the card.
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
    draw_row_label(ctx, ctx.left, ctx.y + 4.0f, L"Current version");
    ctx.r.draw_text(ctx.data.version,
                    island::ui::RectF{ctx.left + 190.0f, ctx.y - 2.0f, ctx.right, ctx.y + 32.0f},
                    ctx.theme.typography.body_size, ctx.theme.typography.weight, ctx.colors.text);
    ctx.y += kRowHeight + 4.0f;

    const UpdateView& update = ctx.data.update;
    const bool checking = update.status == UpdateView::Status::Checking;
    draw_button(ctx, ctx.left + 190.0f, ctx.y, 150.0f,
                checking ? L"Checking..." : L"Check for updates", false, [this, checking] {
                    if (!checking && actions_.update_check) {
                        actions_.update_check();
                    }
                });
    ctx.y += 36.0f;
    draw_small(ctx, ctx.left, ctx.y, ctx.right - ctx.left,
               L"Checks run only when you click the button. Nothing installs without your click.",
               ctx.colors.text_muted, true);
    ctx.y += 26.0f;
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

    // Minimal Markdown notes: headings, bullets, paragraphs, code. Wrapped and clipped.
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
    // When no newer version exists, the status line under the button already says so.
}

void SettingsWindow::render_about(RenderCtx& ctx) {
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
        draw_row_label(ctx, ctx.left, ctx.y + 2.0f, line.label);
        ctx.r.draw_text(
            line.value,
            island::ui::RectF{ctx.left + 190.0f, ctx.y - 2.0f, ctx.right, ctx.y + 32.0f},
            ctx.theme.typography.body_size, ctx.theme.typography.weight, ctx.colors.text);
        ctx.y += kRowHeight;
    }
    draw_row_label(ctx, ctx.left, ctx.y + 4.0f, L"Performance overlay");
    const bool overlay = ctx.data.settings.performance_overlay;
    draw_toggle(ctx, ctx.left + 190.0f, ctx.y + 9.0f, overlay, [this, overlay] {
        if (actions_.set_overlay) {
            actions_.set_overlay(!overlay);
        }
    });
    ctx.y += kRowHeight + 8.0f;
    draw_small(ctx, ctx.left, ctx.y, ctx.right - ctx.left,
               L"dynamic-island is a standalone Windows 11 app. Components are built in; "
               L"extensions are installed add-ons.",
               ctx.colors.text_muted, true);
}

void SettingsWindow::render(island::ui::Renderer& renderer, float width, float height,
                            const island::core::Theme& theme, bool dark,
                            island::core::GlassMode glass, float dpi, const SettingsData& data) {
    (void)dpi;
    width_ = width;
    height_ = height;
    hits_.clear();
    const island::core::ColorSet& colors = theme.colors(dark);
    const float exponent = theme.squircle_exponent;
    renderer.draw_squircle_glass(island::ui::RectF{0.0f, 0.0f, width, height}, theme.radius.panel,
                                 exponent, theme, dark, glass);
    content_top_ = kTitleHeight + 8.0f;
    content_bottom_ = height - 14.0f;
    content_left_ = kSidebarWidth + 16.0f;
    content_right_ = width - 24.0f;

    RenderCtx ctx{renderer, theme, colors, data};
    ctx.left = content_left_;
    ctx.right = content_right_;
    ctx.top = content_top_;
    ctx.bottom = content_bottom_;
    render_title(ctx);
    ctx.top = content_top_;
    ctx.bottom = content_bottom_;
    ctx.left = 10.0f;
    ctx.right = kSidebarWidth;
    render_sidebar(ctx);

    ctx.left = content_left_;
    ctx.right = content_right_;
    ctx.y = content_top_ - scroll_;
    renderer.push_clip(island::ui::RectF{content_left_ - 8.0f, content_top_, width - 12.0f,
                                         content_bottom_ + 4.0f});
    if (pane_ == "Components") {
        render_components(ctx);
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
        const float thumb_height = std::max(24.0f, track_height * visible / content_height);
        const float thumb_top =
            content_top_ + (track_height - thumb_height) * (scroll_ / max_scroll_);
        renderer.fill_squircle(
            island::ui::RectF{width - 10.0f, thumb_top, width - 6.0f, thumb_top + thumb_height},
            2.0f, exponent, with_alpha(colors.text_muted, 0.5f));
    }
}

float SettingsWindow::apply_slider_value(const std::string& id, float x) {
    if (slider_rect_.width() <= 0.0f) {
        return 0.0f;
    }
    const float value = std::clamp((x - slider_rect_.left) / slider_rect_.width(), 0.0f, 1.0f);
    if (id == "glassStrength" && actions_.set_glass_strength) {
        actions_.set_glass_strength(value);
    }
    return value;
}

void SettingsWindow::on_mouse_down(float x, float y) {
    // Commit an active edit when the click lands outside the field being edited.
    if (editing_ != EditField::None) {
        const island::ui::RectF field = edit_field_rect_;
        const bool on_field =
            x >= field.left && x <= field.right && y >= field.top && y <= field.bottom;
        if (!on_field) {
            commit_edit();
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

void SettingsWindow::on_mouse_move(float x, float y) {
    (void)y;
    if (!slider_drag_.empty()) {
        apply_slider_value(slider_drag_, x);
    }
}

void SettingsWindow::on_mouse_up(float x, float y) {
    (void)x;
    (void)y;
    slider_drag_.clear();
}

void SettingsWindow::on_wheel(float delta, float x, float y) {
    (void)x;
    (void)y;
    if (max_scroll_ <= 0.0f || delta == 0.0f) {
        return;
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
