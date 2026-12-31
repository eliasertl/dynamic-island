#include "settings_window.hpp"

#include "island/core/layout.hpp"
#include "island/core/text.hpp"

#include <windows.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cwchar>
#include <iterator>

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

// The window has a native title bar, so the custom tab strip starts near the top.
constexpr float kTitleHeight = 0.0f;
constexpr float kTabTop = 14.0f;
constexpr float kTabHeight = 30.0f;
constexpr float kTabGap = 4.0f;
constexpr float kTabPad = 22.0f;
constexpr float kPreviewTop = 54.0f;
constexpr float kTrayHeight = 72.0f;
constexpr float kPreviewMargin = 16.0f;
constexpr float kLabelColumn = 296.0f;
constexpr float kRowHeight = 44.0f;

struct GlyphEntry {
    std::wstring name;
    wchar_t glyph = 0;
};

std::wstring lower_wide(std::wstring text) {
    for (wchar_t& ch : text) {
        if (ch >= L'A' && ch <= L'Z') {
            ch = static_cast<wchar_t>(ch - L'A' + L'a');
        }
    }
    return text;
}

std::wstring glyph_hex(wchar_t glyph) {
    wchar_t buffer[16]{};
    swprintf_s(buffer, L"U+%04X", static_cast<unsigned>(glyph));
    return buffer;
}

/// Built-in glyph table for the icon picker. Every codepoint exists in Segoe Fluent Icons.
const std::vector<GlyphEntry>& glyph_entries() {
    static const std::vector<GlyphEntry> entries = [] {
        std::vector<GlyphEntry> list = {
            {L"Menu", 0xE700},          {L"Wifi", 0xE701},
            {L"Bluetooth", 0xE702},     {L"Devices", 0xE703},
            {L"Broadcast", 0xE704},     {L"Shield", 0xE705},
            {L"Brightness", 0xE706},    {L"Location", 0xE707},
            {L"Moon", 0xE708},          {L"Airplane", 0xE709},
            {L"Tablet", 0xE70A},        {L"Chevron down", 0xE70D},
            {L"Chevron up", 0xE70E},    {L"Edit", 0xE70F},
            {L"Add", 0xE710},           {L"Close", 0xE711},
            {L"More", 0xE712},          {L"Settings", 0xE713},
            {L"Video", 0xE714},         {L"Mail", 0xE715},
            {L"People", 0xE716},        {L"Pin", 0xE718},
            {L"Link", 0xE71B},          {L"Details", 0xE71D},
            {L"Search", 0xE721},        {L"Camera", 0xE722},
            {L"Attach", 0xE723},        {L"Refresh", 0xE72C},
            {L"Share", 0xE72D},         {L"Lock", 0xE72E},
            {L"Star", 0xE734},          {L"Star filled", 0xE735},
            {L"Print", 0xE749},         {L"Delete", 0xE74D},
            {L"Mute", 0xE74F},          {L"Volume", 0xE767},
            {L"Play", 0xE768},          {L"Pause", 0xE769},
            {L"Chevron left", 0xE76B},  {L"Chevron right", 0xE76C},
            {L"Output", 0xE772},        {L"Globe", 0xE774},
            {L"Contact", 0xE77B},       {L"Unlock", 0xE785},
            {L"Calendar", 0xE787},      {L"Eye", 0xE7B3},
            {L"Warning", 0xE7BA},       {L"Flag", 0xE7C1},
            {L"Document", 0xE7C3},      {L"Message", 0xE7E7},
            {L"Laptop", 0xE7F8},        {L"Grid", 0xE80A},
            {L"Home", 0xE80F},          {L"Recent", 0xE81C},
            {L"Clock", 0xE823},         {L"Battery charging full", 0xE83E},
            {L"Battery full", 0xE83F},  {L"Cloud", 0xE753},
            {L"Battery empty", 0xE850}, {L"Battery charging 0", 0xE85A},
            {L"Wifi off", 0xE871},      {L"Wifi 1", 0xE872},
            {L"Wifi 2", 0xE873},        {L"Wifi 3", 0xE874},
            {L"Sync", 0xE895},          {L"Download", 0xE896},
            {L"Upload", 0xE898},        {L"List details", 0xE8A4},
            {L"View all", 0xE8A9},      {L"Folder", 0xE8B7},
            {L"Calculator", 0xE8EF},    {L"Stopwatch", 0xE916},
            {L"Clock alt", 0xE917},     {L"Info", 0xE946},
            {L"Sliders", 0xE9E9},       {L"Gears", 0xE9F5},
            {L"List", 0xEA37},          {L"Bell", 0xEA8F},
            {L"Lightbulb", 0xEA80},     {L"Microphone", 0xE720},
            {L"Full screen", 0xE740},   {L"Back", 0xE72B},
            {L"Cancel", 0xE894},
        };
        for (int level = 1; level <= 9; ++level) {
            list.push_back(
                {L"Battery " + std::to_wstring(level), static_cast<wchar_t>(0xE850 + level)});
            list.push_back({L"Battery charging " + std::to_wstring(level),
                            static_cast<wchar_t>(0xE85A + level)});
            list.push_back(
                {L"Battery saver " + std::to_wstring(level), static_cast<wchar_t>(0xE863 + level)});
        }
        return list;
    }();
    return entries;
}

