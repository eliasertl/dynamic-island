#include "island/platform/quick_settings.hpp"

#include <winrt/Windows.Devices.Radios.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Networking.Connectivity.h>
#include <winrt/Windows.UI.Shell.h>

#include <windows.h>

#include <shellapi.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace island::platform {
namespace {

using winrt::Windows::Devices::Radios::Radio;
using winrt::Windows::Devices::Radios::RadioAccessStatus;
using winrt::Windows::Devices::Radios::RadioKind;
using winrt::Windows::Devices::Radios::RadioState;

constexpr wchar_t kPersonalizeKey[] =
    L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize";
constexpr wchar_t kNightLightKey[] =
    L"Software\\Microsoft\\Windows\\CurrentVersion\\CloudStore\\Store\\Cache\\DefaultAccount\\"
    L"$$windows.data.bluelightreduction.bluelightreductionstate\\Current";

void init_winrt() {
    try {
        winrt::init_apartment(winrt::apartment_type::multi_threaded);
    } catch (...) {
        // Already initialized on this thread (or no WinRT): calls below still work or throw
        // and are caught by their callers.
    }
}

bool read_reg_dword(HKEY root, const wchar_t* subkey, const wchar_t* name, DWORD& out) {
    DWORD value = 0;
    DWORD size = sizeof(value);
    DWORD type = 0;
    const LONG status = RegGetValueW(root, subkey, name, RRF_RT_REG_DWORD, &type, &value, &size);
    if (status != ERROR_SUCCESS) {
        return false;
    }
    out = value;
    return true;
}

bool write_reg_dword(HKEY root, const wchar_t* subkey, const wchar_t* name, DWORD value) {
    HKEY key = nullptr;
    if (RegCreateKeyExW(root, subkey, 0, nullptr, 0, KEY_SET_VALUE, nullptr, &key, nullptr) !=
        ERROR_SUCCESS) {
        return false;
    }
    const LONG status = RegSetValueExW(key, name, 0, REG_DWORD,
                                       reinterpret_cast<const BYTE*>(&value), sizeof(value));
    RegCloseKey(key);
    return status == ERROR_SUCCESS;
}

void broadcast_setting_change(const wchar_t* area) {
    DWORD_PTR result = 0;
    SendMessageTimeoutW(HWND_BROADCAST, WM_SETTINGCHANGE, 0, reinterpret_cast<LPARAM>(area),
                        SMTO_ABORTIFHUNG, 2000, &result);
}

/// True when Windows lets this app control radios. Unpackaged desktop apps are allowed.
bool radio_access_allowed() {
    try {
        return winrt::Windows::Devices::Radios::Radio::RequestAccessAsync().get() ==
               RadioAccessStatus::Allowed;
    } catch (...) {
        return false;
    }
}

} // namespace

RadioStates get_radio_states() {
    RadioStates states;
    init_winrt();
    try {
        if (!radio_access_allowed()) {
            return states;
        }
        const auto radios = Radio::GetRadiosAsync().get();
        bool any = false;
        bool any_on = false;
        bool wifi_seen = false;
        bool bt_seen = false;
        for (const Radio& radio : radios) {
            RadioKind kind = RadioKind::Other;
            RadioState state = RadioState::Disabled;
            try {
                kind = radio.Kind();
                state = radio.State();
            } catch (...) {
                continue;
            }
            if (kind == RadioKind::Other) {
                continue;
            }
            any = true;
            const bool on = state == RadioState::On;
            any_on = any_on || on;
            if (kind == RadioKind::WiFi) {
                wifi_seen = true;
                states.wifi.available = true;
                states.wifi.on = on;
                states.wifi.detail = on ? L"On" : L"Off";
            } else if (kind == RadioKind::Bluetooth) {
                bt_seen = true;
                states.bluetooth.available = true;
                states.bluetooth.on = on;
                states.bluetooth.detail = on ? L"On" : L"Off";
            }
        }
        if (any) {
            states.airplane.available = true;
            states.airplane.on = !any_on;
            states.airplane.detail = states.airplane.on ? L"On" : L"Off";
        }
        (void)wifi_seen;
        (void)bt_seen;
    } catch (...) {
        // WinRT unavailable or access denied: the toggles show their unavailable state.
    }
    return states;
}

bool set_radio(bool wifi_on, bool bluetooth_on, bool airplane_on, std::string& error) {
    init_winrt();
    try {
        if (!radio_access_allowed()) {
            error = "radio access is not allowed";
            return false;
        }
        const auto radios = Radio::GetRadiosAsync().get();
        bool changed = false;
        for (const Radio& radio : radios) {
            RadioKind kind = RadioKind::Other;
            try {
                kind = radio.Kind();
            } catch (...) {
                continue;
            }
            if (kind == RadioKind::Other) {
                continue;
            }
            RadioState target = RadioState::Off;
            if (airplane_on) {
                target = RadioState::Off;
            } else if (kind == RadioKind::WiFi) {
                target = wifi_on ? RadioState::On : RadioState::Off;
            } else if (kind == RadioKind::Bluetooth) {
                target = bluetooth_on ? RadioState::On : RadioState::Off;
            } else {
                continue; // mobile broadband keeps its state outside airplane mode
            }
            try {
                if (radio.State() != target) {
                    radio.SetStateAsync(target).get();
                    changed = true;
                }
            } catch (...) {
                error = "could not change the radio state";
                return false;
            }
        }
        (void)changed;
        return true;
    } catch (...) {
        error = "radios are not available";
        return false;
    }
}

