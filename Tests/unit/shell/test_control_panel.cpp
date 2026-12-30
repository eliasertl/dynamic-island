#include <island/shell/control_panel.hpp>

#include <catch2/catch_test_macros.hpp>

#include <filesystem>
#include <string>

using namespace island::shell;

TEST_CASE("default Control Panel layout fills the grid without overlaps", "[shell][controlpanel]") {
    const ControlPanelLayout layout = default_control_panel_layout();
    REQUIRE(layout.version == kControlPanelLayoutVersion);
    REQUIRE(control_panel_fits(layout));
    REQUIRE(layout.tiles.size() == 14);
    for (const char* id :
         {"wifi", "bluetooth", "nearby", "media", "apps", "layout", "darkmode", "focus", "display",
          "sound", "notes", "timers", "calculator", "worldclock"}) {
        REQUIRE(find_control_tile(layout, id) != nullptr);
        REQUIRE(is_builtin_control_tile(id));
    }
    REQUIRE_FALSE(is_builtin_control_tile("airplane"));
    REQUIRE_FALSE(is_builtin_control_tile("com.example.one"));

    // Rows 1 to 3 left: three 2 x 1 pills; right: 2 x 2 media, then two 1 x 1 tiles.
    for (const char* id : {"wifi", "bluetooth", "nearby"}) {
        const ControlPanelTile* tile = find_control_tile(layout, id);
        REQUIRE(tile->col == 0);
        REQUIRE(tile->w == 2);
        REQUIRE(tile->h == 1);
    }
    REQUIRE(find_control_tile(layout, "wifi")->row == 0);
    REQUIRE(find_control_tile(layout, "bluetooth")->row == 1);
    REQUIRE(find_control_tile(layout, "nearby")->row == 2);
    const ControlPanelTile* media = find_control_tile(layout, "media");
    REQUIRE(media->col == 2);
    REQUIRE(media->row == 0);
    REQUIRE(media->w == 2);
    REQUIRE(media->h == 2);
    REQUIRE(find_control_tile(layout, "apps")->col == 2);
    REQUIRE(find_control_tile(layout, "apps")->row == 2);
    REQUIRE(find_control_tile(layout, "layout")->col == 3);
    REQUIRE(find_control_tile(layout, "layout")->row == 2);
    // Row 4: Dark Mode and Focus pills. Row 5: Display slider. Row 6: Sound slider.
    REQUIRE(find_control_tile(layout, "darkmode")->col == 0);
    REQUIRE(find_control_tile(layout, "darkmode")->w == 2);
    REQUIRE(find_control_tile(layout, "focus")->col == 2);
    REQUIRE(find_control_tile(layout, "display")->row == 4);
    REQUIRE(find_control_tile(layout, "display")->w == 4);
    REQUIRE(find_control_tile(layout, "sound")->row == 5);
    REQUIRE(find_control_tile(layout, "sound")->w == 4);
    // Row 7: Notes, Timers, Calculator, World clock.
    REQUIRE(find_control_tile(layout, "notes")->row == 6);
    REQUIRE(find_control_tile(layout, "timers")->col == 1);
    REQUIRE(find_control_tile(layout, "calculator")->col == 2);
    REQUIRE(find_control_tile(layout, "worldclock")->col == 3);
    REQUIRE(control_panel_rows(layout) == kControlPanelRows);

    for (const ControlPanelTile& tile : layout.tiles) {
        REQUIRE(tile.col >= 0);
        REQUIRE(tile.row >= 0);
        REQUIRE(tile.right() <= kControlPanelColumns);
        REQUIRE(tile.bottom() <= kControlPanelRows);
    }

    // Wide pills resize; sliders and media keep their canonical size.
    REQUIRE(control_tile_can_resize("wifi"));
    REQUIRE(control_tile_can_resize("bluetooth"));
    REQUIRE(control_tile_can_resize("nearby"));
    REQUIRE(control_tile_can_resize("darkmode"));
    REQUIRE(control_tile_can_resize("focus"));
    REQUIRE_FALSE(control_tile_can_resize("display"));
    REQUIRE_FALSE(control_tile_can_resize("sound"));
    REQUIRE_FALSE(control_tile_can_resize("media"));
    REQUIRE_FALSE(control_tile_can_resize("apps"));
}