std::vector<const GlyphEntry*> filtered_glyphs(const std::wstring& query) {
    std::vector<const GlyphEntry*> out;
    std::wstring needle = lower_wide(query);
    while (!needle.empty() && needle.front() == L' ') {
        needle.erase(needle.begin());
    }
    while (!needle.empty() && needle.back() == L' ') {
        needle.pop_back();
    }
    for (const GlyphEntry& entry : glyph_entries()) {
        if (needle.empty() || lower_wide(entry.name).find(needle) != std::wstring::npos ||
            lower_wide(glyph_hex(entry.glyph)).find(needle) != std::wstring::npos) {
            out.push_back(&entry);
        }
    }
    return out;
}

/// Parse a hex codepoint like "E83F", "U+E83F" or "0xE83F". Returns 0 when invalid.
wchar_t parse_hex_glyph(const std::wstring& text) {
    std::wstring digits = text;
    while (!digits.empty() && digits.front() == L' ') {
        digits.erase(digits.begin());
    }
    while (!digits.empty() && digits.back() == L' ') {
        digits.pop_back();
    }
    std::wstring lower = lower_wide(digits);
    if (lower.rfind(L"u+", 0) == 0) {
        digits = digits.substr(2);
    } else if (lower.rfind(L"0x", 0) == 0) {
        digits = digits.substr(2);
    }
    if (digits.empty() || digits.size() > 5) {
        return 0;
    }
    unsigned value = 0;
    for (const wchar_t ch : digits) {
        unsigned digit = 0;
        if (ch >= L'0' && ch <= L'9') {
            digit = static_cast<unsigned>(ch - L'0');
        } else if (ch >= L'a' && ch <= L'f') {
            digit = static_cast<unsigned>(ch - L'a' + 10);
        } else if (ch >= L'A' && ch <= L'F') {
            digit = static_cast<unsigned>(ch - L'A' + 10);
        } else {
            return 0;
        }
        value = value * 16 + digit;
    }
    if (value < 0xE000 || value > 0xF8FF) {
        return 0;
    }
    return static_cast<wchar_t>(value);
}