std::wstring get_wifi_ssid() {
    init_winrt();
    try {
        const auto profile = winrt::Windows::Networking::Connectivity::NetworkInformation::
            GetInternetConnectionProfile();
        if (profile == nullptr || !profile.IsWlanConnectionProfile()) {
            return {};
        }
        const auto details = profile.WlanConnectionProfileDetails();
        if (details == nullptr) {
            return {};
        }
        return std::wstring(details.GetConnectedSsid());
    } catch (...) {
        return {};
    }
}

ToggleState get_dark_mode() {
    ToggleState state;
    DWORD apps_light = 1;
    if (!read_reg_dword(HKEY_CURRENT_USER, kPersonalizeKey, L"AppsUseLightTheme", apps_light)) {
        return state;
    }
    state.available = true;
    state.on = apps_light == 0;
    state.detail = state.on ? L"On" : L"Off";
    return state;
}

bool set_dark_mode(bool on) {
    if (!write_reg_dword(HKEY_CURRENT_USER, kPersonalizeKey, L"AppsUseLightTheme", on ? 0u : 1u)) {
        return false;
    }
    broadcast_setting_change(L"ImmersiveColorSet");
    return true;
}

ToggleState get_night_light() {
    ToggleState state;
    DWORD type = 0;
    DWORD size = 0;
    if (RegGetValueW(HKEY_CURRENT_USER, kNightLightKey, L"Data", RRF_RT_REG_BINARY, &type, nullptr,
                     &size) != ERROR_SUCCESS ||
        size < 25) {
        return state;
    }
    std::vector<BYTE> data(size, 0);
    if (RegGetValueW(HKEY_CURRENT_USER, kNightLightKey, L"Data", RRF_RT_REG_BINARY, &type,
                     data.data(), &size) != ERROR_SUCCESS ||
        data.size() < 25) {
        return state;
    }
    state.available = true;
    state.on = data[18] == 0x15;
    state.detail = state.on ? L"On" : L"Off";
    return state;
}

bool set_night_light(bool on) {
    DWORD type = 0;
    DWORD size = 0;
    if (RegGetValueW(HKEY_CURRENT_USER, kNightLightKey, L"Data", RRF_RT_REG_BINARY, &type, nullptr,
                     &size) != ERROR_SUCCESS ||
        size < 25) {
        return false;
    }
    std::vector<BYTE> data(size, 0);
    if (RegGetValueW(HKEY_CURRENT_USER, kNightLightKey, L"Data", RRF_RT_REG_BINARY, &type,
                     data.data(), &size) != ERROR_SUCCESS ||
        data.size() < 25) {
        return false;
    }
    // The CloudStore blob marks the on state with 0x15 and the off state with 0x13 at byte 18.
    // Bytes 23 and 24 carry the active flag Windows itself rewrites on every change.
    data[18] = on ? 0x15 : 0x13;
    data[19] = 0x10;
    data[23] = 0x10;
    data[24] = 0x00;
    HKEY key = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, kNightLightKey, 0, KEY_SET_VALUE, &key) != ERROR_SUCCESS) {
        return false;
    }
    const LONG status =
        RegSetValueExW(key, L"Data", 0, REG_BINARY, data.data(), static_cast<DWORD>(data.size()));
    RegCloseKey(key);
    if (status != ERROR_SUCCESS) {
        return false;
    }
    broadcast_setting_change(L"ImmersiveColorSet");
    return true;
}

ToggleState get_focus() {
    ToggleState state;
    init_winrt();
    try {
        const auto manager = winrt::Windows::UI::Shell::FocusSessionManager::GetDefault();
        if (manager == nullptr) {
            return state;
        }
        state.available = true;
        state.on = manager.IsFocusActive();
        state.detail = state.on ? L"On" : L"Off";
    } catch (...) {
        // Focus sessions need Windows 11; older builds report the toggle as unavailable.
    }
    return state;
}

bool set_focus(bool on) {
    init_winrt();
    try {
        const auto manager = winrt::Windows::UI::Shell::FocusSessionManager::GetDefault();
        if (manager == nullptr) {
            return false;
        }
        const bool active = manager.IsFocusActive();
        if (on && !active) {
            manager.TryStartFocusSession();
            return true;
        }
        if (!on && active) {
            manager.DeactivateFocus();
            return true;
        }
        return true;
    } catch (...) {
        return false;
    }
}

ToggleState get_nearby_sharing() {
    ToggleState state;
    constexpr wchar_t kCdpKey[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\CDP";
    DWORD policy = 0;
    if (!read_reg_dword(HKEY_CURRENT_USER, kCdpKey, L"NearShareChannelUserAuthzPolicy", policy)) {
        return state;
    }
    state.available = true;
    state.on = policy != 0;
    state.detail = state.on ? L"On" : L"Off";
    return state;
}

bool open_settings_page(const wchar_t* uri) {
    if (uri == nullptr || uri[0] == L'\0') {
        return false;
    }
    const HINSTANCE result = ShellExecuteW(nullptr, L"open", uri, nullptr, nullptr, SW_SHOWNORMAL);
    return reinterpret_cast<INT_PTR>(result) > 32;
}

DesktopGrid desktop_grid(float dpi) {
    DesktopGrid grid;
    if (dpi <= 0.0f) {
        dpi = 96.0f;
    }
    ICONMETRICS metrics{};
    metrics.cbSize = sizeof(metrics);
    if (SystemParametersInfoW(SPI_GETICONMETRICS, sizeof(metrics), &metrics, 0)) {
        const int spacing = std::max(metrics.iHorzSpacing, metrics.iVertSpacing);
        if (spacing >= 32) {
            const float spacing_dip = std::round(static_cast<float>(spacing) * 96.0f / dpi);
            grid.cell_size = std::clamp(spacing_dip - grid.gap, 32.0f, 152.0f);
        }
    }
    return grid;
}

} // namespace island::platform
