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

    float right() const {
        return x + width;
    }
    float bottom() const {
        return y + height;
    }
};

/// Component layout for one mode (island or bar). Saved as layouts/<mode>.json.
struct Layout {
    int version = 1;
    AppMode mode = AppMode::Island;
    std::vector<LayoutSlot> slots;
};

/// Surface grid used by the edit system: cell 24 DIP, gap 4 DIP (both harmonic steps).
inline constexpr float kSurfaceCellSize = 24.0f;
inline constexpr float kSurfaceCellGap = 4.0f;

/// Built-in default layout with every M2 component placed.
Layout default_layout(AppMode mode);

struct LayoutResult {
    bool ok = false;
    Layout layout;
    std::string error;
};

/// Parse and validate a layout. Unknown component ids are kept (extensions later) but
/// duplicate ids are rejected. Missing default components are added at their default slot.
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
/// 4 DIP gaps). The order of slots is kept within each group.
void arrange_layout_row(Layout& layout);

/// True when two layouts have the same slots (id, position, size, anchor).
bool layouts_equal(const Layout& a, const Layout& b);

} // namespace island::core