constexpr int kGlyphColumns = 6;
constexpr float kGlyphCellHeight = 58.0f;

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
    picker_open_ = false;
    picker_search_.clear();
    picker_hex_.clear();
    picker_scroll_ = 0;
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
    case EditField::GlyphSearch:
        picker_search_ = buffer;
        picker_scroll_ = 0;
        break;
    case EditField::GlyphHex:
        picker_hex_ = buffer;
        if (parse_hex_glyph(picker_hex_) != 0) {
            apply_hex_override();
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
    if (!in_preview_ && !in_picker_) {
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

void SettingsWindow::draw_plain_field(RenderCtx& ctx, const island::ui::RectF& rect,
                                      EditField field, const std::wstring& value,
                                      const std::wstring& placeholder) {
    const bool active = editing_ == field;
    ctx.r.fill_squircle(rect, ctx.theme.radius.control, ctx.theme.squircle_exponent,
                        with_alpha(ctx.colors.surface, active ? 0.95f : 0.72f));
    ctx.r.fill_squircle(island::ui::RectF{rect.left, rect.top, rect.right, rect.top + 1.0f}, 0.5f,
                        ctx.theme.squircle_exponent, with_alpha(ctx.colors.separator, 0.9f));
    if (active) {
        ctx.r.fill_squircle(
            island::ui::RectF{rect.left + 8.0f, rect.bottom - 1.5f, rect.right - 8.0f, rect.bottom},
            0.75f, ctx.theme.squircle_exponent, ctx.colors.accent);
    }
    const std::wstring shown = active ? edit_buffer_ : value;
    if (shown.empty()) {
        ctx.r.draw_text(
            placeholder,
            island::ui::RectF{rect.left + 10.0f, rect.top, rect.right - 10.0f, rect.bottom},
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
    add_hit(rect, [this, field, value, rect] {
        if (editing_ != field) {
            editing_ = field;
            edit_buffer_ = value;
            edit_target_.clear();
        }
        edit_field_rect_ = rect;
    });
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
    // Native window frame: the title bar and close button come from Windows. The page name
    // is still shown at the left of the tab strip area via the window title set by the App.
    (void)ctx;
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
    } else if (!ctx.data.preview_message.empty()) {
        ctx.r.draw_text(ctx.data.preview_message, preview_content_,
                        ctx.theme.typography.caption_size, ctx.theme.typography.weight,
                        ctx.colors.text_muted, island::ui::TextAlign::Center);
    }
    in_preview_ = false;
    // Read-only live preview: element editing lives in the Components cards.
    content_top_ = tray.bottom + 10.0f;
}

void SettingsWindow::render_components(RenderCtx& ctx) {
    draw_section(ctx, L"Components",
                 L"Built-in components are part of the app. Each card turns a component on or "
                 L"off, sets how its element shows on the line, overrides its icons and changes "
                 L"its options. Changes apply at once to island, pill and bar.");
    for (const ComponentView& component : ctx.data.components) {
        render_component_card(ctx, component);
    }

    draw_section(ctx, L"Layout",
                 L"Separators and the reset apply to the active mode. Element order and "
                 L"visibility live in the component cards.");
    draw_button(ctx, ctx.left, ctx.y, 132.0f, L"Add separator", false, [this] {
        if (actions_.add_separator_after) {
            actions_.add_separator_after("");
        }
    });
    ctx.y += 36.0f;
    for (const std::string& separator : ctx.data.layout_separators) {
        const float row_top = ctx.y;
        draw_row_text(ctx, ctx.left, row_top, ctx.right - ctx.left - 90.0f, L"Separator",
                      to_wide(separator));
        const std::string id = separator;
        draw_small_button(ctx, ctx.right - 78.0f, row_top + 8.0f, 74.0f, 24.0f, L"Remove", false,
                          true, [this, id] {
                              if (actions_.remove_separator) {
                                  actions_.remove_separator(id);
                              }
                          });
        ctx.y += 44.0f;
    }
    draw_button(ctx, ctx.left, ctx.y, 150.0f, L"Reset layout", false, [this] {
        if (actions_.reset_layout) {
            actions_.reset_layout();
        }
    });
    ctx.y += 40.0f;
    draw_small(ctx, ctx.left, ctx.y, ctx.right - ctx.left,
               L"Notifications: replacement is not set up yet (arrives with M6).",
               ctx.colors.text_muted);
    ctx.y += 30.0f;
}

void SettingsWindow::render_component_card(RenderCtx& ctx, const ComponentView& component) {
    const float card_left = ctx.left;
    const float card_right = ctx.right;
    const float pad = 14.0f;
    const float x0 = card_left + pad;
    const float x1 = card_right - pad;
    const std::size_t state_count = std::max<std::size_t>(1, component.icon_states.size());
    const bool has_options = !component.options.empty();
    float height = 10.0f + 32.0f;
    if (component.has_slot) {
        height += 34.0f + 34.0f + 8.0f;
    }
    height += 8.0f + 20.0f + static_cast<float>(state_count) * 32.0f + 4.0f;
    if (has_options) {
        height += 8.0f + 20.0f + static_cast<float>(component.options.size()) * 32.0f + 4.0f;
    }
    height += 34.0f + 10.0f;
    const float card_top = ctx.y;
    ctx.r.fill_squircle(island::ui::RectF{card_left, card_top, card_right, card_top + height},
                        ctx.theme.radius.card, ctx.theme.squircle_exponent,
                        with_alpha(ctx.colors.surface_raised, component.enabled ? 0.55f : 0.30f));
    const std::string id = component.id;
    ctx.r.draw_text(to_wide(component.title),
                    island::ui::RectF{x0, card_top + 8.0f, x1 - 90.0f, card_top + 34.0f},
                    ctx.theme.typography.body_size + 1.0f, ctx.theme.typography.title_weight,
                    component.enabled ? ctx.colors.text : ctx.colors.text_muted);
    draw_toggle(ctx, x1 - 86.0f, card_top + 12.0f, component.enabled,
                [this, id, enabled = component.enabled] {
                    if (actions_.set_component_enabled) {
                        actions_.set_component_enabled(id, !enabled);
                    }
                });
    float y = card_top + 10.0f + 32.0f;

    if (component.has_slot) {
        ctx.r.draw_text(L"Show on line", island::ui::RectF{x0, y + 2.0f, x0 + 96.0f, y + 28.0f},
                        ctx.theme.typography.caption_size, ctx.theme.typography.weight,
                        ctx.colors.text);
        draw_toggle(ctx, x0 + 104.0f, y + 4.0f, component.shown,
                    [this, id, shown = component.shown] {
                        if (actions_.set_element_hidden) {
                            actions_.set_element_hidden(id, shown);
                        }
                    });
        const float seg_width = 252.0f;
        const int mode_index =
            component.label_mode == "icon" ? 0 : (component.label_mode == "text" ? 1 : 2);
        draw_segmented(ctx, x1 - seg_width, y + 1.0f, seg_width, {L"Icon", L"Text", L"Icon + text"},
                       mode_index, [this, id](int index) {
                           if (actions_.set_element_label_mode) {
                               actions_.set_element_label_mode(id, index == 0   ? "icon"
                                                                   : index == 1 ? "text"
                                                                                : "both");
                           }
                       });
        y += 34.0f;

        ctx.r.draw_text(L"Order", island::ui::RectF{x0, y + 2.0f, x0 + 48.0f, y + 28.0f},
                        ctx.theme.typography.caption_size, ctx.theme.typography.weight,
                        ctx.colors.text);
        draw_small_button(ctx, x0 + 52.0f, y + 2.0f, 30.0f, 26.0f, L"\u2191", false,
                          component.can_move_up, [this, id] {
                              if (actions_.move_element_step) {
                                  actions_.move_element_step(id, -1);
                              }
                          });
        draw_small_button(ctx, x0 + 86.0f, y + 2.0f, 30.0f, 26.0f, L"\u2193", false,
                          component.can_move_down, [this, id] {
                              if (actions_.move_element_step) {
                                  actions_.move_element_step(id, 1);
                              }
                          });
        ctx.r.draw_text(
            L"Minimum width", island::ui::RectF{x0 + 150.0f, y + 2.0f, x0 + 300.0f, y + 28.0f},
            ctx.theme.typography.caption_size, ctx.theme.typography.weight, ctx.colors.text);
        int width_step = 0;
        for (int i = 0; i < static_cast<int>(std::size(kWidthSteps)); ++i) {
            if (component.min_width >= kWidthSteps[i] - 0.5f) {
                width_step = i;
            }
        }
        const int next_step = (width_step + 1) % static_cast<int>(std::size(kWidthSteps));
        const float next_width = kWidthSteps[next_step];
        const std::wstring width_label =
            component.min_width <= 0.5f ? L"Auto" : px_label(component.min_width);
        draw_small_button(ctx, x0 + 252.0f, y + 2.0f, 92.0f, 26.0f, width_label, false, true,
                          [this, id, next_width] {
                              if (actions_.set_element_min_width) {
                                  actions_.set_element_min_width(id, next_width);
                              }
                          });
        y += 34.0f + 8.0f;
    }

    auto draw_state_row = [&](const ElementStateView& state) {
        const std::wstring shown_glyph =
            state.override_glyph.empty() ? state.glyph : state.override_glyph;
        ctx.r.draw_text(state.label, island::ui::RectF{x0 + 8.0f, y + 2.0f, x0 + 196.0f, y + 28.0f},
                        ctx.theme.typography.caption_size, ctx.theme.typography.weight,
                        ctx.colors.text);
        const island::ui::RectF glyph_box{x0 + 200.0f, y + 2.0f, x0 + 230.0f, y + 30.0f};
        ctx.r.fill_squircle(glyph_box, ctx.theme.radius.control, ctx.theme.squircle_exponent,
                            with_alpha(ctx.colors.surface, 0.8f));
        if (!shown_glyph.empty()) {
            ctx.r.draw_symbol(shown_glyph, glyph_box, 15.0f, ctx.colors.text);
        }
        if (!state.override_glyph.empty() && !shown_glyph.empty()) {
            ctx.r.draw_text(glyph_hex(shown_glyph[0]),
                            island::ui::RectF{x0 + 236.0f, y + 2.0f, x0 + 304.0f, y + 28.0f},
                            ctx.theme.typography.caption_size - 1.0f, ctx.theme.typography.weight,
                            ctx.colors.text_muted);
        }
        draw_small_button(ctx, x0 + 308.0f, y + 3.0f, 78.0f, 24.0f, L"Override", false, true,
                          [this, id, title = component.title, state] {
                              open_picker(id, to_wide(title), state);
                              if (actions_.request_redraw) {
                                  actions_.request_redraw();
                              }
                          });
        if (!state.override_glyph.empty()) {
            draw_small_button(ctx, x0 + 392.0f, y + 3.0f, 56.0f, 24.0f, L"Reset", false, true,
                              [this, id, key = state.state] {
                                  if (actions_.set_element_icon_override) {
                                      actions_.set_element_icon_override(id, key, "");
                                  }
                              });
        }
        y += 32.0f;
    };
    draw_small(ctx, x0, y, 200.0f, L"Icons", ctx.colors.text_muted);
    y += 20.0f;
    if (component.icon_states.empty()) {
        ElementStateView fallback;
        fallback.state = "default";
        fallback.label = L"Default";
        draw_state_row(fallback);
    } else {
        for (const ElementStateView& state : component.icon_states) {
            draw_state_row(state);
        }
    }
    y += 4.0f;

    if (has_options) {
        draw_small(ctx, x0, y, 200.0f, L"Options", ctx.colors.text_muted);
        y += 20.0f;
        for (const ComponentOptionView& option : component.options) {
            ctx.r.draw_text(to_wide(option.label),
                            island::ui::RectF{x0 + 8.0f, y + 2.0f, x0 + 268.0f, y + 28.0f},
                            ctx.theme.typography.caption_size, ctx.theme.typography.weight,
                            ctx.colors.text);
            std::size_t index = 0;
            for (std::size_t i = 0; i < option.choices.size(); ++i) {
                if (option.choices[i] == option.value) {
                    index = i;
                    break;
                }
            }
            std::wstring display = to_wide(option.value);
            if (option.key == "units") {
                display = option.value == "f" ? L"\u00B0F" : L"\u00B0C";
            } else if (option.value == "on") {
                display = L"On";
            } else if (option.value == "off") {
                display = L"Off";
            }
            const std::wstring label = to_wide(option.label) + L": " + display;
            const std::string next = option.choices.empty()
                                         ? std::string()
                                         : option.choices[(index + 1) % option.choices.size()];
            draw_small_button(ctx, x0 + 276.0f, y + 3.0f, 240.0f, 26.0f, label, false, true,
                              [this, opt = option, next] {
                                  if (actions_.set_component_option && !next.empty()) {
                                      actions_.set_component_option(opt.component, opt.key, next);
                                  }
                              });
            y += 32.0f;
        }
        y += 4.0f;
    }

    draw_small_button(ctx, x0, y, 140.0f, 26.0f, L"Reset component", false, true, [this, id] {
        if (actions_.reset_component) {
            actions_.reset_component(id);
        }
    });
    ctx.y = card_top + height + 10.0f;
}

island::ui::RectF SettingsWindow::picker_panel_rect(float width, float height) const {
    const float w = std::min(560.0f, std::max(360.0f, width - 80.0f));
    const float h = std::min(490.0f, std::max(320.0f, height - 80.0f));
    const float left = (width - w) * 0.5f;
    const float top = (height - h) * 0.5f;
    return island::ui::RectF{left, top, left + w, top + h};
}

island::ui::RectF SettingsWindow::picker_grid_rect(float width, float height) const {
    const island::ui::RectF panel = picker_panel_rect(width, height);
    return island::ui::RectF{panel.left + 18.0f, panel.top + 150.0f, panel.right - 18.0f,
                             panel.bottom - 16.0f};
}

void SettingsWindow::open_picker(const std::string& component, const std::wstring& component_title,
                                 const ElementStateView& state) {
    picker_open_ = true;
    picker_component_ = component;
    picker_component_title_ = component_title;
    picker_state_ = state.state;
    picker_state_label_ = state.label;
    picker_search_.clear();
    picker_hex_.clear();
    picker_scroll_ = 0;
    editing_ = EditField::GlyphSearch;
    edit_buffer_.clear();
    edit_target_.clear();
}

void SettingsWindow::close_picker() {
    picker_open_ = false;
    picker_search_.clear();
    picker_hex_.clear();
    picker_scroll_ = 0;
    cancel_edit();
}

bool SettingsWindow::apply_hex_override() {
    const wchar_t glyph = parse_hex_glyph(picker_hex_);
    if (glyph == 0) {
        return false;
    }
    if (actions_.set_element_icon_override) {
        const wchar_t text[2] = {glyph, 0};
        actions_.set_element_icon_override(picker_component_, picker_state_,
                                           island::core::wide_to_utf8(text));
    }
    close_picker();
    return true;
}

void SettingsWindow::render_glyph_picker(RenderCtx& ctx) {
    hits_.clear();
    preview_hits_.clear();
    hidden_hits_.clear();
    in_picker_ = true;
    const island::ui::RectF panel = picker_panel_rect(width_, height_);
    ctx.r.fill_squircle(island::ui::RectF{0.0f, 0.0f, width_, height_}, 0.0f,
                        ctx.theme.squircle_exponent, island::core::Color{0.0f, 0.0f, 0.0f, 0.45f});
    ctx.r.fill_squircle(panel, ctx.theme.radius.panel, ctx.theme.squircle_exponent,
                        ctx.colors.separator);
    ctx.r.fill_squircle(panel.inset(1.0f), std::max(0.0f, ctx.theme.radius.panel - 1.0f),
                        ctx.theme.squircle_exponent, ctx.colors.surface);
    add_hit(island::ui::RectF{0.0f, 0.0f, width_, height_}, [this] {
        close_picker();
        if (actions_.request_redraw) {
            actions_.request_redraw();
        }
    });
    add_hit(panel, [] {});

    ctx.r.draw_text(L"Choose icon",
                    island::ui::RectF{panel.left + 18.0f, panel.top + 12.0f, panel.right - 18.0f,
                                      panel.top + 36.0f},
                    ctx.theme.typography.body_size + 2.0f, ctx.theme.typography.title_weight,
                    ctx.colors.text);
    const std::wstring subtitle = picker_component_title_ + L"  \u00B7  " + picker_state_label_;
    ctx.r.draw_text(subtitle,
                    island::ui::RectF{panel.left + 18.0f, panel.top + 34.0f, panel.right - 18.0f,
                                      panel.top + 54.0f},
                    ctx.theme.typography.caption_size - 1.0f, ctx.theme.typography.weight,
                    ctx.colors.text_muted);

    const float field_left = panel.left + 18.0f;
    const float field_right = panel.right - 18.0f;
    draw_plain_field(
        ctx, island::ui::RectF{field_left, panel.top + 62.0f, field_right, panel.top + 94.0f},
        EditField::GlyphSearch, picker_search_, L"Search glyphs by name or U+ code");
    const island::ui::RectF hex_rect{field_left, panel.top + 102.0f, field_left + 190.0f,
                                     panel.top + 134.0f};
    draw_plain_field(ctx, hex_rect, EditField::GlyphHex, picker_hex_, L"U+E83F");
    const wchar_t preview =
        parse_hex_glyph(editing_ == EditField::GlyphHex ? edit_buffer_ : picker_hex_);
    const island::ui::RectF preview_box{hex_rect.right + 8.0f, panel.top + 102.0f,
                                        hex_rect.right + 42.0f, panel.top + 134.0f};
    ctx.r.fill_squircle(preview_box, ctx.theme.radius.control, ctx.theme.squircle_exponent,
                        with_alpha(ctx.colors.surface_raised, 0.9f));
    if (preview != 0) {
        const wchar_t text[2] = {preview, 0};
        ctx.r.draw_symbol(text, preview_box, 16.0f, ctx.colors.text);
    }
    const bool hex_valid = preview != 0;
    draw_small_button(ctx, hex_rect.right + 50.0f, panel.top + 102.0f, 64.0f, 32.0f, L"Use", true,
                      hex_valid, [this] {
                          if (!apply_hex_override()) {
                              return;
                          }
                          if (actions_.request_redraw) {
                              actions_.request_redraw();
                          }
                      });
    draw_small_button(ctx, hex_rect.right + 120.0f, panel.top + 102.0f, 72.0f, 32.0f, L"Reset",
                      false, true, [this] {
                          if (actions_.set_element_icon_override) {
                              actions_.set_element_icon_override(picker_component_, picker_state_,
                                                                 "");
                          }
                          close_picker();
                          if (actions_.request_redraw) {
                              actions_.request_redraw();
                          }
                      });
    draw_small_button(ctx, panel.right - 18.0f - 72.0f, panel.top + 102.0f, 72.0f, 32.0f, L"Cancel",
                      false, true, [this] {
                          close_picker();
                          if (actions_.request_redraw) {
                              actions_.request_redraw();
                          }
                      });

    const island::ui::RectF grid = picker_grid_rect(width_, height_);
    const std::vector<const GlyphEntry*> glyphs = filtered_glyphs(picker_search_);
    picker_filtered_count_ = static_cast<int>(glyphs.size());
    const float col_width = grid.width() / static_cast<float>(kGlyphColumns);
    const int visible_rows = std::max(1, static_cast<int>(grid.height() / kGlyphCellHeight));
    const int total_rows = static_cast<int>((glyphs.size() + kGlyphColumns - 1) / kGlyphColumns);
    const int max_scroll = std::max(0, total_rows - visible_rows);
    picker_scroll_ = std::clamp(picker_scroll_, 0, max_scroll);
    ctx.r.push_clip(grid);
    if (glyphs.empty()) {
        ctx.r.draw_text(L"No glyphs match", grid, ctx.theme.typography.caption_size,
                        ctx.theme.typography.weight, ctx.colors.text_muted,
                        island::ui::TextAlign::Center);
    }
    for (int i = picker_scroll_ * kGlyphColumns; i < static_cast<int>(glyphs.size()); ++i) {
        const int row = i / kGlyphColumns - picker_scroll_;
        if (row >= visible_rows) {
            break;
        }
        const int col = i % kGlyphColumns;
        const float left = grid.left + static_cast<float>(col) * col_width;
        const float top = grid.top + static_cast<float>(row) * kGlyphCellHeight;
        const island::ui::RectF cell{left + 2.0f, top + 2.0f, left + col_width - 2.0f,
                                     top + kGlyphCellHeight - 2.0f};
        ctx.r.fill_squircle(cell, ctx.theme.radius.control, ctx.theme.squircle_exponent,
                            with_alpha(ctx.colors.surface_raised, 0.75f));
        const GlyphEntry& entry = *glyphs[static_cast<std::size_t>(i)];
        const wchar_t text[2] = {entry.glyph, 0};
        ctx.r.draw_symbol(
            text, island::ui::RectF{cell.left, cell.top + 2.0f, cell.right, cell.top + 34.0f},
            20.0f, ctx.colors.text);
        ctx.r.draw_text(
            entry.name,
            island::ui::RectF{cell.left + 2.0f, cell.top + 32.0f, cell.right - 2.0f, cell.bottom},
            ctx.theme.typography.caption_size - 2.0f, ctx.theme.typography.weight,
            ctx.colors.text_muted, island::ui::TextAlign::Center);
        const wchar_t chosen = entry.glyph;
        add_hit(cell, [this, chosen] {
            if (actions_.set_element_icon_override) {
                const wchar_t glyph_text[2] = {chosen, 0};
                actions_.set_element_icon_override(picker_component_, picker_state_,
                                                   island::core::wide_to_utf8(glyph_text));
            }
            close_picker();
            if (actions_.request_redraw) {
                actions_.request_redraw();
            }
        });
    }
    ctx.r.pop_clip();
    if (max_scroll > 0) {
        const float track_height = grid.height();
        const float thumb_height = std::max(24.0f, track_height * static_cast<float>(visible_rows) /
                                                       static_cast<float>(total_rows));
        const float thumb_top =
            grid.top + (track_height - thumb_height) *
                           (static_cast<float>(picker_scroll_) / static_cast<float>(max_scroll));
        ctx.r.fill_squircle(island::ui::RectF{panel.right - 10.0f, thumb_top, panel.right - 6.0f,
                                              thumb_top + thumb_height},
                            2.0f, ctx.theme.squircle_exponent,
                            with_alpha(ctx.colors.text_muted, 0.5f));
    }
    in_picker_ = false;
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

    draw_small(ctx, ctx.left, ctx.y, ctx.right - ctx.left,
               L"Element order, visibility, label mode and icon overrides live in Settings > "
               L"Components. This preview is read-only.",
               ctx.colors.text_muted, true);
    ctx.y += 34.0f;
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
    renderer.fill_squircle(panel, 0.0f, exponent, colors.surface);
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
    if (picker_open_) {
        render_glyph_picker(ctx);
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
    (void)x;
    (void)y;
    return false;
}

void SettingsWindow::on_mouse_up(float x, float y) {
    (void)x;
    (void)y;
    slider_drag_.clear();
}

void SettingsWindow::on_wheel(float delta, float x, float y) {
    if (delta == 0.0f) {
        return;
    }
    if (picker_open_) {
        const island::ui::RectF grid = picker_grid_rect(width_, height_);
        const int visible_rows = std::max(1, static_cast<int>(grid.height() / kGlyphCellHeight));
        const int count = static_cast<int>(filtered_glyphs(picker_search_).size());
        const int total_rows = (count + kGlyphColumns - 1) / kGlyphColumns;
        const int max_scroll = std::max(0, total_rows - visible_rows);
        picker_scroll_ = std::clamp(picker_scroll_ - static_cast<int>(delta), 0, max_scroll);
        if (actions_.request_redraw) {
            actions_.request_redraw();
        }
        return;
    }
    (void)x;
    (void)y;
    if (max_scroll_ <= 0.0f) {
        return;
    }
    scroll_ = std::clamp(scroll_ - delta * 60.0f, 0.0f, max_scroll_);
    if (actions_.request_redraw) {
        actions_.request_redraw();
    }
}

bool SettingsWindow::on_key(unsigned int vk) {
    if (picker_open_) {
        if (vk == VK_ESCAPE) {
            close_picker();
            return true;
        }
        if (editing_ != EditField::None) {
            if (vk == VK_RETURN) {
                if (editing_ == EditField::GlyphHex) {
                    picker_hex_ = edit_buffer_;
                    if (apply_hex_override()) {
                        return true;
                    }
                    commit_edit();
                    return true;
                }
                commit_edit();
                return true;
            }
            if (vk == VK_BACK) {
                if (!edit_buffer_.empty()) {
                    edit_buffer_.pop_back();
                }
                if (editing_ == EditField::GlyphSearch) {
                    picker_search_ = edit_buffer_;
                    picker_scroll_ = 0;
                } else if (editing_ == EditField::GlyphHex) {
                    picker_hex_ = edit_buffer_;
                }
                return true;
            }
            if (vk == VK_UP || vk == VK_DOWN) {
                const island::ui::RectF grid = picker_grid_rect(width_, height_);
                const int visible_rows =
                    std::max(1, static_cast<int>(grid.height() / kGlyphCellHeight));
                const int count = static_cast<int>(filtered_glyphs(picker_search_).size());
                const int total_rows = (count + kGlyphColumns - 1) / kGlyphColumns;
                const int max_scroll = std::max(0, total_rows - visible_rows);
                picker_scroll_ =
                    std::clamp(picker_scroll_ + (vk == VK_DOWN ? 1 : -1), 0, max_scroll);
                return true;
            }
            return true;
        }
        return true;
    }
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
        if (editing_ == EditField::GlyphHex && picker_open_) {
            picker_hex_ = edit_buffer_;
            apply_hex_override();
            return;
        }
        commit_edit();
        return;
    }
    if (ch == L'\b') {
        if (!edit_buffer_.empty()) {
            edit_buffer_.pop_back();
        }
        if (editing_ == EditField::GlyphSearch) {
            picker_search_ = edit_buffer_;
            picker_scroll_ = 0;
        } else if (editing_ == EditField::GlyphHex) {
            picker_hex_ = edit_buffer_;
        }
        return;
    }
    const std::size_t limit = editing_ == EditField::GlyphHex ? 8u : 64u;
    if (ch >= 32 && edit_buffer_.size() < limit) {
        edit_buffer_.push_back(ch);
        if (editing_ == EditField::GlyphSearch) {
            picker_search_ = edit_buffer_;
            picker_scroll_ = 0;
        } else if (editing_ == EditField::GlyphHex) {
            picker_hex_ = edit_buffer_;
        }
    }
}

} // namespace island::app
