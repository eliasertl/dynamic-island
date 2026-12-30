#include "island/launcher/providers.hpp"

#include "provider_util.hpp"

#include <objbase.h>
#include <shlguid.h>
#include <shlobj.h>
#include <shobjidl.h>
#include <windows.h>

#include <algorithm>
#include <cwchar>
#include <cwctype>
#include <iterator>
#include <map>
#include <set>
#include <string>

namespace island::launcher {
namespace {

using detail::ComScope;
using detail::known_folder;
using detail::lower_text;
using detail::make_quick;
using detail::open_location_of;
using detail::open_path_run;

constexpr std::size_t kMaxAppEntries = 500;

void collect_shortcuts_at(const std::filesystem::path& dir, int depth,
                          std::vector<RawShortcut>& out) {
    if (depth > 3 || out.size() >= kMaxAppEntries) {
        return;
    }
    std::error_code ec;
    for (const auto& entry : std::filesystem::directory_iterator(dir, ec)) {
        if (out.size() >= kMaxAppEntries) {
            return;
        }
        const std::filesystem::path& path = entry.path();
        if (entry.is_directory(ec)) {
            collect_shortcuts_at(path, depth + 1, out);
        } else if (entry.is_regular_file(ec)) {
            if (lower_text(path.extension().wstring()) != L".lnk") {
                continue;
            }
            RawShortcut shortcut;
            shortcut.title = path.stem().wstring();
            shortcut.path = path;
            shortcut.target = resolve_lnk_target(path);
            if (shortcut.title.empty()) {
                continue;
            }
            out.push_back(std::move(shortcut));
        }
    }
}

void collect_app_paths(std::vector<RawShortcut>& out) {
    HKEY root = nullptr;
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE,
                      L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\App Paths", 0, KEY_READ,
                      &root) != ERROR_SUCCESS) {
        return;
    }
    for (DWORD index = 0; out.size() < kMaxAppEntries; ++index) {
        wchar_t name[256]{};
        DWORD name_length = static_cast<DWORD>(std::size(name));
        if (RegEnumKeyExW(root, index, name, &name_length, nullptr, nullptr, nullptr, nullptr) !=
            ERROR_SUCCESS) {
            break;
        }
        HKEY sub = nullptr;
        if (RegOpenKeyExW(root, name, 0, KEY_READ, &sub) != ERROR_SUCCESS) {
            continue;
        }
        wchar_t value[MAX_PATH * 2]{};
        DWORD value_size = sizeof(value);
        DWORD type = 0;
        const LONG query = RegQueryValueExW(sub, nullptr, nullptr, &type,
                                            reinterpret_cast<LPBYTE>(value), &value_size);
        RegCloseKey(sub);
        if (query != ERROR_SUCCESS || (type != REG_SZ && type != REG_EXPAND_SZ) ||
            value[0] == L'\0') {
            continue;
        }
        std::wstring expanded = value;
        if (expanded.find(L'%') != std::wstring::npos) {
            wchar_t buffer[MAX_PATH * 4]{};
            const DWORD length = ExpandEnvironmentStringsW(expanded.c_str(), buffer,
                                                           static_cast<DWORD>(std::size(buffer)));
            if (length > 0 && length <= std::size(buffer)) {
                expanded = buffer;
            }
        }
        RawShortcut shortcut;
        shortcut.path = std::filesystem::path(expanded);
        shortcut.title = shortcut.path.stem().wstring();
        shortcut.target = expanded;
        if (shortcut.title.empty()) {
            continue;
        }
        out.push_back(std::move(shortcut));
    }
    RegCloseKey(root);
}

bool activate_packaged_app(const std::wstring& aumid) {
    IApplicationActivationManager* manager = nullptr;
    if (SUCCEEDED(CoCreateInstance(CLSID_ApplicationActivationManager, nullptr,
                                   CLSCTX_LOCAL_SERVER, IID_PPV_ARGS(&manager)))) {
        DWORD process_id = 0;
        const HRESULT hr =
            manager->ActivateApplication(aumid.c_str(), nullptr, AO_NONE, &process_id);
        manager->Release();
        if (SUCCEEDED(hr)) {
            return true;
        }
    }
    return open_shell_target(L"shell:AppsFolder\\" + aumid);
}

