#pragma once

#include <cstddef>
#include <filesystem>
#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace island::launcher {

/// Launcher history stored in %APPDATA%\dynamic-island\launcher.json: recent searches and
/// usage counts for ranking. Clearable from the launcher.
struct LauncherHistory {
    static constexpr std::size_t kMaxRecent = 8;

    std::vector<std::wstring> recent_searches;
    std::map<std::wstring, int> usage;

    void record_search(std::wstring_view query);
    void record_used(std::wstring_view id);
    void clear();
    bool has_history() const {
        return !recent_searches.empty() || !usage.empty();
    }

    bool load(const std::filesystem::path& file, std::string& error);
    bool save(const std::filesystem::path& file, std::string& error) const;
};

} // namespace island::launcher
