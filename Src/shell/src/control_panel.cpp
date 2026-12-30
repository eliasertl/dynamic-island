#include "island/shell/control_panel.hpp"

#include "island/core/paths.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>
#include <fstream>
#include <map>
#include <sstream>

namespace island::shell {
namespace {

using json = nlohmann::json;

ControlPanelTile tile(std::string id, int col, int row, int w, int h) {
    return ControlPanelTile{std::move(id), col, row, w, h};
}

std::string read_file(const std::filesystem::path& file) {
    std::ifstream stream(file, std::ios::binary);
    if (!stream) {
        return {};
    }
    std::ostringstream buffer;
    buffer << stream.rdbuf();
    return buffer.str();
}

// Version 1 tile ids that the redesign dropped (Airplane, Night light, Snipping Tool,
// Camera, Settings).
bool is_removed_v1_tile(const std::string& id) {
    return id == "airplane" || id == "nightlight" || id == "snip" || id == "camera" ||
           id == "settings";
}

// Version 1 tile ids that map onto a version 2 tile.
std::string migrate_v1_id(const std::string& id) {
    if (id == "launcher") {
        return "apps";
    }
    if (id == "clock") {
        return "worldclock";
    }
    if (id == "wifi" || id == "bluetooth" || id == "focus" || id == "darkmode" || id == "media" ||
        id == "display" || id == "sound" || id == "timers" || id == "notes" || id == "calculator") {
        return id;
    }
    return {}; // version 1 tile that no longer exists (airplane, nightlight, snip, camera,
               // settings)
}

// Version 1 files stored tiles at old cells and sizes. Start from the new default layout and
// move each mapped tile to its old cell when the canonical size fits there.
ControlPanelLayout migrate_v1(const std::vector<ControlPanelTile>& old_tiles) {
    ControlPanelLayout layout = default_control_panel_layout();
    const ControlPanelLayout defaults = layout;
    for (const ControlPanelTile& old_tile : old_tiles) {
        const std::string id = migrate_v1_id(old_tile.id);
        if (id.empty()) {
            continue;
        }
        ControlPanelTile* target = find_control_tile(layout, id);
        const ControlPanelTile* canonical = find_control_tile(defaults, id);
        if (target == nullptr || canonical == nullptr) {
            continue;
        }
        const int w = canonical->w;
        const int h = canonical->h;
        const int col = std::clamp(old_tile.col, 0, kControlPanelColumns - w);
        const int row = std::clamp(old_tile.row, 0, kControlPanelMaxRows - h);
        ControlPanelTile candidate{id, col, row, w, h};
        bool blocked = false;
        for (const ControlPanelTile& other : layout.tiles) {
            if (other.id != id && tiles_overlap(candidate, other)) {
                blocked = true;
                break;
            }
        }
        if (!blocked) {
            target->col = col;
            target->row = row;
            target->w = w;
            target->h = h;
        }
    }
    return layout;
}

} // namespace

bool is_builtin_control_tile(std::string_view id) {
    for (const char* known :
         {"wifi", "bluetooth", "nearby", "media", "apps", "layout", "darkmode", "focus", "display",
          "sound", "notes", "timers", "calculator", "worldclock"}) {
        if (id == known) {
            return true;
        }
    }
    return false;
}

ControlPanelLayout default_control_panel_layout() {
    ControlPanelLayout layout;
    layout.version = kControlPanelLayoutVersion;
    layout.tiles = {
        tile("wifi", 0, 0, 2, 1),       tile("bluetooth", 0, 1, 2, 1),  tile("nearby", 0, 2, 2, 1),
        tile("media", 2, 0, 2, 2),      tile("apps", 2, 2, 1, 1),       tile("layout", 3, 2, 1, 1),
        tile("darkmode", 0, 3, 2, 1),   tile("focus", 2, 3, 2, 1),      tile("display", 0, 4, 4, 1),
        tile("sound", 0, 5, 4, 1),      tile("notes", 0, 6, 1, 1),      tile("timers", 1, 6, 1, 1),
        tile("calculator", 2, 6, 1, 1), tile("worldclock", 3, 6, 1, 1),
    };
    return layout;
}

const ControlPanelTile* find_control_tile(const ControlPanelLayout& layout, std::string_view id) {
    for (const ControlPanelTile& item : layout.tiles) {
        if (item.id == id) {
            return &item;
        }
    }
    return nullptr;
}

ControlPanelTile* find_control_tile(ControlPanelLayout& layout, std::string_view id) {
    for (ControlPanelTile& item : layout.tiles) {
        if (item.id == id) {
            return &item;
        }
    }
    return nullptr;
}

bool tiles_overlap(const ControlPanelTile& a, const ControlPanelTile& b) {
    if (a.id == b.id) {
        return false;
    }
    return a.col < b.right() && b.col < a.right() && a.row < b.bottom() && b.row < a.bottom();
}

bool control_panel_fits(const ControlPanelLayout& layout) {
    for (const ControlPanelTile& item : layout.tiles) {
        if (item.col < 0 || item.row < 0 || item.w < 1 || item.h < 1 ||
            item.right() > kControlPanelColumns || item.bottom() > kControlPanelMaxRows) {
            return false;
        }
        for (const ControlPanelTile& other : layout.tiles) {
            if (&other != &item && tiles_overlap(item, other)) {
                return false;
            }
        }
    }
    return true;
}

bool find_free_control_slot(const ControlPanelLayout& layout, int w, int h,
                            std::string_view ignore_id, int& col, int& row) {
    if (w < 1 || h < 1 || w > kControlPanelColumns || h > kControlPanelMaxRows) {
        return false;
    }
    for (int r = 0; r <= kControlPanelMaxRows - h; ++r) {
        for (int c = 0; c <= kControlPanelColumns - w; ++c) {
            ControlPanelTile candidate{"", c, r, w, h};
            bool blocked = false;
            for (const ControlPanelTile& other : layout.tiles) {
                if (other.id == ignore_id) {
                    continue;
                }
                if (tiles_overlap(candidate, other)) {
                    blocked = true;
                    break;
                }
            }
            if (!blocked) {
                col = c;
                row = r;
                return true;
            }
        }
    }
    return false;
}

bool ensure_control_tiles(ControlPanelLayout& layout, const std::vector<std::string>& ids) {
    bool changed = false;
    for (const std::string& id : ids) {
        if (id.empty() || find_control_tile(layout, id) != nullptr) {
            continue;
        }
        int col = 0;
        int row = 0;
        if (!find_free_control_slot(layout, 1, 1, {}, col, row)) {
            break; // grid full; the rest stays in the extension list only
        }
        layout.tiles.push_back(tile(id, col, row, 1, 1));
        changed = true;
    }
    return changed;
}

bool move_control_tile(ControlPanelLayout& layout, const std::string& id, int col, int row) {
    ControlPanelTile* moved = find_control_tile(layout, id);
    if (moved == nullptr) {
        return false;
    }
    col = std::clamp(col, 0, std::max(0, kControlPanelColumns - moved->w));
    row = std::clamp(row, 0, std::max(0, kControlPanelMaxRows - moved->h));
    if (moved->col == col && moved->row == row) {
        return false;
    }
    const int old_col = moved->col;
    const int old_row = moved->row;
    ControlPanelTile target = *moved;
    target.col = col;
    target.row = row;
    // Collect the tiles the dragged tile would cover at the target.
    std::vector<ControlPanelTile*> covered;
    for (ControlPanelTile& other : layout.tiles) {
        if (other.id != id && tiles_overlap(target, other)) {
            covered.push_back(&other);
        }
    }
    if (covered.empty()) {
        moved->col = col;
        moved->row = row;
        return true;
    }
    // Swap with the first covered tile when that tile fits at the old origin.
    ControlPanelTile* swap = covered.front();
    if (covered.size() == 1) {
        ControlPanelTile swapped = *swap;
        const int w = moved->w;
        const int h = moved->h;
        swapped.col = old_col;
        swapped.row = old_row;
        // The swapped tile takes the old origin; clamp so its right/bottom stays in the grid.
        swapped.col = std::clamp(swapped.col, 0, std::max(0, kControlPanelColumns - swapped.w));
        swapped.row = std::clamp(swapped.row, 0, std::max(0, kControlPanelMaxRows - swapped.h));
        bool blocked =
            swapped.right() > kControlPanelColumns || swapped.bottom() > kControlPanelMaxRows;
        for (const ControlPanelTile& other : layout.tiles) {
            if (other.id == id || other.id == swap->id) {
                continue;
            }
            if (tiles_overlap(swapped, other)) {
                blocked = true;
                break;
            }
        }
        // Only swap when the dragged tile keeps its size and the other tile fits the old origin.
        if (!blocked && swapped.w == w && swapped.h == h) {
            moved->col = col;
            moved->row = row;
            swap->col = swapped.col;
            swap->row = swapped.row;
            return true;
        }
    }
    // Otherwise snap to the nearest free spot of the same size.
    int best_col = -1;
    int best_row = -1;
    int best_distance = 0;
    for (int r = 0; r <= kControlPanelMaxRows - moved->h; ++r) {
        for (int c = 0; c <= kControlPanelColumns - moved->w; ++c) {
            if (c == col && r == row) {
                continue;
            }
            ControlPanelTile candidate{id, c, r, moved->w, moved->h};
            bool blocked = false;
            for (const ControlPanelTile& other : layout.tiles) {
                if (other.id != id && tiles_overlap(candidate, other)) {
                    blocked = true;
                    break;
                }
            }
            if (blocked) {
                continue;
            }
            const int distance = (c - col) * (c - col) + (r - row) * (r - row);
            if (best_col < 0 || distance < best_distance) {
                best_col = c;
                best_row = r;
                best_distance = distance;
            }
        }
    }
    if (best_col < 0) {
        return false;
    }
    moved->col = best_col;
    moved->row = best_row;
    return true;
}

bool add_control_tile(ControlPanelLayout& layout, const std::string& id, int w, int h) {
    if (id.empty() || find_control_tile(layout, id) != nullptr) {
        return false;
    }
    w = std::clamp(w, 1, kControlPanelColumns);
    h = std::clamp(h, 1, kControlPanelMaxRows);
    int col = 0;
    int row = 0;
    if (!find_free_control_slot(layout, w, h, {}, col, row)) {
        return false;
    }
    layout.tiles.push_back(tile(id, col, row, w, h));
    return true;
}

bool remove_control_tile(ControlPanelLayout& layout, const std::string& id) {
    for (auto it = layout.tiles.begin(); it != layout.tiles.end(); ++it) {
        if (it->id == id) {
            layout.tiles.erase(it);
            return true;
        }
    }
    return false;
}

bool resize_control_tile(ControlPanelLayout& layout, const std::string& id, int w, int h) {
    ControlPanelTile* target = find_control_tile(layout, id);
    if (target == nullptr) {
        return false;
    }
    w = std::clamp(w, 1, kControlPanelColumns);
    h = std::clamp(h, 1, kControlPanelMaxRows);
    if (target->w == w && target->h == h) {
        return false;
    }
    const int old_col = target->col;
    const int old_row = target->row;
    // Keep the origin when the new size fits there (clamped inside the grid).
    const int col = std::clamp(old_col, 0, kControlPanelColumns - w);
    const int row = std::clamp(old_row, 0, kControlPanelMaxRows - h);
    ControlPanelTile candidate{id, col, row, w, h};
    bool blocked = false;
    for (const ControlPanelTile& other : layout.tiles) {
        if (other.id != id && tiles_overlap(candidate, other)) {
            blocked = true;
            break;
        }
    }
    if (!blocked) {
        target->col = col;
        target->row = row;
        target->w = w;
        target->h = h;
        return true;
    }
    // Find the nearest free spot of the new size.
    int best_col = -1;
    int best_row = -1;
    int best_distance = 0;
    for (int r = 0; r <= kControlPanelMaxRows - h; ++r) {
        for (int c = 0; c <= kControlPanelColumns - w; ++c) {
            ControlPanelTile spot{id, c, r, w, h};
            bool spot_blocked = false;
            for (const ControlPanelTile& other : layout.tiles) {
                if (other.id != id && tiles_overlap(spot, other)) {
                    spot_blocked = true;
                    break;
                }
            }
            if (spot_blocked) {
                continue;
            }
            const int distance = (c - old_col) * (c - old_col) + (r - old_row) * (r - old_row);
            if (best_col < 0 || distance < best_distance) {
                best_col = c;
                best_row = r;
                best_distance = distance;
            }
        }
    }
    if (best_col < 0) {
        return false;
    }
    target->col = best_col;
    target->row = best_row;
    target->w = w;
    target->h = h;
    return true;
}

void reset_control_panel_layout(ControlPanelLayout& layout,
                                const std::vector<std::string>& extension_ids) {
    layout = default_control_panel_layout();
    ensure_control_tiles(layout, extension_ids);
}

bool control_tile_can_resize(const std::string& id) {
    return id == "wifi" || id == "bluetooth" || id == "nearby" || id == "darkmode" || id == "focus";
}

ui::RectF control_tile_rect(const ControlPanelTile& tile, float origin_x, float origin_y,
                            float cell, float gap) {
    const float left = origin_x + static_cast<float>(tile.col) * (cell + gap);
    const float top = origin_y + static_cast<float>(tile.row) * (cell + gap);
    const float width = static_cast<float>(tile.w) * cell + static_cast<float>(tile.w - 1) * gap;
    const float height = static_cast<float>(tile.h) * cell + static_cast<float>(tile.h - 1) * gap;
    return ui::RectF{left, top, left + width, top + height};
}

void control_cell_at(float x, float y, float origin_x, float origin_y, float cell, float gap, int w,
                     int h, int& col, int& row) {
    const float pitch = cell + gap;
    col = static_cast<int>(std::lround((x - origin_x) / std::max(1.0f, pitch)));
    row = static_cast<int>(std::lround((y - origin_y) / std::max(1.0f, pitch)));
    col = std::clamp(col, 0, std::max(0, kControlPanelColumns - w));
    row = std::clamp(row, 0, std::max(0, kControlPanelMaxRows - h));
}

int control_panel_rows(const ControlPanelLayout& layout) {
    int rows = kControlPanelRows;
    for (const ControlPanelTile& item : layout.tiles) {
        rows = std::max(rows, item.bottom());
    }
    return std::min(rows, kControlPanelMaxRows);
}

float control_panel_width(float cell, float gap) {
    return kControlPanelPad * 2.0f + static_cast<float>(kControlPanelColumns) * cell +
           static_cast<float>(kControlPanelColumns - 1) * gap;
}

float control_panel_height(float cell, float gap, int rows) {
    rows = std::clamp(rows, 1, kControlPanelMaxRows);
    return kControlPanelPad * 2.0f + static_cast<float>(rows) * cell +
           static_cast<float>(rows - 1) * gap;
}

ControlPanelLayoutResult parse_control_panel_layout(std::string_view text) {
    ControlPanelLayoutResult result;
    const json root = json::parse(text.begin(), text.end(), nullptr, false);
    if (root.is_discarded() || !root.is_object()) {
        result.error = "Control Panel layout is not valid JSON";
        return result;
    }
    int version = kControlPanelLayoutVersion;
    const auto version_it = root.find("version");
    if (version_it != root.end()) {
        if (!version_it->is_number_integer()) {
            result.error = "Control Panel layout version must be an integer";
            return result;
        }
        version = version_it->get<int>();
        if (version < 1 || version > kControlPanelLayoutVersion) {
            result.error = "unsupported Control Panel layout version";
            return result;
        }
    }
    const auto tiles_it = root.find("tiles");
    if (tiles_it == root.end() || !tiles_it->is_array()) {
        result.error = "Control Panel layout needs a 'tiles' array";
        return result;
    }
    std::vector<ControlPanelTile> parsed;
    for (const auto& item : *tiles_it) {
        if (!item.is_object()) {
            result.error = "Control Panel tile must be an object";
            return result;
        }
        ControlPanelTile entry;
        const auto id = item.find("id");
        if (id == item.end() || !id->is_string() || id->get<std::string>().empty()) {
            result.error = "Control Panel tile needs an 'id'";
            return result;
        }
        entry.id = id->get<std::string>();
        auto read_int = [&](const char* key, int& out, int fallback) {
            const auto it = item.find(key);
            if (it == item.end()) {
                out = fallback;
                return;
            }
            if (!it->is_number_integer()) {
                result.error =
                    std::string("Control Panel tile field '") + key + "' must be an integer";
                out = fallback;
                return;
            }
            out = it->get<int>();
        };
        read_int("col", entry.col, 0);
        read_int("row", entry.row, 0);
        read_int("w", entry.w, 1);
        read_int("h", entry.h, 1);
        if (entry.col < 0 || entry.row < 0 || entry.w < 1 || entry.h < 1 ||
            entry.w > kControlPanelColumns || entry.h > kControlPanelMaxRows ||
            entry.right() > kControlPanelColumns || entry.bottom() > kControlPanelMaxRows) {
            result.error = "Control Panel tile '" + entry.id + "' is outside the grid";
            return result;
        }
        for (const ControlPanelTile& other : parsed) {
            if (other.id == entry.id) {
                result.error = "duplicate Control Panel tile '" + entry.id + "'";
                return result;
            }
            if (tiles_overlap(entry, other)) {
                result.error =
                    "Control Panel tiles '" + other.id + "' and '" + entry.id + "' overlap";
                return result;
            }
        }
        parsed.push_back(std::move(entry));
    }

    ControlPanelLayout layout;
    if (version == 1) {
        // Version 1 had a different tile set (no Nearby Sharing, Apps, Layout or World clock;
        // extra Snipping Tool, Camera, Night light, Airplane and Settings tiles).
        layout = migrate_v1(parsed);
        // Extra version 1 tiles that are not built in (extension widgets) keep their spot
        // when it is free in the new layout.
        for (const ControlPanelTile& old_tile : parsed) {
            if (is_removed_v1_tile(old_tile.id) || is_builtin_control_tile(old_tile.id) ||
                !migrate_v1_id(old_tile.id).empty() ||
                find_control_tile(layout, old_tile.id) != nullptr) {
                continue;
            }
            ControlPanelTile candidate{old_tile.id, old_tile.col, old_tile.row, 1, 1};
            bool blocked = false;
            for (const ControlPanelTile& other : layout.tiles) {
                if (tiles_overlap(candidate, other)) {
                    blocked = true;
                    break;
                }
            }
            if (!blocked) {
                layout.tiles.push_back(candidate);
            } else {
                add_control_tile(layout, old_tile.id, 1, 1);
            }
        }
        if (layout.tiles.empty()) {
            layout = default_control_panel_layout();
        }
    } else {
        layout.version = kControlPanelLayoutVersion;
        layout.tiles = std::move(parsed);
        if (layout.tiles.empty()) {
            layout = default_control_panel_layout();
        }
    }
    result.layout = std::move(layout);
    result.ok = true;
    return result;
}

bool load_control_panel_layout(const std::filesystem::path& file, ControlPanelLayout& out,
                               std::string& error) {
    const std::string text = read_file(file);
    if (text.empty()) {
        error = "cannot open '" + island::core::to_utf8(file) + "'";
        return false;
    }
    ControlPanelLayoutResult result = parse_control_panel_layout(text);
    if (!result.ok) {
        error = result.error;
        return false;
    }
    out = std::move(result.layout);
    return true;
}

bool save_control_panel_layout(const std::filesystem::path& file, const ControlPanelLayout& layout,
                               std::string& error) {
    if (!island::core::ensure_directory(file.parent_path(), error)) {
        return false;
    }
    json tiles = json::array();
    for (const ControlPanelTile& item : layout.tiles) {
        tiles.push_back(json{
            {"id", item.id}, {"col", item.col}, {"row", item.row}, {"w", item.w}, {"h", item.h}});
    }
    const json root = {{"version", kControlPanelLayoutVersion}, {"tiles", std::move(tiles)}};
    std::ofstream stream(file, std::ios::binary | std::ios::trunc);
    if (!stream) {
        error = "cannot write '" + island::core::to_utf8(file) + "'";
        return false;
    }
    stream << root.dump(2) << '\n';
    if (!stream) {
        error = "failed to write '" + island::core::to_utf8(file) + "'";
        return false;
    }
    return true;
}

bool control_panel_layouts_equal(const ControlPanelLayout& a, const ControlPanelLayout& b) {
    if (a.tiles.size() != b.tiles.size()) {
        return false;
    }
    for (const ControlPanelTile& item : a.tiles) {
        const ControlPanelTile* other = find_control_tile(b, item.id);
        if (other == nullptr || other->col != item.col || other->row != item.row ||
            other->w != item.w || other->h != item.h) {
            return false;
        }
    }
    return true;
}

} // namespace island::shell
