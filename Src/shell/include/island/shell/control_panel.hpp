#pragma once

#include "island/ui/shapes.hpp"

#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace island::shell {

/// Grid geometry for the Control Panel flyout: 4 columns of whole cells based on macOS
/// Control Center metrics (D-045); every tile snaps to whole cells.
inline constexpr int kControlPanelColumns = 4;
inline constexpr int kControlPanelRows = 7;
/// Extension widgets grow the grid below the default rows, up to this many rows.
inline constexpr int kControlPanelMaxRows = 12;
inline constexpr float kControlPanelPad = 14.0f;  // DIP panel inset to the grid
inline constexpr float kControlPanelCell = 72.0f; // DIP module cell (macOS Control Center)
inline constexpr float kControlPanelGap = 8.0f;   // DIP gap between modules

/// Current Control Panel layout file version. Version 1 files migrate to the new tile set.
inline constexpr int kControlPanelLayoutVersion = 2;

/// Cell size and gap in DIPs of the flyout grid (kept for the layout helpers and tests).
struct DesktopGrid {
    float cell_size = 64.0f;
    float gap = 8.0f;
};

struct ControlPanelTile {
    std::string id;
    int col = 0;
    int row = 0;
    int w = 1;
    int h = 1;

    int right() const {
        return col + w;
    }
    int bottom() const {
        return row + h;
    }
};

/// Control Panel flyout layout saved as layouts\controlpanel.json.
struct ControlPanelLayout {
    int version = kControlPanelLayoutVersion;
    std::vector<ControlPanelTile> tiles;
};

/// Built-in tiles in the default cells of the Apple Control Center reference:
/// Wi-Fi, Bluetooth and Nearby Sharing pills, Media, Apps and Layout, Dark Mode and Focus,
/// the Display and Sound sliders, then Notes, Timers, Calculator and World clock.
ControlPanelLayout default_control_panel_layout();

/// True for a built-in tile id of the default layout.
bool is_builtin_control_tile(std::string_view id);

struct ControlPanelLayoutResult {
    bool ok = false;
    ControlPanelLayout layout;
    std::string error;
};

/// Parse a layout. Version 1 files migrate to version 2 (new tile ids and sizes; known tiles
/// stay near their old cells when they fit). Invalid files return ok = false.
ControlPanelLayoutResult parse_control_panel_layout(std::string_view json);
bool load_control_panel_layout(const std::filesystem::path& file, ControlPanelLayout& out,
                               std::string& error);
bool save_control_panel_layout(const std::filesystem::path& file, const ControlPanelLayout& layout,
                               std::string& error);
bool control_panel_layouts_equal(const ControlPanelLayout& a, const ControlPanelLayout& b);

const ControlPanelTile* find_control_tile(const ControlPanelLayout& layout, std::string_view id);
ControlPanelTile* find_control_tile(ControlPanelLayout& layout, std::string_view id);

/// True when the two tiles share at least one grid cell.
bool tiles_overlap(const ControlPanelTile& a, const ControlPanelTile& b);

/// True when every tile is inside the grid and overlaps no other tile.
bool control_panel_fits(const ControlPanelLayout& layout);

/// Find a free spot of w x h cells for a tile (row-major, skipping ignore_id's own cells).
bool find_free_control_slot(const ControlPanelLayout& layout, int w, int h,
                            std::string_view ignore_id, int& col, int& row);

/// Append a 1x1 tile for every id not in the layout yet at the first free cell. Returns true
/// when the layout changed.
bool ensure_control_tiles(ControlPanelLayout& layout, const std::vector<std::string>& ids);

/// Move (or add) a tile to a cell. The target snaps into the grid. If another tile already
/// occupies the target, the two tiles swap when the other tile fits at the dragged tile's old
/// origin; otherwise the dragged tile snaps to the nearest free spot of its size.
/// Returns true when the layout changed.
bool move_control_tile(ControlPanelLayout& layout, const std::string& id, int col, int row);

/// Add a tile of w x h cells at the first free spot. Returns false when the grid is full.
bool add_control_tile(ControlPanelLayout& layout, const std::string& id, int w, int h);

/// Remove a tile from the layout. Returns true when it was present.
bool remove_control_tile(ControlPanelLayout& layout, const std::string& id);

/// Resize a tile to w x h cells. The tile stays at its origin when it fits there; otherwise it
/// moves to the nearest free spot of the new size. Returns true when the size changed.
bool resize_control_tile(ControlPanelLayout& layout, const std::string& id, int w, int h);

/// Replace the layout with the defaults (plus any extension ids at free cells).
void reset_control_panel_layout(ControlPanelLayout& layout,
                                const std::vector<std::string>& extension_ids);

/// True when the tile supports more than one size (wide pills 2 x 1 or 4 x 1).
bool control_tile_can_resize(const std::string& id);

/// Tile rectangle in DIPs relative to the flyout window origin.
ui::RectF control_tile_rect(const ControlPanelTile& tile, float origin_x, float origin_y,
                            float cell, float gap);

/// Grid cell under a point in DIPs, clamped to the grid so a tile of w x h cells still fits.
void control_cell_at(float x, float y, float origin_x, float origin_y, float cell, float gap, int w,
                     int h, int& col, int& row);

/// Rows the layout needs: at least the 7 default rows, more when extension tiles sit below.
int control_panel_rows(const ControlPanelLayout& layout);

/// Flyout size in DIPs for a grid cell size and gap (4 columns, 8 DIP padding).
float control_panel_width(float cell, float gap);
float control_panel_height(float cell, float gap, int rows = kControlPanelRows);

} // namespace island::shell
