#include "island/core/layout.hpp"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <filesystem>
#include <string>

using namespace island::core;

TEST_CASE("default layouts place every M2 component", "[core][layout]") {
    for (const AppMode mode : {AppMode::Island, AppMode::Pill, AppMode::Bar}) {
        const Layout layout = default_layout(mode);
        REQUIRE(layout.mode == mode);
        for (const char* id : {"clock", "media", "sysmon", "volume", "battery", "notes", "timers",
                               "worldclock", "weather", "layout", "launcher"}) {
            const LayoutSlot* slot = find_slot(layout, id);
            REQUIRE(slot != nullptr);
            REQUIRE(slot->width > 0.0f);
            REQUIRE(slot->height > 0.0f);
        }
        // Bar status items (volume, battery, sysmon) are anchored to the right.
        if (mode == AppMode::Bar) {
            REQUIRE(find_slot(layout, "volume")->anchor_right);
            REQUIRE(find_slot(layout, "battery")->anchor_right);
            REQUIRE(find_slot(layout, "sysmon")->anchor_right);
            REQUIRE_FALSE(find_slot(layout, "clock")->anchor_right);
        } else {
            // Island and pill share the same single row: no right anchors, no two rows.
            for (const LayoutSlot& placement : layout.slots) {
                REQUIRE_FALSE(placement.anchor_right);
                REQUIRE(placement.y == Catch::Approx(4.0f));
                REQUIRE(placement.height == Catch::Approx(22.0f));
            }
            for (const LayoutSlot& other : default_layout(AppMode::Pill).slots) {
                const LayoutSlot* match = find_slot(layout, other.id);
                REQUIRE(match != nullptr);
                REQUIRE(match->x == other.x);
                REQUIRE(match->y == other.y);
                REQUIRE(match->width == other.width);
                REQUIRE(match->height == other.height);
            }
        }
    }
}

TEST_CASE("arrange_layout_row sorts dragged slots and tidy x positions", "[core][layout]") {
    // Pill: one row, sorted by x; a custom minimum width is kept.
    Layout pill = default_layout(AppMode::Pill);
    LayoutSlot* clock = find_slot(pill, "clock");
    clock->x = 2000.0f; // dragged past the last slot
    clock->min_width = 96.0f;
    arrange_layout_row(pill);
    REQUIRE(pill.slots.back().id == "clock");
    REQUIRE(pill.slots.front().id == "weather");
    REQUIRE(pill.slots.front().x == Catch::Approx(8.0f));
    REQUIRE(pill.slots[1].x == Catch::Approx(8.0f + pill.slots.front().width + 4.0f));
    REQUIRE(pill.slots.back().min_width == Catch::Approx(96.0f));

    // Bar: right-anchored group is ordered by distance from the right edge.
    Layout bar = default_layout(AppMode::Bar);
    LayoutSlot* worldclock = find_slot(bar, "worldclock");
    worldclock->x = 700.0f; // dragged left of the whole status group
    arrange_layout_row(bar);
    REQUIRE(bar.slots.back().id == "worldclock");
    REQUIRE(find_slot(bar, "worldclock")->anchor_right);
    REQUIRE(find_slot(bar, "sysmon")->x == Catch::Approx(8.0f)); // new rightmost

    // A custom minimum width survives a layout file round trip.
    Layout layout = default_layout(AppMode::Island);
    find_slot(layout, "media")->min_width = 140.0f;
    const std::filesystem::path temp =
        std::filesystem::temp_directory_path() / "island_test_layout_min.json";
    std::string error;
    Layout loaded;
    REQUIRE(save_layout_file(temp, layout, error));
    REQUIRE(load_layout_file(temp, AppMode::Island, loaded, error));
    REQUIRE(find_slot(loaded, "media")->min_width == Catch::Approx(140.0f));
    std::filesystem::remove(temp);
}

