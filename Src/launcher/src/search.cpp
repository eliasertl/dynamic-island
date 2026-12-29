#include "island/launcher/search.hpp"

#include <algorithm>
#include <cwctype>

namespace island::launcher {
namespace {

bool is_word_char(wchar_t c) {
    return iswalnum(c) != 0;
}

MatchQuality subsequence_quality(std::wstring_view text, std::wstring_view query) {
    std::size_t qi = 0;
    for (const wchar_t c : text) {
        if (qi < query.size() && c == query[qi]) {
            ++qi;
        }
    }
    return qi == query.size() ? MatchQuality::Fuzzy : MatchQuality::None;
}

} // namespace

std::wstring to_lower_wide(std::wstring_view text) {
    std::wstring out(text);
    std::transform(out.begin(), out.end(), out.begin(),
                   [](wchar_t c) { return static_cast<wchar_t>(towlower(c)); });
    return out;
}

MatchQuality match_quality(std::wstring_view text, std::wstring_view query) {
    if (query.empty() || text.empty()) {
        return MatchQuality::None;
    }
    const std::wstring lower_text = to_lower_wide(text);
    const std::wstring lower_query = to_lower_wide(query);
    if (lower_text == lower_query) {
        return MatchQuality::Exact;
    }
    if (lower_text.rfind(lower_query, 0) == 0) {
        return MatchQuality::Prefix;
    }
    for (std::size_t i = 1; i + lower_query.size() <= lower_text.size(); ++i) {
        if (!is_word_char(lower_text[i - 1]) &&
            lower_text.compare(i, lower_query.size(), lower_query) == 0) {
            return MatchQuality::WordPrefix;
        }
    }
    if (lower_text.find(lower_query) != std::wstring::npos) {
        return MatchQuality::Substring;
    }
    return subsequence_quality(lower_text, lower_query);
}

std::vector<std::size_t> rank_entries(const std::vector<LauncherEntry>& entries,
                                      std::wstring_view query,
                                      const std::map<std::wstring, int>& usage) {
    struct Candidate {
        std::size_t index = 0;
        MatchQuality title_quality = MatchQuality::None;
        MatchQuality quality = MatchQuality::None;
        int count = 0;
        std::wstring title;
    };
    std::vector<Candidate> candidates;
    const std::wstring trimmed_query = to_lower_wide(query);
    if (trimmed_query.empty()) {
        return {};
    }
    for (std::size_t i = 0; i < entries.size(); ++i) {
        const LauncherEntry& entry = entries[i];
        const MatchQuality title_quality = match_quality(entry.title, trimmed_query);
        MatchQuality quality = title_quality;
        if (!entry.subtitle.empty() &&
            match_quality(entry.subtitle, trimmed_query) != MatchQuality::None) {
            // Subtitle matches only reach the lowest tier so generic subtitles such as "App"
            // or "Settings" never outrank title matches.
            quality = std::max(quality, MatchQuality::Fuzzy);
        }
        if (quality == MatchQuality::None) {
            continue;
        }
        Candidate candidate;
        candidate.index = i;
        candidate.title_quality = title_quality;
        candidate.quality = quality;
        const auto it = usage.find(entry.id);
        candidate.count = it == usage.end() ? 0 : it->second;
        candidate.title = to_lower_wide(entry.title);
        candidates.push_back(std::move(candidate));
    }
    std::sort(candidates.begin(), candidates.end(), [](const Candidate& a, const Candidate& b) {
        if (a.quality != b.quality) {
            return a.quality > b.quality;
        }
        if (a.title_quality != b.title_quality) {
            return a.title_quality > b.title_quality;
        }
        if (a.count != b.count) {
            return a.count > b.count;
        }
        if (a.title != b.title) {
            return a.title < b.title;
        }
        return a.index < b.index;
    });
    std::vector<std::size_t> result;
    result.reserve(candidates.size());
    for (const Candidate& candidate : candidates) {
        result.push_back(candidate.index);
    }
    return result;
}

std::wstring scope_label(const std::vector<LauncherEntry>& entries,
                         const std::vector<std::size_t>& matches) {
    bool seen[4] = {false, false, false, false};
    bool any = false;
    for (const std::size_t index : matches) {
        if (index >= entries.size()) {
            continue;
        }
        const ResultType type = entries[index].type;
        seen[static_cast<std::size_t>(type)] = true;
        any = true;
    }
    if (!any) {
        return L"All";
    }
    const struct {
        ResultType type;
        const wchar_t* label;
    } kLabels[] = {
        {ResultType::App, L"Apps"},
        {ResultType::File, L"Files"},
        {ResultType::Setting, L"Settings"},
        {ResultType::Action, L"Actions"},
    };
    std::wstring out;
    for (const auto& label : kLabels) {
        if (!seen[static_cast<std::size_t>(label.type)]) {
            continue;
        }
        if (!out.empty()) {
            out += L" / ";
        }
        out += label.label;
    }
    return out;
}

} // namespace island::launcher
