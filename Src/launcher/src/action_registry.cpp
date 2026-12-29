#include "island/launcher/action_registry.hpp"

#include "island/core/text.hpp"

#include <algorithm>

namespace island::launcher {

std::wstring result_type_label(ResultType type) {
    switch (type) {
    case ResultType::App:
        return L"App";
    case ResultType::File:
        return L"File";
    case ResultType::Setting:
        return L"Setting";
    case ResultType::Action:
    default:
        return L"Action";
    }
}

std::wstring result_type_symbol(ResultType type) {
    switch (type) {
    case ResultType::App:
        return L"\uE71D"; // all apps
    case ResultType::File:
        return L"\uE8A5"; // document
    case ResultType::Setting:
        return L"\uE713"; // settings
    case ResultType::Action:
    default:
        return L"\uE768"; // play
    }
}

void cap_entry(LauncherEntry& entry) {
    if (entry.quick_actions.size() > kMaxQuickActions) {
        entry.quick_actions.resize(kMaxQuickActions);
    }
}

void ActionRegistry::clear() {
    entries_.clear();
}

void ActionRegistry::clear_owner(std::string_view owner) {
    const std::wstring prefix = L"action:" + island::core::utf8_to_wide(owner) + L":";
    entries_.erase(
        std::remove_if(entries_.begin(), entries_.end(),
                       [&](const LauncherEntry& entry) { return entry.id.rfind(prefix, 0) == 0; }),
        entries_.end());
}

bool ActionRegistry::register_action(std::string_view owner, std::wstring action_id,
                                     std::wstring title, std::wstring subtitle, std::wstring symbol,
                                     RunFunction run) {
    if (owner.empty() || title.empty()) {
        return false;
    }
    const std::wstring prefix = island::core::utf8_to_wide(owner);
    const std::wstring tail = action_id.empty() ? title : std::move(action_id);
    LauncherEntry entry;
    entry.id = L"action:" + prefix + L":" + tail;
    entry.title = std::move(title);
    entry.subtitle = subtitle.empty() ? prefix : std::move(subtitle);
    entry.symbol = symbol.empty() ? result_type_symbol(ResultType::Action) : std::move(symbol);
    entry.type = ResultType::Action;
    entry.run = std::move(run);
    cap_entry(entry);
    for (LauncherEntry& existing : entries_) {
        if (existing.id == entry.id) {
            existing = std::move(entry);
            return true;
        }
    }
    entries_.push_back(std::move(entry));
    return true;
}

} // namespace island::launcher
