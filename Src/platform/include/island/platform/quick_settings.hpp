#pragma once

#include <string>

namespace island::platform {

/// State of one quick toggle in the Control Panel flyout.
struct ToggleState {
    bool available = false;
    bool on = false;
    std::wstring detail;
};

struct RadioStates {
    ToggleState wifi;
    ToggleState bluetooth;
    ToggleState airplane;
};

/// Blocking WinRT radio read (Windows.Devices.Radios). Call off the UI thread.
/// Airplane is on when every known radio is off.
RadioStates get_radio_states();

/// Name of the Wi-Fi network the default connection profile is on (empty when not connected
/// or Wi-Fi is off). Blocking WinRT call; call off the UI thread.
std::wstring get_wifi_ssid();

/// Set the radio states. airplane_on turns Wi-Fi, Bluetooth and mobile broadband off.
/// Otherwise Wi-Fi and Bluetooth follow the arguments and mobile broadband stays as it is.
bool set_radio(bool wifi_on, bool bluetooth_on, bool airplane_on, std::string& error);

/// Windows "dark mode for apps" (AppsUseLightTheme).
ToggleState get_dark_mode();
bool set_dark_mode(bool on);

/// Windows Night Light state and toggle through the CloudStore state blob.
/// Available only when the key exists (Windows creates it after Night Light was set up).
ToggleState get_night_light();
bool set_night_light(bool on);

/// Windows 11 Focus session (Do Not Disturb) through FocusSessionManager.
ToggleState get_focus();
bool set_focus(bool on);

/// Nearby Sharing state from the Windows CDP setting. available is false when Windows has
/// never set it up; use the nearby sharing settings page to change it.
ToggleState get_nearby_sharing();

/// Open a Windows settings page (for example "ms-settings:nearbysharing").
bool open_settings_page(const wchar_t* uri);

/// Live desktop shortcut grid in DIPs. One widget cell equals one desktop grid cell:
/// cell plus gap equals the Windows icon spacing; the gap is the 8 DIP harmonic step.
struct DesktopGrid {
    float cell_size = 64.0f;
    float gap = 8.0f;
};
DesktopGrid desktop_grid(float dpi);

} // namespace island::platform
