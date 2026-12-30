#pragma once

#include <cstddef>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

namespace island::launcher {

/// Kind of a launcher result; shown as its type label.
enum class ResultType {
    App,
    File,
    Setting,
    Action,
};

std::wstring result_type_label(ResultType type);
std::wstring result_type_symbol(ResultType type);

/// Runs an action. Returns false and fills error when it fails.
using RunFunction = std::function<bool(std::wstring& error)>;

struct QuickAction {
    std::wstring title;
    std::wstring subtitle;
    std::wstring symbol;
    RunFunction run;
};

inline constexpr std::size_t kMaxQuickActions = 4;
inline constexpr std::size_t kMaxShortcuts = 10;

/// One launcher result: an app, file, setting or component action. App shortcut entries are
/// separate entries capped by the provider, so this struct only holds quick actions.
struct LauncherEntry {
    std::wstring id; // stable id for usage history
    std::wstring title;
    std::wstring subtitle;
    std::wstring symbol;      // Segoe Fluent Icons glyph (fallback when no icon is available)
    std::wstring icon_source; // shell parsing name for the real icon (file, .lnk, .exe or
                              // shell:AppsFolder\<AUMID>); empty uses the symbol
    ResultType type = ResultType::Action;
    RunFunction run;
    RunFunction secondary;                  // Ctrl+Enter action (for example run as administrator)
    std::vector<QuickAction> quick_actions; // at most kMaxQuickActions
};

/// Enforce the quick action limit of an entry.
void cap_entry(LauncherEntry& entry);

/// Registry of launcher actions registered by components and extensions.
class ActionRegistry {
public:
    void clear();
    void clear_owner(std::string_view owner);
    /// Register an action owned by a component or extension. Duplicate ids replace the entry.
    bool register_action(std::string_view owner, std::wstring action_id, std::wstring title,
                         std::wstring subtitle, std::wstring symbol, RunFunction run);
    const std::vector<LauncherEntry>& entries() const {
        return entries_;
    }

private:
    std::vector<LauncherEntry> entries_;
};

} // namespace island::launcher
