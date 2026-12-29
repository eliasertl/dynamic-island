#include "launcher/launcher.hpp"
#include "layout/layout.hpp"

#include <catch2/catch_test_macros.hpp>

#include <filesystem>

using namespace island::components;

TEST_CASE("basic launcher exposes Start Menu apps", "[components][launcher]") {
    LauncherComponent launcher;
    ComponentServices services;
    services.data_dir = std::filesystem::temp_directory_path() / "island_test_launcher_data";
    services.cache_dir = services.data_dir / "cache";
    launcher.start(std::move(services));
    const std::vector<Action> actions = launcher.actions();
    REQUIRE_FALSE(actions.empty());
    bool all_have_run = true;
    for (const Action& action : actions) {
        if (action.title.empty() || !action.run) {
            all_have_run = false;
            break;
        }
    }
    REQUIRE(all_have_run);
    launcher.stop();
    REQUIRE(launcher.actions().empty());
}

TEST_CASE("layout helper exposes zone actions", "[components][layout]") {
    LayoutComponent layout;
    const std::vector<Action> actions = layout.actions();
    REQUIRE(actions.size() == 7);
    for (const Action& action : actions) {
        REQUIRE_FALSE(action.title.empty());
        REQUIRE(action.run != nullptr);
    }
}
