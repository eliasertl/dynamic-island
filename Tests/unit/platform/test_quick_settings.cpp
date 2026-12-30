#include "island/platform/http.hpp"
#include "island/platform/quick_settings.hpp"

#include <catch2/catch_test_macros.hpp>

#include <filesystem>
#include <string>

using namespace island::platform;

TEST_CASE("desktop grid returns one sane cell plus the harmonic gap", "[platform][grid]") {
    const DesktopGrid grid = desktop_grid(96.0f);
    REQUIRE(grid.gap == 8.0f);
    REQUIRE(grid.cell_size >= 32.0f);
    REQUIRE(grid.cell_size <= 152.0f);
    const DesktopGrid fallback = desktop_grid(0.0f);
    REQUIRE(fallback.gap == 8.0f);
    REQUIRE(fallback.cell_size >= 32.0f);
}

TEST_CASE("quick toggle reads never throw", "[platform][toggles]") {
    const ToggleState dark = get_dark_mode();
    REQUIRE(dark.detail == (dark.on ? L"On" : L"Off"));
    const ToggleState night = get_night_light();
    if (night.available) {
        REQUIRE(night.detail == (night.on ? L"On" : L"Off"));
    }
    const RadioStates radios = get_radio_states();
    if (radios.airplane.available) {
        REQUIRE(radios.airplane.on == (!radios.wifi.on && !radios.bluetooth.on));
    }
}

TEST_CASE("http download rejects bad input and leaves no file", "[platform][http]") {
    const std::filesystem::path target =
        std::filesystem::temp_directory_path() / "island_test_download.exe";
    std::error_code ec;
    std::filesystem::remove(target, ec);
    std::string error;
    REQUIRE_FALSE(http_download(L"not-a-url", target, 100, 1000000, error));
    REQUIRE(error == "invalid URL");
    REQUIRE_FALSE(std::filesystem::exists(target, ec));
    std::filesystem::remove(target, ec);
}