TEST_CASE("Control Panel tiles swap, snap, resize, remove and reset", "[shell][controlpanel]") {
    ControlPanelLayout layout = default_control_panel_layout();

    // Two 2 x 1 tiles of the same size trade places.
    REQUIRE(move_control_tile(layout, "darkmode", 2, 3));
    REQUIRE(control_panel_fits(layout));
    REQUIRE(find_control_tile(layout, "darkmode")->col == 2);
    REQUIRE(find_control_tile(layout, "focus")->col == 0);

    // Moving a tile onto a larger tile snaps it to the nearest free spot instead.
    REQUIRE(move_control_tile(layout, "notes", 0, 0));
    REQUIRE(control_panel_fits(layout));
    REQUIRE(find_control_tile(layout, "media")->col == 2);
    REQUIRE(find_control_tile(layout, "wifi")->col == 0);

    // The default 4 x 7 grid is full: a new tile goes to the first free cell below it.
    REQUIRE(add_control_tile(layout, "com.example.one", 1, 1));
    REQUIRE(find_control_tile(layout, "com.example.one")->row == kControlPanelRows);
    REQUIRE(control_panel_fits(layout));

    // Extension tiles join at free cells once.
    REQUIRE(ensure_control_tiles(layout, {"com.example.one", "com.example.two"}));
    REQUIRE(control_panel_fits(layout));
    REQUIRE(find_control_tile(layout, "com.example.two") != nullptr);
    REQUIRE(find_control_tile(layout, "com.example.two")->row == kControlPanelRows);
    REQUIRE_FALSE(ensure_control_tiles(layout, {"com.example.one", "com.example.two"}));
    REQUIRE(control_panel_rows(layout) == kControlPanelRows + 1);

    // Removing a tile frees its cell; a new tile takes the first free cell.
    REQUIRE(remove_control_tile(layout, "notes"));
    REQUIRE(find_control_tile(layout, "notes") == nullptr);
    REQUIRE_FALSE(remove_control_tile(layout, "notes"));
    REQUIRE(add_control_tile(layout, "com.example.three", 1, 1));
    REQUIRE(control_panel_fits(layout));
    REQUIRE(find_control_tile(layout, "com.example.three")->row == 6);

    // Resize to 4 x 1: the origin is blocked, so it moves to the first free 4 x 1 row.
    ControlPanelLayout resized = default_control_panel_layout();
    REQUIRE(resize_control_tile(resized, "darkmode", 4, 1));
    REQUIRE(find_control_tile(resized, "darkmode")->w == 4);
    REQUIRE(find_control_tile(resized, "darkmode")->row == kControlPanelRows);
    REQUIRE(control_panel_fits(resized));
    REQUIRE(control_panel_rows(resized) == kControlPanelRows + 1);
    // Shrinking back keeps the origin when the smaller tile fits.
    REQUIRE(resize_control_tile(resized, "darkmode", 2, 1));
    REQUIRE(find_control_tile(resized, "darkmode")->w == 2);
    REQUIRE(find_control_tile(resized, "darkmode")->row == kControlPanelRows);
    REQUIRE_FALSE(resize_control_tile(resized, "darkmode", 2, 1));
    // With no free 4 x 1 spot left, the resize is refused.
    ControlPanelLayout full = default_control_panel_layout();
    for (int i = 0; i < kControlPanelMaxRows - kControlPanelRows; ++i) {
        REQUIRE(add_control_tile(full, "filler" + std::to_string(i), 4, 1));
    }
    REQUIRE_FALSE(resize_control_tile(full, "darkmode", 4, 1));
    REQUIRE(find_control_tile(full, "darkmode")->w == 2);

    // Reset returns to the default layout (plus extension tiles at free cells).
    reset_control_panel_layout(layout, {"com.example.one"});
    REQUIRE(control_panel_fits(layout));
    REQUIRE(layout.tiles.size() == 15);
    REQUIRE(find_control_tile(layout, "worldclock") != nullptr);
    REQUIRE(find_control_tile(layout, "com.example.one")->row == kControlPanelRows);
}

TEST_CASE("Control Panel grid geometry uses the macOS Control Center metrics",
          "[shell][controlpanel]") {
    // D-045: 340 DIP wide panel, 72 DIP modules, 8 DIP gaps, 14 DIP inset.
    REQUIRE(kControlPanelPad == 14.0f);
    REQUIRE(control_panel_width(kControlPanelCell, kControlPanelGap) == 340.0f);
    REQUIRE(control_panel_height(kControlPanelCell, kControlPanelGap) ==
            kControlPanelPad * 2.0f + 7.0f * kControlPanelCell + 6.0f * kControlPanelGap);

    const float cell = 64.0f;
    const float gap = 8.0f;
    REQUIRE(control_panel_width(cell, gap) == kControlPanelPad * 2.0f + 4.0f * cell + 3.0f * gap);
    REQUIRE(control_panel_height(cell, gap) == kControlPanelPad * 2.0f + 7.0f * cell + 6.0f * gap);

    ControlPanelTile tile;
    tile.id = "media";
    tile.col = 1;
    tile.row = 2;
    tile.w = 2;
    tile.h = 2;
    const island::ui::RectF rect =
        control_tile_rect(tile, kControlPanelPad, kControlPanelPad, cell, gap);
    REQUIRE(rect.left == kControlPanelPad + cell + gap);
    REQUIRE(rect.top == kControlPanelPad + 2.0f * (cell + gap));
    REQUIRE(rect.width() == 2.0f * cell + gap);
    REQUIRE(rect.height() == 2.0f * cell + gap);

    int col = 0;
    int row = 0;
    control_cell_at(rect.left + 4.0f, rect.top + 4.0f, kControlPanelPad, kControlPanelPad, cell,
                    gap, 2, 2, col, row);
    REQUIRE(col == 1);
    REQUIRE(row == 2);
    control_cell_at(10000.0f, 10000.0f, kControlPanelPad, kControlPanelPad, cell, gap, 2, 2, col,
                    row);
    REQUIRE(col == kControlPanelColumns - 2);
    REQUIRE(row == kControlPanelMaxRows - 2);
}

