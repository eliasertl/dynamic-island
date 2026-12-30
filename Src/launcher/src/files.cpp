#include "island/launcher/providers.hpp"

#include "provider_util.hpp"

#include <windows.h>

#include <algorithm>
#include <cwctype>
#include <string>

namespace island::launcher {
namespace {

using detail::ComScope;
using detail::known_folder;
using detail::lower_text;
using detail::make_quick;

constexpr std::size_t kMaxRecentFiles = 60;
constexpr std::size_t kMaxFolderFiles = 300;
constexpr int kFolderDepth = 2;

bool skip_directory_name(const std::wstring& name) {
    static const wchar_t* const kSkipped[] = {L"$recycle.bin", L"system volume information",
                                              L"node_modules", L".git"};
    const std::wstring key = lower_text(name);
    for (const wchar_t* skipped : kSkipped) {
        if (key == skipped) {
            return true;
        }
    }
    return !name.empty() && name.front() == L'.';
}

void collect_files(const std::filesystem::path& dir, int depth, std::vector<RecentShortcut>& out,
                   std::size_t max_files) {
    if (depth < 0 || out.size() >= max_files) {
        return;
    }
    std::error_code ec;
    for (const auto& entry : std::filesystem::directory_iterator(dir, ec)) {
        if (out.size() >= max_files) {
            return;
        }
        const std::filesystem::path& path = entry.path();
        if (entry.is_directory(ec)) {
            if (depth > 0 && !skip_directory_name(path.filename().wstring())) {
                collect_files(path, depth - 1, out, max_files);
            }
        } else if (entry.is_regular_file(ec)) {
            RecentShortcut file;
            file.title = path.stem().wstring();
            file.path = path;
            if (!file.title.empty()) {
                out.push_back(std::move(file));
            }
        }
    }
}

} // namespace

std::vector<LauncherEntry> make_file_entries(const std::vector<RecentShortcut>& files,
                                             bool recent) {
    std::vector<LauncherEntry> entries;
    entries.reserve(files.size());
    for (const RecentShortcut& file : files) {
        std::error_code ec;
        const bool target_exists = !file.target.empty() && std::filesystem::exists(file.target, ec);
        const std::filesystem::path open_path =
            target_exists ? std::filesystem::path(file.target) : file.path;
        const std::wstring open_target = open_path.wstring();
        const std::wstring select_target = target_exists ? file.target : file.path.wstring();
        // Use the resolved target as id so a Recent shortcut and the real file dedupe.
        const std::wstring id_source = file.target.empty() ? file.path.wstring() : file.target;
        LauncherEntry entry;
        entry.id = L"file:" + lower_text(id_source);
        entry.title = file.title;
        entry.subtitle = recent ? L"Recent" : L"File";
        entry.symbol = result_type_symbol(ResultType::File);
        entry.icon_source = open_target;
        entry.type = ResultType::File;
        entry.run = [open_target](std::wstring& error) {
            if (!open_shell_target(open_target)) {
                error = L"Could not open '" + open_target + L"'";
                return false;
            }
            return true;
        };
        entry.secondary = [select_target](std::wstring& error) {
            const std::wstring arguments = L"/select,\"" + select_target + L"\"";
            const HINSTANCE result = ShellExecuteW(nullptr, L"open", L"explorer.exe",
                                                   arguments.c_str(), nullptr, SW_SHOWNORMAL);
            if (reinterpret_cast<INT_PTR>(result) <= 32) {
                error = L"Could not open the file location";
                return false;
            }
            return true;
        };
        entry.quick_actions.push_back(
            make_quick(L"Open", file.title, result_type_symbol(ResultType::File), entry.run));
        entry.quick_actions.push_back(
            make_quick(L"Open file location", L"Explorer", L"\uE838", entry.secondary));
        cap_entry(entry);
        entries.push_back(std::move(entry));
    }
    return entries;
}

std::vector<LauncherEntry> scan_recent_files() {
    ComScope com;
    const std::filesystem::path recent_dir = known_folder(FOLDERID_Recent);
    if (recent_dir.empty()) {
        return {};
    }
    struct Found {
        std::filesystem::path path;
        std::filesystem::file_time_type time;
    };
    std::vector<Found> found;
    std::error_code ec;
    for (const auto& entry : std::filesystem::directory_iterator(recent_dir, ec)) {
        if (!entry.is_regular_file(ec) ||
            lower_text(entry.path().extension().wstring()) != L".lnk") {
            continue;
        }
        Found file;
        file.path = entry.path();
        file.time = entry.last_write_time(ec);
        found.push_back(std::move(file));
    }
    std::sort(found.begin(), found.end(),
              [](const Found& a, const Found& b) { return a.time > b.time; });
    if (found.size() > kMaxRecentFiles) {
        found.resize(kMaxRecentFiles);
    }
    std::vector<RecentShortcut> files;
    files.reserve(found.size());
    for (const Found& item : found) {
        RecentShortcut shortcut;
        shortcut.title = item.path.stem().wstring();
        shortcut.path = item.path;
        shortcut.target = resolve_lnk_target(item.path);
        if (!shortcut.title.empty()) {
            files.push_back(std::move(shortcut));
        }
    }
    return make_file_entries(files, true);
}

std::vector<RecentShortcut> scan_folder_files(const std::vector<std::filesystem::path>& dirs,
                                              int depth, std::size_t max_files) {
    std::vector<RecentShortcut> out;
    for (const std::filesystem::path& dir : dirs) {
        if (dir.empty() || out.size() >= max_files) {
            continue;
        }
        collect_files(dir, depth, out, max_files);
    }
    std::sort(out.begin(), out.end(), [](const RecentShortcut& a, const RecentShortcut& b) {
        return lower_text(a.path.wstring()) < lower_text(b.path.wstring());
    });
    return out;
}

std::vector<LauncherEntry> scan_user_folders() {
    std::vector<std::filesystem::path> dirs;
    auto add = [&dirs](const KNOWNFOLDERID& id) {
        const std::filesystem::path dir = known_folder(id);
        if (!dir.empty()) {
            dirs.push_back(dir);
        }
    };
    add(FOLDERID_Desktop);
    add(FOLDERID_Documents);
    add(FOLDERID_Downloads);
    return make_file_entries(scan_folder_files(dirs, kFolderDepth, kMaxFolderFiles), false);
}

} // namespace island::launcher
