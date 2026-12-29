#include "layout/layout.hpp"

#include <catch2/catch_test_macros.hpp>

using namespace island::components;

TEST_CASE("layout helper exposes zone actions", "[components][layout]") {
    LayoutComponent layout;
    const std::vector<Action> actions = layout.actions();
    REQUIRE(actions.size() == 7);
    for (const Action& action : actions) {
        REQUIRE_FALSE(action.title.empty());
        REQUIRE(action.run != nullptr);
        REQUIRE_FALSE(action.symbol.empty());
    }
}
