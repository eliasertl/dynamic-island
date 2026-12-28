#include "island/platform/autostart.hpp"

#include <windows.h>

namespace island::platform {
namespace {

constexpr wchar_t kRunKey[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
constexpr wchar_t kValueName[] = L"dynamic-island";

} // namespace

std::wstring current_executable_path() {
    std::wstring buffer(MAX_PATH, L'\0');
    for (;;) {
        const DWORD length =
            GetModuleFileNameW(nullptr, buffer.data(), static_cast<DWORD>(buffer.size()));
        if (length == 0) {
            return {};
        }
        if (length < buffer.size()) {
            buffer.resize(length);
            return buffer;
        }
        buffer.resize(buffer.size() * 2);
    }
}

bool set_autostart(bool enabled, std::string& error) {
    HKEY key = nullptr;
    const LONG open_status = RegCreateKeyExW(HKEY_CURRENT_USER, kRunKey, 0, nullptr, 0,
                                             KEY_SET_VALUE, nullptr, &key, nullptr);
    if (open_status != ERROR_SUCCESS) {
        error = "cannot open the Run key (error " + std::to_string(open_status) + ")";
        return false;
    }

    bool ok = false;
    if (enabled) {
        const std::wstring exe = current_executable_path();
        if (exe.empty()) {
            error = "cannot resolve the executable path";
        } else {
            const std::wstring command = L"\"" + exe + L"\"";
            const LONG status = RegSetValueExW(
                key, kValueName, 0, REG_SZ, reinterpret_cast<const BYTE*>(command.c_str()),
                static_cast<DWORD>((command.size() + 1) * sizeof(wchar_t)));
            if (status == ERROR_SUCCESS) {
                ok = true;
            } else {
                error = "cannot write the Run value (error " + std::to_string(status) + ")";
            }
        }
    } else {
        const LONG status = RegDeleteValueW(key, kValueName);
        if (status == ERROR_SUCCESS || status == ERROR_FILE_NOT_FOUND) {
            ok = true;
        } else {
            error = "cannot remove the Run value (error " + std::to_string(status) + ")";
        }
    }
    RegCloseKey(key);
    return ok;
}

bool is_autostart_enabled() {
    return RegGetValueW(HKEY_CURRENT_USER, kRunKey, kValueName, RRF_RT_REG_SZ, nullptr, nullptr,
                        nullptr) == ERROR_SUCCESS;
}

} // namespace island::platform