TEST_CASE("layout file round trip and validation", "[core][layout]") {
    // minWidth is optional and defaults to 0.
    const LayoutResult plain = parse_layout(
        R"({"version":3,"mode":"island","components":[{"id":"clock","x":8,"y":4,"width":60,"height":22}]})",
        AppMode::Island);
    REQUIRE(plain.ok);
    REQUIRE(find_slot(plain.layout, "clock")->min_width == Catch::Approx(0.0f));
    Layout layout = default_layout(AppMode::Bar);
    LayoutSlot* clock = find_slot(layout, "clock");
    clock->x = 40.0f;
    clock->width = 136.0f;

    const std::filesystem::path temp =
        std::filesystem::temp_directory_path() / "island_test_layout.json";
    std::string error;
    REQUIRE(save_layout_file(temp, layout, error));

    Layout loaded;
    REQUIRE(load_layout_file(temp, AppMode::Bar, loaded, error));
    REQUIRE(layouts_equal(layout, loaded));
    REQUIRE(find_slot(loaded, "clock")->x == Catch::Approx(40.0f));
    REQUIRE(find_slot(loaded, "volume")->anchor_right);
    std::error_code ec;
    std::filesystem::remove(temp, ec);

    // Wrong mode is rejected.
    REQUIRE_FALSE(load_layout_file(temp, AppMode::Island, loaded, error));

    // A partial layout gets missing defaults added.
    const LayoutResult partial = parse_layout(
        R"({"version":3,"mode":"island","components":[{"id":"clock","x":8,"y":4,"width":100,"height":22}]})",
        AppMode::Island);
    REQUIRE(partial.ok);
    REQUIRE(find_slot(partial.layout, "clock")->width == Catch::Approx(100.0f));
    REQUIRE(find_slot(partial.layout, "media") != nullptr);

    // Duplicate ids are rejected.
    const LayoutResult duplicate = parse_layout(
        R"({"version":3,"mode":"bar","components":[{"id":"clock","x":0,"y":0,"width":48,"height":24},{"id":"clock","x":56,"y":0,"width":48,"height":24}]})",
        AppMode::Bar);
    REQUIRE_FALSE(duplicate.ok);

    REQUIRE_FALSE(parse_layout("not json", AppMode::Bar).ok);
    REQUIRE_FALSE(parse_layout(R"({"version":99,"mode":"bar","components":[]})", AppMode::Bar).ok);
    REQUIRE_FALSE(
        parse_layout(
            R"({"version":3,"mode":"bar","components":[{"id":"clock","x":-1,"y":0,"width":48,"height":24}]})",
            AppMode::Bar)
            .ok);
}

TEST_CASE("edit move and resize snap to the surface grid", "[core][layout]") {
    // Pitch = 24 + 4 = 28.
    LayoutSlot slot{"clock", 8.0f, 8.0f, 120.0f, 36.0f, false};
    move_slot(slot, 20.0f, 20.0f, 1000.0f);
    // 8 + 20 = 28 -> snaps to 28; 8 + 20 = 28 -> y 28.
    REQUIRE(slot.x == Catch::Approx(28.0f));
    REQUIRE(slot.y == Catch::Approx(28.0f));

    // Never moves above the top or left edge.
    move_slot(slot, -500.0f, -500.0f, 1000.0f);
    REQUIRE(slot.x == Catch::Approx(0.0f));
    REQUIRE(slot.y == Catch::Approx(0.0f));

    // Clamped inside the surface width.
    move_slot(slot, 2000.0f, 0.0f, 440.0f);
    REQUIRE(slot.right() <= 440.0f);

    // Right-anchored slot x is the distance from the right edge and snaps the same way.
    LayoutSlot right_anchor{"volume", 12.0f, 4.0f, 96.0f, 24.0f, true};
    move_slot(right_anchor, 44.0f, 0.0f, 1920.0f);
    REQUIRE(right_anchor.x == Catch::Approx(56.0f));
    // Moving toward the right edge clamps at zero.
    move_slot(right_anchor, -500.0f, 0.0f, 1920.0f);
    REQUIRE(right_anchor.x == Catch::Approx(0.0f));

    // Resize snaps to whole cells and never shrinks below one cell.
    LayoutSlot resized{"media", 136.0f, 8.0f, 148.0f, 36.0f, false};
    resize_slot(resized, 150.0f, 68.0f);
    REQUIRE(resized.width == Catch::Approx(164.0f)); // 6 cells: 6*24 + 5*4
    REQUIRE(resized.height == Catch::Approx(80.0f)); // 3 cells: 3*24 + 2*4
    resize_slot(resized, 1.0f, 1.0f);
    REQUIRE(resized.width == Catch::Approx(24.0f));
    REQUIRE(resized.height == Catch::Approx(24.0f));
}

