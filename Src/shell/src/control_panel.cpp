#include "island/shell/control_panel.hpp"

#include "island/core/paths.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>
#include <fstream>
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

} // namespace

ControlPanelLayout default_control_panel_layout() {
    ControlPanelLayout layout;
    layout.version = 1;
    layout.tiles = {
        tile("wifi", 0, 0, 2, 1),       tile("media", 2, 0, 2, 2),
        tile("bluetooth", 0, 1, 1, 1),  tile("airplane", 1, 1, 1, 1),
        tile("focus", 0, 2, 1, 1),      tile("darkmode", 1, 2, 1, 1),
        tile("nightlight", 2, 2, 1, 1), tile("display", 0, 3, 4, 1),
        tile("sound", 0, 4, 4, 1),      tile("snip", 0, 5, 1, 1),
        tile("calculator", 1, 5, 1, 1), tile("clock", 2, 5, 1, 1),
        tile("camera", 3, 5, 1, 1),     tile("timers", 0, 6, 1, 1),
        tile("notes", 1, 6, 1, 1),      tile("launcher", 2, 6, 1, 1),
        tile("settings", 3, 6, 1, 1),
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
    if (covered.size() == 1 && swap->w == moved->w && swap->h == moved->h) {
        ControlPanelTile swapped = *swap;
        swapped.col = old_col;
        swapped.row = old_row;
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
        if (!blocked) {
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
    ControlPanelLayout layout;
    const auto version = root.find("version");
    if (version != root.end()) {
        if (!version->is_number_integer() || version->get<int>() != 1) {
            result.error = "unsupported Control Panel layout version";
            return result;
        }
    }
    const auto tiles = root.find("tiles");
    if (tiles == root.end() || !tiles->is_array()) {
        result.error = "Control Panel layout needs a 'tiles' array";
        return result;
    }
    for (const auto& item : *tiles) {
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
        if (find_control_tile(layout, entry.id) != nullptr) {
            result.error = "duplicate Control Panel tile '" + entry.id + "'";
            return result;
        }
        for (const ControlPanelTile& other : layout.tiles) {
            if (tiles_overlap(entry, other)) {
                result.error =
                    "Control Panel tiles '" + other.id + "' and '" + entry.id + "' overlap";
                return result;
            }
        }
        layout.tiles.push_back(std::move(entry));
    }
    if (layout.tiles.empty()) {
        layout = default_control_panel_layout();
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
    const json root = {{"version", 1}, {"tiles", std::move(tiles)}};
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