RunFunction open_packaged(const std::wstring& app_id) {
    return [app_id](std::wstring& error) {
        if (!activate_packaged_app(app_id)) {
            error = L"Could not start '" + app_id + L"'";
            return false;
        }
        return true;
    };
}

void collect_packaged_apps(std::vector<LauncherEntry>& out) {
    IShellItem* apps = nullptr;
    if (FAILED(SHCreateItemFromParsingName(L"shell:AppsFolder", nullptr, IID_PPV_ARGS(&apps)))) {
        return;
    }
    IEnumShellItems* enumerator = nullptr;
    if (FAILED(apps->BindToHandler(nullptr, BHID_EnumItems, IID_PPV_ARGS(&enumerator)))) {
        apps->Release();
        return;
    }
    std::set<std::wstring> seen;
    for (const LauncherEntry& existing : out) {
        seen.insert(lower_text(existing.title));
    }
    IShellItem* item = nullptr;
    while (out.size() < kMaxAppEntries && enumerator->Next(1, &item, nullptr) == S_OK) {
        PWSTR name = nullptr;
        PWSTR aumid = nullptr;
        const bool has_name = SUCCEEDED(item->GetDisplayName(SIGDN_NORMALDISPLAY, &name)) &&
                              name != nullptr && name[0] != L'\0';
        const bool has_aumid = SUCCEEDED(item->GetDisplayName(SIGDN_PARENTRELATIVE, &aumid)) &&
                               aumid != nullptr && wcsstr(aumid, L"!") != nullptr;
        if (has_name && has_aumid && seen.insert(lower_text(name)).second) {
            LauncherEntry entry;
            entry.id = L"app:aumid:" + lower_text(aumid);
            entry.title = name;
            entry.subtitle = L"Packaged app";
            entry.symbol = result_type_symbol(ResultType::App);
            entry.icon_source = L"shell:AppsFolder\\" + std::wstring(aumid);
            entry.type = ResultType::App;
            const std::wstring app_id = aumid;
            entry.run = open_packaged(app_id);
            entry.quick_actions.push_back(make_quick(
                L"Open", name, result_type_symbol(ResultType::App), open_packaged(app_id)));
            entry.quick_actions.push_back(make_quick(
                L"App settings", L"Settings", L"\uE713", [](std::wstring& error) {
                    if (!open_shell_target(L"ms-settings:appsfeatures")) {
                        error = L"Could not open app settings";
                        return false;
                    }
                    return true;
                }));
            cap_entry(entry);
            out.push_back(std::move(entry));
        }
        if (name != nullptr) {
            CoTaskMemFree(name);
        }
        if (aumid != nullptr) {
            CoTaskMemFree(aumid);
        }
        item->Release();
        item = nullptr;
    }
    enumerator->Release();
    apps->Release();
}

} // namespace

bool open_shell_target(const std::wstring& target, const wchar_t* verb) {
    if (target.empty()) {
        return false;
    }
    const HINSTANCE result =
        ShellExecuteW(nullptr, verb, target.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    return reinterpret_cast<INT_PTR>(result) > 32;
}

std::wstring resolve_lnk_target(const std::filesystem::path& lnk) {
    IShellLinkW* link = nullptr;
    if (FAILED(CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER,
                                IID_PPV_ARGS(&link)))) {
        return {};
    }
    std::wstring target;
    IPersistFile* file = nullptr;
    if (SUCCEEDED(link->QueryInterface(IID_PPV_ARGS(&file)))) {
        if (SUCCEEDED(file->Load(lnk.c_str(), STGM_READ))) {
            wchar_t buffer[MAX_PATH * 2]{};
            if (SUCCEEDED(link->GetPath(buffer, static_cast<int>(std::size(buffer)), nullptr,
                                        SLGP_RAWPATH))) {
                target = buffer;
            }
        }
        file->Release();
    }
    link->Release();
    return target;
}

