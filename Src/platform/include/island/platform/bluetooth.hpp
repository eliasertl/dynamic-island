#pragma once

#include <string>
#include <vector>

namespace island::platform {

/// Bluetooth radio state.
struct BluetoothState {
    bool available = false;
    bool on = false;
    bool connected = false; // at least one paired device is connected
};

/// One paired Bluetooth device.
struct BluetoothDevice {
    std::wstring id;      // Windows device id (DeviceInformation.Id)
    std::wstring address; // Bluetooth MAC address like "AA:BB:CC:DD:EE:FF"
    std::wstring name;
    std::wstring kind; // short type label ("Headphones", "Speaker", "Phone", ...)
    bool connected = false;
    bool audio = false; // paired audio device (connect/disconnect supported)
};

/// Read the Bluetooth radio state. Blocking; call off the UI thread.
BluetoothState get_bluetooth_state();

/// List paired Bluetooth devices. Blocking; call off the UI thread.
bool list_bluetooth_devices(std::vector<BluetoothDevice>& out, std::wstring& error);

/// Connect or disconnect a paired audio device through the undocumented
/// BluetoothSetServiceState export of bthprops.cpl (A2DP/HFP services). Returns false and
/// fills error when the device has no connectable audio service or Windows refuses.
/// Blocking; call off the UI thread.
bool set_bluetooth_device_connected(const BluetoothDevice& device, bool connect,
                                    std::wstring& error);

/// Turn the Bluetooth radio on or off. Blocking; call off the UI thread.
bool set_bluetooth_radio(bool on, std::string& error);

} // namespace island::platform