TEST_CASE("version 4 layout fields parse, round trip and validate", "[core][layout]") {
    // Version 3 files migrate to version 4 with today's look as defaults.
    const LayoutResult migrated = parse_layout(
        R"({"version":3,"mode":"island","components":[{"id":"clock","x":8,"y":4,"width":60,"height":22}]})",
        AppMode::Island);
    REQUIRE(migrated.ok);
    REQUIRE(migrated.layout.version == kLayoutFileVersion);
    REQUIRE(migrated.layout.row_align == "left");
    REQUIRE(migrated.layout.bar_height == Catch::Approx(28.0f));
    REQUIRE(migrated.layout.bar_padding == Catch::Approx(0.0f));
    REQUIRE(migrated.layout.row_gap == Catch::Approx(4.0f));
    REQUIRE(migrated.layout.icon_size == Catch::Approx(14.0f));
    REQUIRE(migrated.layout.text_size == Catch::Approx(0.0f));
    REQUIRE_FALSE(find_slot(migrated.layout, "clock")->hidden);
    REQUIRE_FALSE(find_slot(migrated.layout, "clock")->icon_only);

    // Version 5 adds the text-only mode and the Wi-Fi / Bluetooth slots.
    const LayoutResult v4 = parse_layout(
        R"({"version":4,"mode":"island","components":[{"id":"clock","x":8,"y":4,"width":60,"height":22},{"id":"controlpanel","x":410,"y":4,"width":60,"height":22}]})",
        AppMode::Island);
    REQUIRE(v4.ok);
    REQUIRE(v4.layout.version == kLayoutFileVersion);
    REQUIRE(find_slot(v4.layout, "wifi") != nullptr);
    REQUIRE(find_slot(v4.layout, "bluetooth") != nullptr);
    REQUIRE(find_slot(v4.layout, "bluetooth")->icon_only);
    REQUIRE_FALSE(find_slot(v4.layout, "wifi")->text_only);
    REQUIRE(v4.layout.slots[1].id == "wifi");
    REQUIRE(v4.layout.slots[2].id == "bluetooth");
    REQUIRE(v4.layout.slots[3].id == "controlpanel");
    REQUIRE(
        parse_layout(
            R"({"version":5,"mode":"bar","components":[{"id":"clock","x":8,"y":0,"width":48,"height":24,"textOnly":"yes"}]})",
            AppMode::Bar)
            .ok == false);

    // New fields round trip: hidden, icon-only, text-only, separator and the row options.
    Layout layout = default_layout(AppMode::Bar);
    LayoutSlot* weather = find_slot(layout, "weather");
    weather->hidden = true;
    weather->icon_only = true;
    find_slot(layout, "clock")->text_only = true;
    weather->min_width = 48.0f;
    layout.row_align = "center";
    layout.bar_height = 36.0f;
    layout.bar_padding = 6.0f;
    layout.row_gap = 8.0f;
    layout.icon_size = 18.0f;
    layout.text_size = 13.0f;
    const std::string separator = insert_separator(layout, 1, 8.0f);
    REQUIRE_FALSE(separator.empty());
    REQUIRE(find_slot(layout, separator) != nullptr);
    REQUIRE(find_slot(layout, separator)->separator);
    REQUIRE(insert_separator(layout, 99, 8.0f).empty());

    const std::filesystem::path temp =
        std::filesystem::temp_directory_path() / "island_test_layout_v4.json";
    std::string error;
    REQUIRE(save_layout_file(temp, layout, error));
    Layout loaded;
    REQUIRE(load_layout_file(temp, AppMode::Bar, loaded, error));
    REQUIRE(layouts_equal(layout, loaded));
    REQUIRE(loaded.version == kLayoutFileVersion);
    const LayoutSlot* loaded_weather = find_slot(loaded, "weather");
    REQUIRE(loaded_weather->hidden);
    REQUIRE(loaded_weather->icon_only);
    REQUIRE(find_slot(loaded, "clock")->text_only);
    REQUIRE(find_slot(loaded, "wifi") != nullptr);
    REQUIRE(loaded_weather->min_width == Catch::Approx(48.0f));
    REQUIRE(loaded.row_align == "center");
    REQUIRE(loaded.bar_height == Catch::Approx(36.0f));
    REQUIRE(loaded.bar_padding == Catch::Approx(6.0f));
    REQUIRE(loaded.row_gap == Catch::Approx(8.0f));
    REQUIRE(loaded.icon_size == Catch::Approx(18.0f));
    REQUIRE(loaded.text_size == Catch::Approx(13.0f));
    REQUIRE(find_slot(loaded, separator)->separator);
    std::error_code ec;
    std::filesystem::remove(temp, ec);

    // Validation: alignment, option ranges, separator flags.
    REQUIRE(row_align_valid("left"));
    REQUIRE(row_align_valid("center"));
    REQUIRE(row_align_valid("right"));
    REQUIRE_FALSE(row_align_valid("justify"));
    REQUIRE_FALSE(
        parse_layout(R"({"version":4,"mode":"bar","rowAlign":"top","components":[]})", AppMode::Bar)
            .ok);
    REQUIRE_FALSE(
        parse_layout(R"({"version":4,"mode":"bar","barHeight":5,"components":[]})", AppMode::Bar)
            .ok);
    REQUIRE_FALSE(
        parse_layout(R"({"version":4,"mode":"bar","rowGap":99,"components":[]})", AppMode::Bar).ok);
    REQUIRE_FALSE(
        parse_layout(R"({"version":4,"mode":"bar","iconSize":99,"components":[]})", AppMode::Bar)
            .ok);
    REQUIRE_FALSE(
        parse_layout(R"({"version":4,"mode":"bar","textSize":99,"components":[]})", AppMode::Bar)
            .ok);
    REQUIRE_FALSE(
        parse_layout(
            R"({"version":4,"mode":"bar","components":[{"id":"sep-1","x":8,"y":0,"width":16,"height":24,"separator":true,"hidden":true}]})",
            AppMode::Bar)
            .ok);
    REQUIRE_FALSE(
        parse_layout(
            R"({"version":4,"mode":"bar","components":[{"id":"clock","x":8,"y":0,"width":48,"height":24,"hidden":"yes"}]})",
            AppMode::Bar)
            .ok);
    // Missing flags default to false for version 4 files too.
    const LayoutResult legacy = parse_layout(
        R"({"version":4,"mode":"bar","components":[{"id":"clock","x":8,"y":0,"width":48,"height":24}]})",
        AppMode::Bar);
    REQUIRE(legacy.ok);
    REQUIRE_FALSE(find_slot(legacy.layout, "weather")->hidden);
}