TEST_CASE("Control Panel layout saves, loads and rejects bad files", "[shell][controlpanel]") {
    const ControlPanelLayout layout = default_control_panel_layout();
    REQUIRE(parse_control_panel_layout("{").ok == false);
    REQUIRE(parse_control_panel_layout(R"({"version": 99, "tiles": []})").ok == false);
    REQUIRE(parse_control_panel_layout(
                R"({"version": 2, "tiles": [{"id": "a", "col": 0, "row": 0, "w": 2, "h": 1},
                                             {"id": "b", "col": 1, "row": 0, "w": 1, "h": 1}]})")
                .ok == false);
    REQUIRE(parse_control_panel_layout(
                R"({"version": 2, "tiles": [{"id": "a", "col": 0, "row": 0, "w": 9, "h": 1}]})")
                .ok == false);
    REQUIRE(parse_control_panel_layout(
                R"({"version": 2, "tiles": [{"id": "a", "col": 0, "row": 0, "w": 1, "h": 1},
                                             {"id": "a", "col": 1, "row": 0, "w": 1, "h": 1}]})")
                .ok == false);

    const std::filesystem::path file =
        std::filesystem::temp_directory_path() / "island_test_controlpanel.json";
    std::string error;
    REQUIRE(save_control_panel_layout(file, layout, error));
    ControlPanelLayout loaded;
    REQUIRE(load_control_panel_layout(file, loaded, error));
    REQUIRE(control_panel_layouts_equal(layout, loaded));
    REQUIRE(loaded.version == kControlPanelLayoutVersion);
    std::error_code ec;
    std::filesystem::remove(file, ec);
    REQUIRE_FALSE(load_control_panel_layout(file, loaded, error));

    ControlPanelTile a;
    a.id = "a";
    a.col = 0;
    a.row = 0;
    a.w = 2;
    ControlPanelTile b;
    b.id = "b";
    b.col = 1;
    b.row = 0;
    REQUIRE(tiles_overlap(a, b));
    b.col = 2;
    REQUIRE_FALSE(tiles_overlap(a, b));
}

TEST_CASE("version 1 Control Panel layouts migrate to the new tile set", "[shell][controlpanel]") {
    const ControlPanelLayoutResult result = parse_control_panel_layout(R"({
        "version": 1,
        "tiles": [
            {"id": "wifi", "col": 0, "row": 0, "w": 2, "h": 1},
            {"id": "bluetooth", "col": 2, "row": 0, "w": 2, "h": 1},
            {"id": "airplane", "col": 0, "row": 1, "w": 1, "h": 1},
            {"id": "nightlight", "col": 1, "row": 1, "w": 1, "h": 1},
            {"id": "snip", "col": 2, "row": 1, "w": 2, "h": 1},
            {"id": "camera", "col": 0, "row": 2, "w": 1, "h": 1},
            {"id": "settings", "col": 1, "row": 2, "w": 1, "h": 1},
            {"id": "launcher", "col": 2, "row": 2, "w": 1, "h": 1},
            {"id": "clock", "col": 3, "row": 2, "w": 1, "h": 1},
            {"id": "com.example.one", "col": 0, "row": 8, "w": 1, "h": 1}
        ]
    })");
    REQUIRE(result.ok);
    const ControlPanelLayout& layout = result.layout;
    REQUIRE(layout.version == kControlPanelLayoutVersion);
    REQUIRE(control_panel_fits(layout));
    // Mapped and new tiles are present; removed version 1 tiles are gone.
    REQUIRE(find_control_tile(layout, "launcher") == nullptr);
    REQUIRE(find_control_tile(layout, "clock") == nullptr);
    for (const char* id : {"airplane", "nightlight", "snip", "camera", "settings"}) {
        REQUIRE(find_control_tile(layout, id) == nullptr);
    }
    for (const char* id : {"wifi", "bluetooth", "apps", "worldclock", "nearby", "media", "focus",
                           "display", "sound", "notes", "timers", "calculator", "darkmode"}) {
        REQUIRE(find_control_tile(layout, id) != nullptr);
    }
    // Bluetooth's old cell overlaps Media at the new 2 x 1 size, so it stays at its default.
    REQUIRE(find_control_tile(layout, "bluetooth")->col == 0);
    REQUIRE(find_control_tile(layout, "bluetooth")->row == 1);
    // Unknown tiles are kept as extension widgets (below the default rows when blocked).
    REQUIRE(find_control_tile(layout, "com.example.one") != nullptr);
    REQUIRE(control_panel_rows(layout) == 9);

    // An empty version 1 layout migrates to the default tiles.
    const ControlPanelLayoutResult empty =
        parse_control_panel_layout(R"({"version": 1, "tiles": []})");
    REQUIRE(empty.ok);
    REQUIRE(control_panel_layouts_equal(empty.layout, default_control_panel_layout()));
}
