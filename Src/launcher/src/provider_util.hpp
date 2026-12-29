#pragma once

#include "island/launcher/action_registry.hpp"

#include <objbase.h>
#include <shellapi.h>
#include <shlobj.h>
#include <windows.h>

#include <algorithm>
#include <cwctype>
#include <filesystem>
#include <string>
#include <string_view>

namespace island::launcher::detail {

struct ComScope {
    bool initialized = false;
    ComScope() {
        initialized = SUCCEEDED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED));
    }
    ~ComScope() {
        if (initialized) {
            CoUninitialize();
        }
    }
    ComScope(const ComScope&) = delete;
    ComScope& operator=(const ComScope&) = delete;
};

inline std::wstring lower_text(std::wstring_view text) {
    std::wstring out(text);
    std::transform(out.begin(), out.end(), out.begin(),
                   [](wchar_t c) { return static_cast<wchar_t>(towlower(c)); });
    return out;
}

inline std::filesystem::path known_folder(REFKNOWNFOLDERID id) {
    PWSTR raw = nullptr;
    if (FAILED(SHGetKnownFolderPath(id, KF_FLAG_DEFAULT, nullptr, &raw)) || raw == nullptr) {
        return {};
    }
    std::filesystem::path result(raw);
    CoTaskMemFree(raw);
    return result;
}

inline QuickAction make_quick(const std::wstring& title, const std::wstring& subtitle,
                              const std::wstring& symbol, RunFunction run) {
    QuickAction action;
    action.title = title;
    action.subtitle = subtitle;
    action.symbol = symbol;
    action.run = std::move(run);
    return action;
}

inline RunFunction open_location_of(const std::filesystem::path& path) {
    const std::wstring target = path.wstring();
    return [target](std::wstring& error) {
        const std::wstring arguments = L"/select,\"" + target + L"\"";
        const HINSTANCE result = ShellExecuteW(nullptr, L"open", L"explorer.exe", arguments.c_str(),
                                               nullptr, SW_SHOWNORMAL);
        if (reinterpret_cast<INT_PTR>(result) <= 32) {
            error = L"Could not open the file location";
            return false;
        }
        return true;
    };
}

inline RunFunction open_path_run(const std::filesystem::path& path, const wchar_t* verb = nullptr) {
    const std::wstring target = path.wstring();
    const std::wstring verb_copy = verb == nullptr ? L"" : verb;
    return [target, verb_copy](std::wstring& error) {
        const HINSTANCE result =
            ShellExecuteW(nullptr, verb_copy.empty() ? nullptr : verb_copy.c_str(), target.c_str(),
                          nullptr, nullptr, SW_SHOWNORMAL);
        if (reinterpret_cast<INT_PTR>(result) <= 32) {
            error = verb_copy.empty() ? L"Could not open '" + target + L"'"
                                      : L"Could not run '" + target + L"' as administrator";
            return false;
        }
        return true;
    };
}

} // namespace island::launcher::detail