TEST_CASE("separators and slot order helpers", "[core][layout]") {
    Layout layout = default_layout(AppMode::Pill);
    const std::vector<std::string> before = [&] {
        std::vector<std::string> ids;
        for (const LayoutSlot& slot : layout.slots) {
            ids.push_back(slot.id);
        }
        return ids;
    }();

    const std::string sep = insert_separator(layout, 1, 8.0f);
    REQUIRE_FALSE(sep.empty());
    REQUIRE(layout.slots.size() == before.size() + 1);
    REQUIRE(layout.slots[1].id == sep);
    REQUIRE(layout.slots[1].separator);
    REQUIRE(layout.slots[1].width > 0.0f);

    // Reorder moves the slot to a new index and reports whether it changed.
    REQUIRE(move_slot_order(layout, "worldclock", 0));
    REQUIRE(layout.slots.front().id == "worldclock");
    REQUIRE_FALSE(move_slot_order(layout, "worldclock", 0));
    REQUIRE_FALSE(move_slot_order(layout, "missing", 2));
    // Out-of-range indices clamp to the first or last slot.
    REQUIRE(move_slot_order(layout, "worldclock", 999));
    REQUIRE(layout.slots.back().id == "worldclock");
    REQUIRE(move_slot_order(layout, "worldclock", -5));
    REQUIRE(layout.slots.front().id == "worldclock");

    // Only separators can be removed by remove_separator.
    REQUIRE_FALSE(remove_separator(layout, "clock"));
    REQUIRE(remove_separator(layout, sep));
    REQUIRE(find_slot(layout, sep) == nullptr);
    REQUIRE_FALSE(remove_separator(layout, sep));

    // layouts_equal notices the new flags and row options.
    Layout a = default_layout(AppMode::Bar);
    Layout b = a;
    REQUIRE(layouts_equal(a, b));
    b.row_align = "right";
    REQUIRE_FALSE(layouts_equal(a, b));
    b = a;
    find_slot(b, "clock")->icon_only = true;
    REQUIRE_FALSE(layouts_equal(a, b));
    b = a;
    find_slot(b, "clock")->hidden = true;
    REQUIRE_FALSE(layouts_equal(a, b));
    b = a;
    b.bar_height = 40.0f;
    REQUIRE_FALSE(layouts_equal(a, b));
    b = a;
    b.slots.erase(b.slots.begin());
    REQUIRE_FALSE(layouts_equal(a, b));
}
