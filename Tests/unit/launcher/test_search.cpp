#include "island/launcher/action_registry.hpp"
#include "island/launcher/history.hpp"
#include "island/launcher/providers.hpp"
#include "island/launcher/search.hpp"

#include <catch2/catch_test_macros.hpp>

#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

using namespace island::launcher;

namespace {

LauncherEntry make_entry(std::wstring id, std::wstring title, std::wstring subtitle,
                         ResultType type) {
    LauncherEntry entry;
    entry.id = std::move(id);
    entry.title = std::move(title);
    entry.subtitle = std::move(subtitle);
    entry.type = type;
    return entry;
}

} // namespace

TEST_CASE("match quality orders exact, prefix, word-prefix, substring and fuzzy",
          "[launcher][search]") {
    REQUIRE(match_quality(L"Chrome", L"chrome") == MatchQuality::Exact);
    REQUIRE(match_quality(L"Chrome", L"chr") == MatchQuality::Prefix);
    REQUIRE(match_quality(L"Google Chrome", L"chrome") == MatchQuality::WordPrefix);
    REQUIRE(match_quality(L"Google Chrome", L"ogle") == MatchQuality::Substring);
    REQUIRE(match_quality(L"Calculator", L"clcltr") == MatchQuality::Fuzzy);
    REQUIRE(match_quality(L"Calculator", L"xyz") == MatchQuality::None);
}

TEST_CASE("ranking favors match quality before usage history", "[launcher][search]") {
    std::vector<LauncherEntry> entries = {
        make_entry(L"exact", L"Chrome", L"App", ResultType::App),
        make_entry(L"prefix", L"Chrome Remote Desktop", L"App", ResultType::App),
        make_entry(L"prefix-used", L"Chrome Beta", L"App", ResultType::App),
        make_entry(L"word", L"Get Chrome", L"App", ResultType::App),
        make_entry(L"fuzzy", L"Camera helper", L"App", ResultType::App),
        make_entry(L"setting", L"Display", L"Chrome settings", ResultType::Setting),
    };
    std::map<std::wstring, int> usage;
    usage[L"prefix-used"] = 50;
    usage[L"prefix"] = 1;
    usage[L"word"] = 99;
    usage[L"exact"] = 0;

    const std::vector<std::size_t> ranked = rank_entries(entries, L"chrome", usage);
    REQUIRE_FALSE(ranked.empty());
    REQUIRE(ranked[0] == 0); // exact beats a heavily used prefix and word match
    REQUIRE(entries[ranked[1]].id == L"prefix-used"); // prefix: higher usage first
    REQUIRE(entries[ranked[2]].id == L"prefix");
    REQUIRE(rank_entries(entries, L"", usage).empty());

    // Generic subtitles only match in the lowest tier; they never outrank a title match.
    const std::vector<LauncherEntry> subtitle_entries = {
        make_entry(L"title", L"App Store", L"", ResultType::App),
        make_entry(L"subtitle", L"Calculator", L"App", ResultType::App),
    };
    const std::vector<std::size_t> by_subtitle = rank_entries(subtitle_entries, L"app", {});
    REQUIRE(by_subtitle.size() == 2);
    REQUIRE(subtitle_entries[by_subtitle[0]].id == L"title");
    REQUIRE(subtitle_entries[by_subtitle[1]].id == L"subtitle");
}

TEST_CASE("scope label shows the result types present", "[launcher][search]") {
    const std::vector<LauncherEntry> entries = {
        make_entry(L"a", L"Alpha", L"App", ResultType::App),
        make_entry(L"b", L"Alarm", L"Setting", ResultType::Setting),
        make_entry(L"c", L"Align", L"Layout", ResultType::Action),
    };
    REQUIRE(scope_label(entries, {0}) == L"Apps");
    REQUIRE(scope_label(entries, {0, 1, 2}) == L"Apps / Settings / Actions");
    REQUIRE(scope_label(entries, {1}) == L"Settings");
    REQUIRE(scope_label(entries, {}) == L"All");
}

TEST_CASE("action registry registers component actions and clears by owner",
          "[launcher][registry]") {
    ActionRegistry registry;
    int runs = 0;
    auto run = [&runs](std::wstring&) {
        ++runs;
        return true;
    };
    REQUIRE(
        registry.register_action("layout", L"snap-left", L"Snap left", L"Layout", L"\uE80A", run));
    REQUIRE(registry.register_action("layout", L"", L"Maximize", L"", L"", run));
    REQUIRE(registry.register_action("volume", L"mute", L"Mute", L"Volume", L"", run));
    REQUIRE(registry.entries().size() == 3);
    const LauncherEntry& first = registry.entries()[0];
    REQUIRE(first.type == ResultType::Action);
    REQUIRE(first.id == L"action:layout:snap-left");
    REQUIRE(first.subtitle == L"Layout");
    std::wstring error;
    REQUIRE(first.run(error));
    REQUIRE(runs == 1);
    registry.clear_owner("layout");
    REQUIRE(registry.entries().size() == 1);
    REQUIRE(registry.entries()[0].id == L"action:volume:mute");
    registry.clear();
    REQUIRE(registry.entries().empty());
}

