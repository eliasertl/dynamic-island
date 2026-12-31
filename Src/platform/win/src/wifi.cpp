#include "island/platform/wifi.hpp"

#include "island/platform/quick_settings.hpp"

#include <windows.h>
#include <wlanapi.h>

#include <algorithm>
#include <chrono>
#include <map>
#include <string>
#include <thread>
#include <vector>

namespace island::platform {
namespace {

std::wstring xml_escape(const std::wstring& text) {
    std::wstring out;
    out.reserve(text.size());
    for (const wchar_t ch : text) {
        switch (ch) {
        case L'&':
            out += L"&amp;";
            break;
        case L'<':
            out += L"&lt;";
            break;
        case L'>':
            out += L"&gt;";
            break;
        case L'"':
            out += L"&quot;";
            break;
        case L'\'':
            out += L"&apos;";
            break;
        default:
            out.push_back(ch);
            break;
        }
    }
    return out;
}

std::wstring ssid_to_wide(const DOT11_SSID& ssid) {
    const int length = std::min<int>(static_cast<int>(ssid.uSSIDLength), 32);
    if (length <= 0) {
        return {};
    }
    const int wide_length = MultiByteToWideChar(
        CP_UTF8, 0, reinterpret_cast<const char*>(ssid.ucSSID), length, nullptr, 0);
    if (wide_length <= 0) {
        return {};
    }
    std::wstring out(static_cast<std::size_t>(wide_length), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, reinterpret_cast<const char*>(ssid.ucSSID), length, out.data(),
                        wide_length);
    return out;
}

struct WlanHandle {
    HANDLE handle = nullptr;
    ~WlanHandle() {
        if (handle != nullptr) {
            WlanCloseHandle(handle, nullptr);
        }
    }
};

bool open_wlan(WlanHandle& out, std::wstring& error) {
    DWORD negotiated = 0;
    const DWORD result = WlanOpenHandle(2, nullptr, &negotiated, &out.handle);
    if (result != ERROR_SUCCESS || out.handle == nullptr) {
        error = L"the Windows WLAN service is not available";
        return false;
    }
    return true;
}

bool first_interface(HANDLE handle, GUID& guid, std::wstring& error) {
    PWLAN_INTERFACE_INFO_LIST list = nullptr;
    if (WlanEnumInterfaces(handle, nullptr, &list) != ERROR_SUCCESS || list == nullptr) {
        error = L"could not list the wireless adapters";
        return false;
    }
    bool found = false;
    // Prefer a connected interface, otherwise use the first one.
    for (DWORD i = 0; i < list->dwNumberOfItems; ++i) {
        const WLAN_INTERFACE_INFO& info = list->InterfaceInfo[i];
        if (!found) {
            guid = info.InterfaceGuid;
            found = true;
        }
        if (info.isState == wlan_interface_state_connected) {
            guid = info.InterfaceGuid;
            break;
        }
    }
    WlanFreeMemory(list);
    if (!found) {
        error = L"no wireless adapter found";
        return false;
    }
    return true;
}

std::wstring build_profile_xml(const std::wstring& ssid, const std::wstring& password,
                               bool secured) {
    const std::wstring escaped = xml_escape(ssid);
    const std::wstring key = xml_escape(password);
    std::wstring xml =
        L"<?xml version=\"1.0\"?>\r\n"
        L"<WLANProfile xmlns=\"http://www.microsoft.com/networking/WLAN/profile/v1\">\r\n"
        L"<name>" +
        escaped +
        L"</name>\r\n"
        L"<SSIDConfig><SSID><name>" +
        escaped +
        L"</name></SSID><nonBroadcast>false</nonBroadcast></SSIDConfig>\r\n"
        L"<connectionType>ESS</connectionType>\r\n"
        L"<connectionMode>auto</connectionMode>\r\n"
        L"<MSM><security><authEncryption>";
    if (secured) {
        xml += L"<authentication>WPA2PSK</authentication>\r\n"
               L"<encryption>AES</encryption>\r\n"
               L"<useOneX>false</useOneX>\r\n"
               L"</authEncryption>\r\n"
               L"<sharedKey><keyType>passPhrase</keyType>\r\n"
               L"<protected>false</protected>\r\n"
               L"<keyMaterial>" +
               key + L"</keyMaterial></sharedKey>\r\n";
    } else {
        xml += L"<authentication>open</authentication>\r\n"
               L"<encryption>none</encryption>\r\n"
               L"<useOneX>false</useOneX>\r\n"
               L"</authEncryption>\r\n";
    }
    xml += L"</security></MSM>\r\n</WLANProfile>\r\n";
    return xml;
}

} // namespace

WifiState get_wifi_state() {
    WifiState state;
    const RadioStates radios = get_radio_states();
    state.available = radios.wifi.available;
    state.on = radios.wifi.on;
    if (state.on) {
        state.ssid = get_wifi_ssid();
        state.connected = !state.ssid.empty();
    }
    return state;
}

bool list_wifi_networks(std::vector<WifiNetwork>& out, std::wstring& error) {
    out.clear();
    error.clear();
    const RadioStates radios = get_radio_states();
    if (!radios.wifi.available || !radios.wifi.on) {
        error = L"Wi-Fi is off";
        return false;
    }
    WlanHandle wlan;
    if (!open_wlan(wlan, error)) {
        return false;
    }
    GUID guid{};
    if (!first_interface(wlan.handle, guid, error)) {
        return false;
    }
    // Ask Windows for a fresh scan, then give the adapter a moment to report the results.
    WlanScan(wlan.handle, &guid, nullptr, nullptr, nullptr);
    std::this_thread::sleep_for(std::chrono::milliseconds(700));
    PWLAN_AVAILABLE_NETWORK_LIST list = nullptr;
    const DWORD result = WlanGetAvailableNetworkList(wlan.handle, &guid, 0, nullptr, &list);
    if (result != ERROR_SUCCESS || list == nullptr) {
        error = L"could not scan for Wi-Fi networks";
        return false;
    }
    std::map<std::wstring, WifiNetwork> unique;
    for (DWORD i = 0; i < list->dwNumberOfItems; ++i) {
        const WLAN_AVAILABLE_NETWORK& item = list->Network[i];
        if (item.dot11Ssid.uSSIDLength == 0 || item.bNetworkConnectable == FALSE) {
            continue;
        }
        const std::wstring ssid = ssid_to_wide(item.dot11Ssid);
        if (ssid.empty()) {
            continue;
        }
        WifiNetwork network;
        network.ssid = ssid;
        network.signal = std::clamp<int>(static_cast<int>(item.wlanSignalQuality), 0, 100);
        network.secured = item.bSecurityEnabled != FALSE;
        network.connected = (item.dwFlags & WLAN_AVAILABLE_NETWORK_CONNECTED) != 0;
        network.has_profile = (item.dwFlags & WLAN_AVAILABLE_NETWORK_HAS_PROFILE) != 0;
        const auto it = unique.find(ssid);
        if (it == unique.end() || network.connected || network.signal > it->second.signal) {
            if (it != unique.end()) {
                network.connected = network.connected || it->second.connected;
                network.has_profile = network.has_profile || it->second.has_profile;
            }
            unique[ssid] = network;
        }
    }
    WlanFreeMemory(list);
    out.reserve(unique.size());
    for (auto& [ssid, network] : unique) {
        (void)ssid;
        out.push_back(std::move(network));
    }
    std::sort(out.begin(), out.end(), [](const WifiNetwork& a, const WifiNetwork& b) {
        if (a.connected != b.connected) {
            return a.connected;
        }
        return a.signal > b.signal;
    });
    return true;
}

bool connect_wifi(const std::wstring& ssid, const std::wstring& password, std::wstring& error) {
    error.clear();
    if (ssid.empty()) {
        error = L"no network selected";
        return false;
    }
    WlanHandle wlan;
    if (!open_wlan(wlan, error)) {
        return false;
    }
    GUID guid{};
    if (!first_interface(wlan.handle, guid, error)) {
        return false;
    }
    // A saved profile connects directly; the profile name is the SSID.
    PWLAN_PROFILE_INFO_LIST profiles = nullptr;
    bool profile_exists = false;
    if (WlanGetProfileList(wlan.handle, &guid, nullptr, &profiles) == ERROR_SUCCESS &&
        profiles != nullptr) {
        for (DWORD i = 0; i < profiles->dwNumberOfItems; ++i) {
            if (ssid == profiles->ProfileInfo[i].strProfileName) {
                profile_exists = true;
                break;
            }
        }
        WlanFreeMemory(profiles);
    }
    if (!profile_exists) {
        // Find the visible network to see if it is secured.
        bool found = false;
        bool secured = false;
        PWLAN_AVAILABLE_NETWORK_LIST list = nullptr;
        if (WlanGetAvailableNetworkList(wlan.handle, &guid, 0, nullptr, &list) == ERROR_SUCCESS &&
            list != nullptr) {
            for (DWORD i = 0; i < list->dwNumberOfItems; ++i) {
                const WLAN_AVAILABLE_NETWORK& item = list->Network[i];
                if (ssid_to_wide(item.dot11Ssid) == ssid) {
                    found = true;
                    secured = item.bSecurityEnabled != FALSE;
                    break;
                }
            }
            WlanFreeMemory(list);
        }
        if (!found) {
            error = L"the network is no longer in range";
            return false;
        }
        if (secured && password.empty()) {
            error = L"this network needs a password";
            return false;
        }
        const std::wstring xml = build_profile_xml(ssid, password, secured);
        DWORD reason = 0;
        const DWORD set_result =
            WlanSetProfile(wlan.handle, &guid, 0, xml.c_str(), nullptr, TRUE, nullptr, &reason);
        if (set_result != ERROR_SUCCESS) {
            error = secured ? L"the password is not correct" : L"could not save the Wi-Fi profile";
            return false;
        }
    }
    WLAN_CONNECTION_PARAMETERS params{};
    params.wlanConnectionMode = wlan_connection_mode_profile;
    params.strProfile = ssid.c_str();
    params.pDot11Ssid = nullptr;
    params.pDesiredBssidList = nullptr;
    params.dot11BssType = dot11_BSS_type_any;
    params.dwFlags = 0;
    const DWORD connect_result = WlanConnect(wlan.handle, &guid, &params, nullptr);
    if (connect_result != ERROR_SUCCESS) {
        error = L"could not connect to the network";
        return false;
    }
    return true;
}

bool disconnect_wifi(std::wstring& error) {
    error.clear();
    WlanHandle wlan;
    if (!open_wlan(wlan, error)) {
        return false;
    }
    GUID guid{};
    if (!first_interface(wlan.handle, guid, error)) {
        return false;
    }
    const DWORD result = WlanDisconnect(wlan.handle, &guid, nullptr);
    if (result != ERROR_SUCCESS) {
        error = L"could not disconnect";
        return false;
    }
    return true;
}

bool set_wifi_radio(bool on, std::string& error) {
    const RadioStates radios = get_radio_states();
    return set_radio(on, radios.bluetooth.on, false, error);
}

} // namespace island::platform
