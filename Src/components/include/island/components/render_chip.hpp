#pragma once

#include "island/components/component.hpp"

#include <algorithm>

namespace island::components {

/// True when the slot is too low for two text lines (bar items and similar).
inline bool is_compact(const ui::RectF& rect) {
    return rect.height() < 34.0f;
}

/// Shared compact chip rendering: icon first, value next, muted detail, optional progress bar.
/// Used by components so status items look the same in both modes.
inline void render_chip(ui::Renderer& renderer, const ui::RectF& rect, const ViewStyle& style,
                        const Snapshot& snapshot, bool compact) {
    const core::Theme& theme = style.theme;
    const core::ColorSet& colors = theme.colors(style.dark_variant);
    const float icon_size = compact ? 14.0f : 15.0f;
    const float icon_width = compact ? 18.0f : 20.0f;
    const float pad = ui::harmonic_scaled(theme.spacing.xs, style.dpi / 96.0f);
    const float x = rect.left + pad;
    float content_right = rect.right - pad;
    const bool show_progress = snapshot.progress >= 0.0f;
    const float bottom = show_progress ? rect.bottom - 6.0f * (style.dpi / 96.0f) : rect.bottom;

    if (!snapshot.symbol.empty()) {
        renderer.draw_symbol(snapshot.symbol, ui::RectF{x, rect.top, x + icon_width, bottom},
                             icon_size, colors.text, ui::TextAlign::Center);
    }

    const bool two_lines = !compact && !snapshot.detail.empty() && rect.height() >= 36.0f;
    const float text_left = x + icon_width;
    const float value_size = compact ? theme.typography.caption_size : theme.typography.body_size;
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
            const std::wstring& text =
                compact && !snapshot.compact.empty() ? snapshot.compact : snapshot.value;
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
