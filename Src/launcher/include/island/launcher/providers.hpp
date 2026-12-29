#pragma once

#include "island/launcher/action_registry.hpp"

#include <cstddef>
#include <filesystem>
#include <string>
#include <vector>

namespace island::launcher {

/// A Start Menu shortcut or an App Paths executable found on the system.
struct RawShortcut {
    std::wstring title;
    std::filesystem::path path; // .lnk or .exe to open
    std::wstring target;        // resolved target used to group shortcuts of one app
};

/// Build app entries from shortcuts: one main entry per target plus up to kMaxShortcuts
/// additional shortcut entries. Quick actions are capped at kMaxQuickActions.
std::vector<LauncherEntry> make_app_entries(std::vector<RawShortcut> shortcuts);

/// Win32 apps (Start Menu shortcuts, App Paths) and packaged apps (Apps folder).
class AppProvider {
public:
    void refresh();
    void set_entries(std::vector<LauncherEntry> entries) {
        entries_ = std::move(entries);
    }
    const std::vector<LauncherEntry>& entries() const {
        return entries_;
    }

private:
    std::vector<LauncherEntry> entries_;
};

/// Windows settings pages (ms-settings: URIs).
class SettingsProvider {
public:
    SettingsProvider();
    const std::vector<LauncherEntry>& entries() const {
        return entries_;
    }

private:
    std::vector<LauncherEntry> entries_;
};

struct RecentShortcut {
    std::wstring title;
    std::filesystem::path path; // .lnk or file to open
    std::wstring target;        // resolved target for .lnk files
};

/// Open a path or URI with the default handler. Returns false on failure.
bool open_shell_target(const std::wstring& target, const wchar_t* verb = nullptr);

/// Resolve the target of a .lnk shortcut. Returns an empty string when it cannot be resolved.
std::wstring resolve_lnk_target(const std::filesystem::path& lnk);

std::vector<LauncherEntry> make_file_entries(const std::vector<RecentShortcut>& files, bool recent);
/// Recent files from the Windows Recent folder (newest first, up to 60).
std::vector<LauncherEntry> scan_recent_files();
/// File-name search over Desktop, Documents and Downloads (depth 2, up to 300 files).
std::vector<LauncherEntry> scan_user_folders();
/// Recursively collect regular files from folders with a depth limit and a count cap.
std::vector<RecentShortcut> scan_folder_files(const std::vector<std::filesystem::path>& dirs,
                                              int depth, std::size_t max_files);

} // namespace island::launcher
