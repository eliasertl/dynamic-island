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

TEST_CASE("layout file round trip and validation", "[core][layout]") {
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
