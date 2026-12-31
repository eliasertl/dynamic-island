#pragma once

#include "island/core/config.hpp"

#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace island::core {

/// One component slot on a surface. Values are DIPs relative to the surface content area.
/// A right-anchored slot uses x as the distance from the right edge of the surface.
struct LayoutSlot {
    std::string id;
    float x = 0.0f;
    float y = 0.0f;
    float width = 48.0f;
    float height = 24.0f;
    bool anchor_right = false;
    // Minimum width in the packed one-line row (0 = fit to content). Set by edit-mode resize.
    float min_width = 0.0f;
    // Hidden elements stay listed (edit mode and Settings > Menu bar) but leave the row.
    bool hidden = false;
    // Show only the glyph; no text label. The click target stays at least 24 DIP at 100 %.
    bool icon_only = false;
    // Show only the text; no glyph (for example the Clock text-only option).
    bool text_only = false;
    // A spacer between elements. Separators have no component behind them.
    bool separator = false;

    float right() const {
        return x + width;
    }
    float bottom() const {
        return y + height;
    }
};

/// Component layout for one mode (island, pill or bar). Saved as layouts/<mode>.json.
/// Version 5 adds text-only elements plus the Wi-Fi and Bluetooth elements.
struct Layout {
    int version = 4;
    AppMode mode = AppMode::Island;
    std::vector<LayoutSlot> slots;

    // Row options. Defaults equal the look before version 4.
    // Bar: row alignment "left" (default, left items start left and anchored items end right),
    // "center" or "right" (one centred or right-aligned row in layout order).
    std::string row_align = "left";
    // Bar thickness and top/bottom padding in DIPs at 100 %.
    float bar_height = 28.0f;
    float bar_padding = 0.0f;
    // Gap between elements in the row, DIPs at 100 %.
    float row_gap = 4.0f;
    // Icon glyph size and text size in DIPs at 100 % (0 = follow the theme typography).
    float icon_size = 14.0f;
    float text_size = 0.0f;
};

/// Surface grid used by the edit system: cell 24 DIP, gap 4 DIP (both harmonic steps).
inline constexpr float kSurfaceCellSize = 24.0f;
inline constexpr float kSurfaceCellGap = 4.0f;

/// Current layout file version. Older files (1 to 4) migrate by defaults.
inline constexpr int kLayoutFileVersion = 5;

/// True for the supported row alignment values: "left", "center" and "right".
bool row_align_valid(std::string_view text);

/// Bar option ranges (DIPs at 100 %).
inline constexpr float kMinBarHeight = 20.0f;
inline constexpr float kMaxBarHeight = 56.0f;
inline constexpr float kMaxBarPadding = 16.0f;
inline constexpr float kMinRowGap = 0.0f;
inline constexpr float kMaxRowGap = 24.0f;
inline constexpr float kMinIconSize = 8.0f;
inline constexpr float kMaxIconSize = 28.0f;
inline constexpr float kMaxTextSize = 24.0f;

/// Built-in default layout with every M2 component placed.
Layout default_layout(AppMode mode);

struct LayoutResult {
    bool ok = false;
    Layout layout;
    std::string error;
};

/// Parse and validate a layout. Unknown component ids are kept (extensions later) but
/// duplicate ids are rejected. Missing default components are added at their default slot.
/// Version 1 to 3 files migrate with defaults equal to the old look.
LayoutResult parse_layout(std::string_view text, AppMode mode);

/// Load a layout file. On failure out is left unchanged and error explains why.
bool load_layout_file(const std::filesystem::path& file, AppMode mode, Layout& out,
                      std::string& error);

/// Save a layout file, creating parent folders.
bool save_layout_file(const std::filesystem::path& file, const Layout& layout, std::string& error);

/// Find a slot by component id. Returns nullptr when absent.
LayoutSlot* find_slot(Layout& layout, std::string_view id);
const LayoutSlot* find_slot(const Layout& layout, std::string_view id);

/// Snap a value to the surface grid (pitch = cell + gap), never below the origin.
float snap_surface_coordinate(float value, float origin = 0.0f);

/// Move a slot by a delta, snapped to the surface grid. The slot stays inside max_width
/// (for left-anchored slots) and never goes above the top or left edge.
void move_slot(LayoutSlot& slot, float delta_x, float delta_y, float max_width);

/// Resize a slot to a new size, snapped to whole surface cells, at least one cell.
void resize_slot(LayoutSlot& slot, float new_width, float new_height);

/// Sort each anchor group by position and rewrite x to one tidy row (8 DIP side padding,
/// 4 DIP gaps). The order of slots is kept within each group. Hidden slots and separators
/// are ordered with their group.
void arrange_layout_row(Layout& layout);

/// Add a separator slot before the slot at index (or at the end). Returns the new slot id,
/// or an empty string when index is out of range.
std::string insert_separator(Layout& layout, std::size_t before_index, float x);

/// Remove a separator slot by id. Returns false when the slot is not a separator.
bool remove_separator(Layout& layout, std::string_view id);

/// Move a slot to a new index in layout order. Returns true when the order changed.
bool move_slot_order(Layout& layout, std::string_view id, int new_index);

/// True when two layouts have the same slots (id, position, size, anchor, hidden, icon-only,
/// separator) and the same row options.
bool layouts_equal(const Layout& a, const Layout& b);

} // namespace island::core
