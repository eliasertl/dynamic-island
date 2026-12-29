#include "island/launcher/history.hpp"

#include "island/core/paths.hpp"
#include "island/core/text.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cwctype>
#include <fstream>
#include <sstream>

namespace island::launcher {
namespace {

constexpr int kHistoryVersion = 1;
using json = nlohmann::json;

std::wstring trim(std::wstring_view text) {
    std::size_t start = 0;
    std::size_t end = text.size();
    while (start < end && iswspace(text[start])) {
        ++start;
    }
    while (end > start && iswspace(text[end - 1])) {
        --end;
    }
    return std::wstring(text.substr(start, end - start));
}

std::wstring lower(std::wstring_view text) {
    std::wstring out(text);
    std::transform(out.begin(), out.end(), out.begin(),
                   [](wchar_t c) { return static_cast<wchar_t>(towlower(c)); });
    return out;
}

} // namespace

void LauncherHistory::record_search(std::wstring_view query) {
    std::wstring text = trim(query);
    if (text.empty()) {
        return;
    }
    const std::wstring key = lower(text);
    recent_searches.erase(
        std::remove_if(recent_searches.begin(), recent_searches.end(),
                       [&](const std::wstring& item) { return lower(item) == key; }),
        recent_searches.end());
    recent_searches.insert(recent_searches.begin(), std::move(text));
    if (recent_searches.size() > kMaxRecent) {
        recent_searches.resize(kMaxRecent);
    }
}

void LauncherHistory::record_used(std::wstring_view id) {
    if (id.empty()) {
        return;
    }
    int& count = usage[std::wstring(id)];
    count = std::min(count + 1, 9999);
}

void LauncherHistory::clear() {
    recent_searches.clear();
    usage.clear();
}

bool LauncherHistory::load(const std::filesystem::path& file, std::string& error) {
    std::ifstream stream(file, std::ios::binary);
    if (!stream) {
        error = "cannot open '" + island::core::to_utf8(file) + "'";
        return false;
    }
    std::ostringstream buffer;
    buffer << stream.rdbuf();
    const json root = json::parse(buffer.str(), nullptr, false);
    if (root.is_discarded() || !root.is_object()) {
        error = "launcher history is not valid JSON";
        return false;
    }
    const auto version_it = root.find("version");
    if (version_it != root.end() &&
        (!version_it->is_number_integer() || version_it->get<int>() != kHistoryVersion)) {
        error = "unsupported launcher history version";
        return false;
    }
    LauncherHistory loaded;
    const auto recent_it = root.find("recentSearches");
    if (recent_it != root.end()) {
        if (!recent_it->is_array()) {
            error = "'recentSearches' must be an array";
            return false;
        }
        for (const auto& item : *recent_it) {
            if (!item.is_string()) {
                error = "recent searches must be strings";
                return false;
            }
            std::wstring text = trim(island::core::utf8_to_wide(item.get<std::string>()));
            if (text.empty()) {
                continue;
            }
            const std::wstring key = lower(text);
            const bool duplicate =
                std::any_of(loaded.recent_searches.begin(), loaded.recent_searches.end(),
                            [&](const std::wstring& existing) { return lower(existing) == key; });
            if (!duplicate && loaded.recent_searches.size() < kMaxRecent) {
                loaded.recent_searches.push_back(std::move(text));
            }
        }
    }
    const auto usage_it = root.find("usage");
    if (usage_it != root.end()) {
        if (!usage_it->is_object()) {
            error = "'usage' must be an object";
            return false;
        }
        for (const auto& [id, value] : usage_it->items()) {
            if (!value.is_number_integer()) {
                error = "usage counts must be integers";
                return false;
            }
            const int count = value.get<int>();
            if (count > 0) {
                loaded.usage[island::core::utf8_to_wide(id)] = std::min(count, 9999);
            }
        }
    }
    *this = std::move(loaded);
    return true;
}

bool LauncherHistory::save(const std::filesystem::path& file, std::string& error) const {
    if (!island::core::ensure_directory(file.parent_path(), error)) {
        return false;
    }
    json recent = json::array();
    for (const std::wstring& query : recent_searches) {
        recent.push_back(island::core::wide_to_utf8(query));
    }
    json counts = json::object();
    for (const auto& [id, count] : usage) {
        counts[island::core::wide_to_utf8(id)] = count;
    }
    const json root = {
        {"version", kHistoryVersion},
        {"recentSearches", std::move(recent)},
        {"usage", std::move(counts)},
    };
    std::ofstream stream(file, std::ios::binary | std::ios::trunc);
    if (!stream) {
        error = "cannot write '" + island::core::to_utf8(file) + "'";
        return false;
    }
    stream << root.dump(2) << '\n';
    if (!stream) {
        error = "failed to write '" + island::core::to_utf8(file) + "'";
        return false;
    }
    return true;
}

} // namespace island::launcher
