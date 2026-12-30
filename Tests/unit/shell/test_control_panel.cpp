#include <island/shell/control_panel.hpp>

#include <catch2/catch_test_macros.hpp>

#include <filesystem>
#include <string>

using namespace island::shell;

TEST_CASE("default Control Panel layout fills the grid without overlaps", "[shell][controlpanel]") {
    const ControlPanelLayout layout = default_control_panel_layout();
    REQUIRE(control_panel_fits(layout));
    REQUIRE(layout.tiles.size() >= 17);
    for (const char* id : {"wifi", "bluetooth", "airplane", "focus", "darkmode", "nightlight",
                           "media", "display", "sound", "snip", "calculator", "clock", "camera",
                           "timers", "notes", "launcher", "settings"}) {
        REQUIRE(find_control_tile(layout, id) != nullptr);
    }
    const ControlPanelTile* wifi = find_control_tile(layout, "wifi");
    REQUIRE(wifi != nullptr);
    REQUIRE(wifi->col == 0);
    REQUIRE(wifi->row == 0);
    REQUIRE(wifi->w == 2);
    REQUIRE(wifi->h == 1);
    const ControlPanelTile* media = find_control_tile(layout, "media");
    REQUIRE(media != nullptr);
    REQUIRE(media->w == 2);
    REQUIRE(media->h == 2);
    const ControlPanelTile* display = find_control_tile(layout, "display");
    REQUIRE(display != nullptr);
    REQUIRE(display->w == 4);
    const ControlPanelTile* sound = find_control_tile(layout, "sound");
    REQUIRE(sound != nullptr);
    REQUIRE(sound->w == 4);

    // Every tile stays inside the 4 x 7 grid.
    for (const ControlPanelTile& tile : layout.tiles) {
        REQUIRE(tile.col >= 0);
        REQUIRE(tile.row >= 0);
        REQUIRE(tile.right() <= kControlPanelColumns);
        REQUIRE(tile.bottom() <= kControlPanelRows);
    }
}

TEST_CASE("Control Panel tiles swap, snap and add extension widgets", "[shell][controlpanel]") {
    ControlPanelLayout layout = default_control_panel_layout();

    // Two 1x1 tiles trade places.
    REQUIRE(move_control_tile(layout, "darkmode", 0, 2));
    REQUIRE(control_panel_fits(layout));
    REQUIRE(find_control_tile(layout, "darkmode")->col == 0);
    REQUIRE(find_control_tile(layout, "darkmode")->row == 2);
    REQUIRE(find_control_tile(layout, "focus")->col == 1);
    REQUIRE(find_control_tile(layout, "focus")->row == 2);

    // Moving a tile onto a larger tile snaps it to the nearest free spot instead of overlapping.
    const ControlPanelTile before = *find_control_tile(layout, "notes");
    REQUIRE(move_control_tile(layout, "notes", 0, 0));
    REQUIRE(control_panel_fits(layout));
    const ControlPanelTile* notes = find_control_tile(layout, "notes");
    REQUIRE(notes != nullptr);
    REQUIRE((notes->col != 0 || notes->row != 0 || notes->w != before.w || notes->h != before.h));
    REQUIRE(find_control_tile(layout, "wifi")->col == 0);
    REQUIRE(find_control_tile(layout, "wifi")->row == 0);

    // A cell beyond the grid clamps so the tile still fits.
    REQUIRE(move_control_tile(layout, "wifi", 99, 99));
    REQUIRE(control_panel_fits(layout));

    // Extension widgets join at free cells once.
    REQUIRE(ensure_control_tiles(layout, {"com.example.one", "com.example.two"}));
    REQUIRE(control_panel_fits(layout));
    REQUIRE(find_control_tile(layout, "com.example.one") != nullptr);
    REQUIRE(find_control_tile(layout, "com.example.two") != nullptr);
    REQUIRE_FALSE(ensure_control_tiles(layout, {"com.example.one", "com.example.two"}));
}

TEST_CASE("Control Panel grid geometry follows the desktop cell size and gap",
          "[shell][controlpanel]") {
    const float cell = 64.0f;
    const float gap = 8.0f;
    REQUIRE(control_panel_width(cell, gap) == 8.0f * 2.0f + 4.0f * cell + 3.0f * gap);
    REQUIRE(control_panel_height(cell, gap) == 8.0f * 2.0f + 7.0f * cell + 6.0f * gap);

    ControlPanelTile tile;
    tile.id = "media";
    tile.col = 1;
    tile.row = 2;
    tile.w = 2;
    tile.h = 2;
    const island::ui::RectF rect = control_tile_rect(tile, 8.0f, 8.0f, cell, gap);
    REQUIRE(rect.left == 8.0f + cell + gap);
    REQUIRE(rect.top == 8.0f + 2.0f * (cell + gap));
    REQUIRE(rect.width() == 2.0f * cell + gap);
    REQUIRE(rect.height() == 2.0f * cell + gap);

    int col = 0;
    int row = 0;
    control_cell_at(rect.left + 4.0f, rect.top + 4.0f, 8.0f, 8.0f, cell, gap, 2, 2, col, row);
    REQUIRE(col == 1);
    REQUIRE(row == 2);
    control_cell_at(10000.0f, 10000.0f, 8.0f, 8.0f, cell, gap, 2, 2, col, row);
    REQUIRE(col == kControlPanelColumns - 2);
    REQUIRE(row == kControlPanelMaxRows - 2);
}

TEST_CASE("Control Panel layout saves, loads and rejects bad files", "[shell][controlpanel]") {
    const ControlPanelLayout layout = default_control_panel_layout();
    REQUIRE(parse_control_panel_layout("{").ok == false);
    REQUIRE(parse_control_panel_layout(R"({"version": 99, "tiles": []})").ok == false);
    REQUIRE(parse_control_panel_layout(
                R"({"version": 1, "tiles": [{"id": "a", "col": 0, "row": 0, "w": 2, "h": 1},
                                             {"id": "b", "col": 1, "row": 0, "w": 1, "h": 1}]})")
                .ok == false);
    REQUIRE(parse_control_panel_layout(
                R"({"version": 1, "tiles": [{"id": "a", "col": 0, "row": 0, "w": 9, "h": 1}]})")
                .ok == false);

    const std::filesystem::path file =
        std::filesystem::temp_directory_path() / "island_test_controlpanel.json";
    std::string error;
    REQUIRE(save_control_panel_layout(file, layout, error));
    ControlPanelLayout loaded;
    REQUIRE(load_control_panel_layout(file, loaded, error));
    REQUIRE(control_panel_layouts_equal(layout, loaded));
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
