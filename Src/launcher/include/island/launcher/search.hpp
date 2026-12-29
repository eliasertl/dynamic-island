#pragma once

#include "island/launcher/action_registry.hpp"

#include <cstddef>
#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace island::launcher {

/// How well a text matches a query, from worst to best.
enum class MatchQuality {
    None = 0,
    Fuzzy = 1,
    Substring = 2,
    WordPrefix = 3,
    Prefix = 4,
    Exact = 5,
};

MatchQuality match_quality(std::wstring_view text, std::wstring_view query);

/// Rank entries for a query. Exact and prefix matches come first, then word-prefix and fuzzy
/// matches. Usage history breaks ties but never beats a better match quality.
std::vector<std::size_t> rank_entries(const std::vector<LauncherEntry>& entries,
                                      std::wstring_view query,
                                      const std::map<std::wstring, int>& usage);

/// Visible scope label for the current result set ("Apps / Settings", "All", ...).
std::wstring scope_label(const std::vector<LauncherEntry>& entries,
                         const std::vector<std::size_t>& matches);

std::wstring to_lower_wide(std::wstring_view text);

} // namespace island::launcher
