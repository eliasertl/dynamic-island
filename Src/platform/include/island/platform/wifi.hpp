#pragma once

#include <string>
#include <vector>

namespace island::platform {

/// Current Wi-Fi radio and connection state.
struct WifiState {
    bool available = false; // a Wi-Fi adapter exists
    bool on = false;        // the Wi-Fi radio is on
    bool connected = false; // associated with a network
    std::wstring ssid;      // connected SSID (empty when not connected)
};

/// One visible Wi-Fi network from a scan.
struct WifiNetwork {
    std::wstring ssid;
    int signal = 0;       // 0..100 signal quality
    bool secured = false; // needs a password or key
    bool connected = false;
    bool has_profile = false; // a saved Windows profile exists for this SSID
};

/// Read the Wi-Fi radio and connection state. Blocking; call off the UI thread.
WifiState get_wifi_state();

/// Scan visible networks (native WLAN API). Blocking; call off the UI thread.
bool list_wifi_networks(std::vector<WifiNetwork>& out, std::wstring& error);

/// Connect to a network. A saved profile or an open network connects at once; otherwise
/// `password` is used to create a profile for a secured network first. Blocking.
bool connect_wifi(const std::wstring& ssid, const std::wstring& password, std::wstring& error);

/// Disconnect the current Wi-Fi network. Blocking.
bool disconnect_wifi(std::wstring& error);

/// Turn the Wi-Fi radio on or off. Blocking; call off the UI thread.
bool set_wifi_radio(bool on, std::string& error);

} // namespace island::platform