std::vector<LauncherEntry> make_app_entries(std::vector<RawShortcut> shortcuts) {
    std::map<std::wstring, std::vector<RawShortcut>> groups;
    for (RawShortcut& shortcut : shortcuts) {
        const std::wstring key =
            shortcut.target.empty() ? lower_text(shortcut.path.wstring()) : lower_text(shortcut.target);
        groups[key].push_back(std::move(shortcut));
    }
    std::vector<LauncherEntry> entries;
    for (auto& [key, group] : groups) {
        (void)key;
        std::sort(group.begin(), group.end(), [](const RawShortcut& a, const RawShortcut& b) {
            return lower_text(a.title) < lower_text(b.title);
        });
        const RawShortcut& main = group.front();
        LauncherEntry entry;
        entry.id = L"app:" + lower_text(main.path.wstring());
        entry.title = main.title;
        entry.subtitle = L"App";
        entry.symbol = result_type_symbol(ResultType::App);
        entry.icon_source = main.path.wstring();
        entry.type = ResultType::App;
        entry.run = open_path_run(main.path);
        entry.secondary = open_path_run(main.path, L"runas");
        entry.quick_actions.push_back(make_quick(L"Open", main.title,
                                                 result_type_symbol(ResultType::App),
                                                 entry.run));
        entry.quick_actions.push_back(make_quick(L"Open file location", L"Explorer", L"\uE838",
                                                 open_location_of(main.path)));
        entry.quick_actions.push_back(make_quick(L"Run as administrator", L"Elevated start",
                                                 L"\uE7EF", entry.secondary));
        cap_entry(entry);
        entries.push_back(std::move(entry));

        // Additional shortcuts for the same target become shortcut entries, up to 10.
        const std::size_t extra = std::min(group.size() - 1, kMaxShortcuts);
        for (std::size_t i = 1; i <= extra; ++i) {
            const RawShortcut& shortcut = group[i];
            LauncherEntry other;
            other.id = L"app:" + lower_text(shortcut.path.wstring());
            other.title = shortcut.title;
            other.subtitle = L"Shortcut";
            other.symbol = result_type_symbol(ResultType::App);
            other.icon_source = shortcut.path.wstring();
            other.type = ResultType::App;
            other.run = open_path_run(shortcut.path);
            other.secondary = open_path_run(shortcut.path, L"runas");
            other.quick_actions.push_back(make_quick(L"Open", other.title,
                                                     result_type_symbol(ResultType::App),
                                                     other.run));
            other.quick_actions.push_back(make_quick(L"Open file location", L"Explorer",
                                                     L"\uE838", open_location_of(shortcut.path)));
            other.quick_actions.push_back(make_quick(L"Run as administrator", L"Elevated start",
                                                     L"\uE7EF", other.secondary));
            cap_entry(other);
            entries.push_back(std::move(other));
        }
    }
    return entries;
}

void AppProvider::refresh() {
    entries_.clear();
    ComScope com;
    std::vector<RawShortcut> raw;
    const std::filesystem::path user = known_folder(FOLDERID_Programs);
    const std::filesystem::path common = known_folder(FOLDERID_CommonPrograms);
    if (!user.empty()) {
        collect_shortcuts_at(user, 0, raw);
    }
    if (!common.empty()) {
        collect_shortcuts_at(common, 0, raw);
    }
    collect_app_paths(raw);
    entries_ = make_app_entries(std::move(raw));
    collect_packaged_apps(entries_);
    std::sort(entries_.begin(), entries_.end(), [](const LauncherEntry& a, const LauncherEntry& b) {
        const std::wstring left = lower_text(a.title);
        const std::wstring right = lower_text(b.title);
        if (left != right) {
            return left < right;
        }
        return a.id < b.id;
    });
    // Duplicate shortcuts from the user and common Start Menu share a title: keep the first.
    std::set<std::wstring> seen;
    entries_.erase(std::remove_if(entries_.begin(), entries_.end(),
                                  [&](const LauncherEntry& entry) {
                                      const std::wstring key =
                                          lower_text(entry.title) + L"|" + lower_text(entry.subtitle);
                                      return !seen.insert(key).second;
                                  }),
                   entries_.end());
}

} // namespace island::launcher
