#pragma once

#include "island/components/component.hpp"

#include "island/core/text.hpp"

#include <algorithm>

namespace island::components {

/// True when the slot is too low for two text lines (bar items and similar).
inline bool is_compact(const ui::RectF& rect) {
    return rect.height() < 34.0f;
}

/// Text a chip shows in compact (one line) form.
inline std::wstring chip_label(const Snapshot& snapshot, bool compact) {
    return compact && !snapshot.compact.empty() ? snapshot.compact : snapshot.value;
}

/// Glyph for a snapshot: a per-state override when set, otherwise the snapshot's own glyph.
inline std::wstring chip_symbol(const Snapshot& snapshot, const ViewStyle& style) {
    if (style.icon_overrides == nullptr) {
        return snapshot.symbol;
    }
    const std::string key =
        snapshot.state.empty() ? std::string("default") : core::wide_to_utf8(snapshot.state);
    const auto it = style.icon_overrides->find(key);
    if (it != style.icon_overrides->end() && !it->second.empty()) {
        return core::utf8_to_wide(it->second);
    }
    return snapshot.symbol;
}

/// Compact glyph size in DIPs: the row option when set, otherwise the theme default (14).
inline float chip_icon_size(const ViewStyle& style) {
    return style.icon_size > 0.0f ? style.icon_size : 14.0f;
}

/// Compact text size in DIPs: the row option when set, otherwise the theme caption size.
inline float chip_text_size(const ViewStyle& style) {
    return style.text_size > 0.0f ? style.text_size : style.theme.typography.caption_size;
}

/// Natural width of a compact chip: padding, icon slot, text, padding and 1 DIP slack for the
/// text layout. Used to pack the one-line row so every gap between items is the same.
/// Icon-only chips keep a 24 DIP minimum target at 100 %.
inline float chip_width(ui::Renderer& renderer, const Snapshot& snapshot, bool compact,
                        const ViewStyle& style) {
    const core::Theme& theme = style.theme;
    if (compact && style.icon_only) {
        const float pad = ui::harmonic_scaled(theme.spacing.xs, style.dpi / 96.0f);
        return std::max(24.0f, pad * 2.0f + chip_icon_size(style) + 4.0f);
    }
    const float icon_width =
        (compact && style.text_only) ? 0.0f : (compact ? chip_icon_size(style) + 4.0f : 20.0f);
    const float pad = ui::harmonic_scaled(theme.spacing.xs, style.dpi / 96.0f);
    const float value_size = compact ? chip_text_size(style) : theme.typography.body_size;
    const int weight = compact ? theme.typography.weight : theme.typography.title_weight;
    const std::wstring text = chip_label(snapshot, compact);
    const float text_width = renderer.measure_text(text, value_size, weight);
    return pad + icon_width + text_width + pad + 1.0f;
}

/// Shared compact chip rendering: icon first, value next, muted detail, optional progress bar.
/// Used by components so status items look the same in both modes. Icon-only chips show just
/// the centred glyph (the row already enforces the 24 DIP target).
inline void render_chip(ui::Renderer& renderer, const ui::RectF& rect, const ViewStyle& style,
                        const Snapshot& snapshot, bool compact) {
    const core::Theme& theme = style.theme;
    const core::ColorSet& colors = theme.colors(style.dark_variant);
    const float icon_size = compact ? chip_icon_size(style) : 15.0f;
    const float icon_width = compact ? icon_size + 4.0f : 20.0f;
    const float pad = ui::harmonic_scaled(theme.spacing.xs, style.dpi / 96.0f);
    const float x = rect.left + pad;
    const float content_right = rect.right - pad;
    const bool show_progress = snapshot.progress >= 0.0f;
    const float bottom = show_progress ? rect.bottom - 6.0f * (style.dpi / 96.0f) : rect.bottom;

    const std::wstring symbol = chip_symbol(snapshot, style);
    const core::Color ink = snapshot.dim ? colors.text_muted : colors.text;
    if (compact && style.icon_only) {
        if (!symbol.empty()) {
            renderer.draw_symbol(symbol, ui::RectF{rect.left, rect.top, rect.right, bottom},
                                 icon_size, ink, ui::TextAlign::Center);
        }
        return;
    }

    if (!symbol.empty() && !(compact && style.text_only)) {
        renderer.draw_symbol(symbol, ui::RectF{x, rect.top, x + icon_width, bottom}, icon_size, ink,
                             ui::TextAlign::Center);
    }

    const bool two_lines = !compact && !snapshot.detail.empty() && rect.height() >= 36.0f;
    const float text_left = x + icon_width;
    const float value_size = compact ? chip_text_size(style) : theme.typography.body_size;
    if (text_left < content_right) {
        if (two_lines) {
            const float half = (rect.height()) * 0.5f;
            renderer.draw_text(
                snapshot.value,
                ui::RectF{text_left, rect.top, content_right, rect.top + half + 2.0f}, value_size,
                theme.typography.title_weight, colors.text);
            renderer.draw_text(snapshot.detail,
                               ui::RectF{text_left, rect.top + half - 2.0f, content_right,
                                         rect.bottom - (show_progress ? 5.0f : 0.0f)},
                               theme.typography.caption_size, theme.typography.weight,
                               colors.text_muted);
        } else {
            const std::wstring text = chip_label(snapshot, compact);
            renderer.draw_text(
                text, ui::RectF{text_left, rect.top, content_right, bottom}, value_size,
                compact ? theme.typography.weight : theme.typography.title_weight, colors.text);
        }
    }

    if (show_progress) {
        const float bar_height = 2.0f * (style.dpi / 96.0f);
        const float track_top = rect.bottom - bar_height - 2.0f * (style.dpi / 96.0f);
        const float radius = bar_height * 0.5f;
        renderer.fill_squircle(ui::RectF{x, track_top, rect.right - pad, track_top + bar_height},
                               radius, theme.squircle_exponent, colors.separator);
        const float progress = std::clamp(snapshot.progress, 0.0f, 1.0f);
        const float end = x + (rect.right - pad - x) * progress;
        if (end > x + radius) {
            renderer.fill_squircle(ui::RectF{x, track_top, end, track_top + bar_height}, radius,
                                   theme.squircle_exponent, colors.accent);
        }
    }
}

} // namespace island::components