TEST_CASE("launcher history stores recent searches, usage and clears", "[launcher][history]") {
    const std::filesystem::path temp =
        std::filesystem::temp_directory_path() / "island_test_launcher_history.json";
    std::error_code ec;
    std::filesystem::remove(temp, ec);

    LauncherHistory history;
    history.record_search(L"  chrome  ");
    history.record_search(L"files");
    history.record_search(L"CHROME"); // dedupes and moves to the front
    REQUIRE(history.recent_searches.size() == 2);
    REQUIRE(history.recent_searches[0] == L"CHROME");
    REQUIRE(history.recent_searches[1] == L"files");
    for (int i = 0; i < 12; ++i) {
        history.record_search(L"query " + std::to_wstring(i));
    }
    REQUIRE(history.recent_searches.size() == LauncherHistory::kMaxRecent);
    REQUIRE(history.has_history());
    history.record_used(L"app:chrome");
    history.record_used(L"app:chrome");
    REQUIRE(history.usage[L"app:chrome"] == 2);

    std::string error;
    REQUIRE(history.save(temp, error));
    LauncherHistory loaded;
    REQUIRE(loaded.load(temp, error));
    REQUIRE(loaded.recent_searches == history.recent_searches);
    REQUIRE(loaded.usage == history.usage);

    loaded.clear();
    REQUIRE(loaded.recent_searches.empty());
    REQUIRE(loaded.usage.empty());
    REQUIRE_FALSE(loaded.has_history());
    REQUIRE(loaded.save(temp, error));
    LauncherHistory cleared;
    REQUIRE(cleared.load(temp, error));
    REQUIRE(cleared.recent_searches.empty());

    std::ofstream bad(temp, std::ios::binary | std::ios::trunc);
    bad << "{not json";
    bad.close();
    REQUIRE_FALSE(cleared.load(temp, error));
    std::filesystem::remove(temp, ec);
}

TEST_CASE("app entries group shortcuts and cap quick actions", "[launcher][providers]") {
    std::vector<RawShortcut> raw;
    for (int i = 0; i < 13; ++i) {
        RawShortcut shortcut;
        shortcut.title = L"Tool " + std::to_wstring(i);
        shortcut.path = std::filesystem::path(L"C:/fake/tool" + std::to_wstring(i) + L".lnk");
        shortcut.target = L"C:/fake/tool.exe";
        raw.push_back(std::move(shortcut));
    }
    RawShortcut other;
    other.title = L"Other";
    other.path = std::filesystem::path(L"C:/fake/other.lnk");
    other.target = L"C:/fake/other.exe";
    raw.push_back(std::move(other));

    const std::vector<LauncherEntry> entries = make_app_entries(std::move(raw));
    std::size_t grouped = 0;
    for (const LauncherEntry& entry : entries) {
        REQUIRE(entry.quick_actions.size() <= kMaxQuickActions);
        REQUIRE_FALSE(entry.quick_actions.empty());
        REQUIRE(entry.quick_actions.size() <= 4);
        REQUIRE_FALSE(entry.run == nullptr);
        if (entry.title.rfind(L"Tool", 0) == 0) {
            ++grouped;
        }
    }
    // One main entry plus at most 10 shortcut entries for the shared target.
    REQUIRE(grouped == 1 + kMaxShortcuts);
    REQUIRE(entries.size() == grouped + 1);
}

TEST_CASE("file entries, folder scan and settings provider", "[launcher][providers]") {
    RecentShortcut file;
    file.title = L"Doc";
    file.path = std::filesystem::path(L"C:/fake/Recent/Doc.lnk");
    file.target = L"C:/fake/doc.txt";
    const std::vector<LauncherEntry> recent = make_file_entries({file}, true);
    REQUIRE(recent.size() == 1);
    REQUIRE(recent[0].type == ResultType::File);
    REQUIRE(recent[0].subtitle == L"Recent");
    REQUIRE(recent[0].quick_actions.size() == 2);
    RecentShortcut plain_file;
    plain_file.title = L"Doc";
    plain_file.path = std::filesystem::path(L"C:/fake/doc.txt");
    const std::vector<LauncherEntry> plain = make_file_entries({plain_file}, false);
    REQUIRE(plain[0].subtitle == L"File");
    // Same id for the Recent shortcut and the real file, so the launcher shows it once.
    REQUIRE(plain[0].id == recent[0].id);

    // Folder scan respects depth and count limits.
    const std::filesystem::path root =
        std::filesystem::temp_directory_path() / "island_test_launcher_scan";
    std::error_code ec;
    std::filesystem::remove_all(root, ec);
    std::filesystem::create_directories(root / "sub" / "deep", ec);
    std::ofstream(root / "a.txt") << "a";
    std::ofstream(root / "sub" / "b.txt") << "b";
    std::ofstream(root / "sub" / "deep" / "c.txt") << "c";
    const std::vector<RecentShortcut> depth_one = scan_folder_files({root}, 1, 10);
    REQUIRE(depth_one.size() == 2); // a.txt and sub/b.txt, not sub/deep/c.txt
    REQUIRE(scan_folder_files({root}, 5, 2).size() == 2);
    std::filesystem::remove_all(root, ec);

    SettingsProvider settings;
    REQUIRE(settings.entries().size() >= 10);
    for (const LauncherEntry& entry : settings.entries()) {
        REQUIRE(entry.type == ResultType::Setting);
        REQUIRE_FALSE(entry.title.empty());
        REQUIRE_FALSE(entry.run == nullptr);
        REQUIRE(entry.quick_actions.size() <= kMaxQuickActions);
    }
}

TEST_CASE("app provider finds system apps and caps each entry", "[launcher][providers]") {
    AppProvider provider;
    provider.refresh();
    REQUIRE_FALSE(provider.entries().empty());
    for (const LauncherEntry& entry : provider.entries()) {
        REQUIRE(entry.type == ResultType::App);
        REQUIRE_FALSE(entry.title.empty());
        REQUIRE_FALSE(entry.run == nullptr);
        REQUIRE(entry.quick_actions.size() <= kMaxQuickActions);
    }
}
