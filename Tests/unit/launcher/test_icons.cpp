#include "island/launcher/icons.hpp"
#include "island/launcher/providers.hpp"

#include <catch2/catch_test_macros.hpp>

#include <windows.h>

#include <string>
#include <vector>

using namespace island::launcher;

TEST_CASE("launcher entries carry an icon source for apps and files", "[launcher][icons]") {
    std::vector<RawShortcut> shortcuts;
    RawShortcut shortcut;
    shortcut.title = L"App One";
    shortcut.path = L"C:\\ProgramData\\Microsoft\\Windows\\Start Menu\\App One.lnk";
    shortcut.target = L"C:\\Program Files\\App One\\app.exe";
    shortcuts.push_back(shortcut);
    const std::vector<LauncherEntry> apps = make_app_entries(std::move(shortcuts));
    REQUIRE(apps.size() == 1);
    CHECK(apps[0].icon_source == L"C:\\ProgramData\\Microsoft\\Windows\\Start Menu\\App One.lnk");

    RecentShortcut file;
    file.title = L"Report";
    file.path = L"C:\\Users\\user\\Documents\\Report.txt";
    const std::vector<LauncherEntry> files = make_file_entries({file}, false);
    REQUIRE(files.size() == 1);
    CHECK(files[0].icon_source == L"C:\\Users\\user\\Documents\\Report.txt");
}

TEST_CASE("shell icon loader returns premultiplied BGRA pixels", "[launcher][icons]") {
    wchar_t windows_dir[MAX_PATH]{};
    const UINT length = GetWindowsDirectoryW(windows_dir, MAX_PATH);
    REQUIRE(length > 0);
    const std::wstring explorer = std::wstring(windows_dir) + L"\\explorer.exe";
    IconImage icon;
    REQUIRE(load_shell_icon(explorer, kLauncherIconSize, icon));
    REQUIRE(icon.valid());
    CHECK(icon.width == kLauncherIconSize);
    CHECK(icon.height == kLauncherIconSize);
    std::size_t visible = 0;
    bool premultiplied = true;
    for (std::size_t i = 0; i + 3 < icon.bgra.size(); i += 4) {
        const unsigned alpha = icon.bgra[i + 3];
        if (alpha != 0) {
            ++visible;
        }
        if (icon.bgra[i] > alpha || icon.bgra[i + 1] > alpha || icon.bgra[i + 2] > alpha) {
            premultiplied = false;
        }
    }
    CHECK(visible > 0);
    CHECK(premultiplied);

    IconImage missing;
    CHECK_FALSE(
        load_shell_icon(L"C:\\does-not-exist\\island-missing.exe", kLauncherIconSize, missing));
}
