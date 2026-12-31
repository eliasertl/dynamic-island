#include "island/platform/bluetooth.hpp"

#include "island/platform/quick_settings.hpp"

#include <winrt/Windows.Devices.Bluetooth.h>
#include <winrt/Windows.Devices.Enumeration.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Foundation.h>

#include <windows.h>

#include <bluetoothapis.h>

#include <algorithm>
#include <cwchar>
#include <cwctype>
#include <string>
#include <vector>

namespace island::platform {
namespace {

void init_winrt() {
    try {
        winrt::init_apartment(winrt::apartment_type::multi_threaded);
    } catch (...) {
        // Already initialized on this thread.
    }
}

bool is_hex(wchar_t ch) {
    return (ch >= L'0' && ch <= L'9') || (ch >= L'a' && ch <= L'f') || (ch >= L'A' && ch <= L'F');
}

/// Find the last "XX:XX:XX:XX:XX:XX" group in a device id and turn it into a Bluetooth
/// address value (AA:BB:..:FF -> 0xAABBCCDDEEFF).
bool parse_address(const std::wstring& id, unsigned long long& address, std::wstring& text) {
    constexpr std::size_t kLength = 17;
    if (id.size() < kLength) {
        return false;
    }
    for (std::size_t start = id.size() - kLength;; --start) {
        bool ok = id[start + 2] == L':' && id[start + 5] == L':' && id[start + 8] == L':' &&
                  id[start + 11] == L':' && id[start + 14] == L':';
        for (std::size_t i = 0; ok && i < kLength; ++i) {
            if ((i + 1) % 3 == 0) {
                continue;
            }
            ok = is_hex(id[start + i]);
        }
        if (ok) {
            text = id.substr(start, kLength);
            for (wchar_t& ch : text) {
                ch = static_cast<wchar_t>(std::towupper(ch));
            }
            unsigned long long value = 0;
            for (std::size_t i = 0; i < kLength; ++i) {
                if ((i + 1) % 3 == 0) {
                    continue;
                }
                const wchar_t ch = text[i];
                const unsigned digit = ch >= L'0' && ch <= L'9'
                                           ? static_cast<unsigned>(ch - L'0')
                                           : static_cast<unsigned>(ch - L'A' + 10);
                value = (value << 4) | digit;
            }
            address = value;
            return true;
        }
        if (start == 0) {
            break;
        }
    }
    return false;
}

std::wstring lower_wide(std::wstring text) {
    for (wchar_t& ch : text) {
        ch = static_cast<wchar_t>(std::towlower(ch));
    }
    return text;
}

void classify(const std::wstring& name, std::wstring& kind, bool& audio) {
    const std::wstring lower = lower_wide(name);
    auto has = [&](const wchar_t* word) { return lower.find(word) != std::wstring::npos; };
    audio = false;
    if (has(L"headphone") || has(L"headset") || has(L"airpods") || has(L"buds") ||
        has(L"earphone") || has(L"earbud") || has(L"beats") || has(L"wh-") || has(L"wf-")) {
        kind = L"Headphones";
        audio = true;
    } else if (has(L"speaker") || has(L"sound") || has(L"audio") || has(L"soundbar") ||
               has(L"homepod") || has(L"jbl") || has(L"bose")) {
        kind = L"Speaker";
        audio = true;
    } else if (has(L"keyboard")) {
        kind = L"Keyboard";
    } else if (has(L"mouse")) {
        kind = L"Mouse";
    } else if (has(L"controller") || has(L"gamepad") || has(L"xbox")) {
        kind = L"Controller";
    } else if (has(L"phone") || has(L"iphone") || has(L"galaxy") || has(L"pixel")) {
        kind = L"Phone";
    } else {
        kind = L"Bluetooth device";
    }
}

} // namespace

BluetoothState get_bluetooth_state() {
    BluetoothState state;
    const RadioStates radios = get_radio_states();
    state.available = radios.bluetooth.available;
    state.on = radios.bluetooth.on;
    if (!state.on) {
        return state;
    }
    init_winrt();
    try {
        using winrt::Windows::Devices::Bluetooth::BluetoothConnectionStatus;
        using WinBtDevice = winrt::Windows::Devices::Bluetooth::BluetoothDevice;
        using winrt::Windows::Devices::Enumeration::DeviceInformation;
        const auto selector = WinBtDevice::GetDeviceSelectorFromPairingState(true);
        const auto devices = DeviceInformation::FindAllAsync(selector).get();
        for (const DeviceInformation& info : devices) {
            try {
                const auto device = WinBtDevice::FromIdAsync(info.Id()).get();
                if (device != nullptr &&
                    device.ConnectionStatus() == BluetoothConnectionStatus::Connected) {
                    state.connected = true;
                    break;
                }
            } catch (...) {
                // Skip devices that cannot be opened.
            }
        }
    } catch (...) {
        // WinRT Bluetooth unavailable: report the radio state only.
    }
    return state;
}

bool list_bluetooth_devices(std::vector<BluetoothDevice>& out, std::wstring& error) {
    out.clear();
    error.clear();
    init_winrt();
    try {
        using winrt::Windows::Devices::Bluetooth::BluetoothConnectionStatus;
        using WinBtDevice = winrt::Windows::Devices::Bluetooth::BluetoothDevice;
        using winrt::Windows::Devices::Enumeration::DeviceInformation;
        const auto selector = WinBtDevice::GetDeviceSelectorFromPairingState(true);
        const auto devices = DeviceInformation::FindAllAsync(selector).get();
        for (const DeviceInformation& info : devices) {
            BluetoothDevice entry;
            entry.id = std::wstring(info.Id());
            entry.name = std::wstring(info.Name());
            if (entry.name.empty()) {
                entry.name = L"Bluetooth device";
            }
            unsigned long long value = 0;
            std::wstring address_text;
            if (parse_address(entry.id, value, address_text)) {
                entry.address = address_text;
            }
            classify(entry.name, entry.kind, entry.audio);
            try {
                const auto device = WinBtDevice::FromIdAsync(info.Id()).get();
                if (device != nullptr &&
                    device.ConnectionStatus() == BluetoothConnectionStatus::Connected) {
                    entry.connected = true;
                }
            } catch (...) {
                // Leave it disconnected when the device cannot be opened.
            }
            out.push_back(std::move(entry));
        }
    } catch (...) {
        error = L"Bluetooth is not available";
        return false;
    }
    std::sort(out.begin(), out.end(), [](const BluetoothDevice& a, const BluetoothDevice& b) {
        if (a.connected != b.connected) {
            return a.connected;
        }
        return _wcsicmp(a.name.c_str(), b.name.c_str()) < 0;
    });
    return true;
}

bool set_bluetooth_device_connected(const BluetoothDevice& device, bool connect,
                                    std::wstring& error) {
    error.clear();
    if (!device.audio) {
        error = L"this device cannot be connected from here";
        return false;
    }
    unsigned long long address = 0;
    std::wstring text;
    if (!parse_address(device.address.empty() ? device.id : device.address, address, text)) {
        error = L"could not read the Bluetooth device address";
        return false;
    }
    BLUETOOTH_DEVICE_INFO info{};
    info.dwSize = sizeof(info);
    info.Address.ullLong = address;
    wcsncpy_s(info.szName, device.name.c_str(), _TRUNCATE);
    const GUID services[] = {
        {0x0000110b, 0x0000, 0x0000, {0x80, 0x00, 0x00, 0x80, 0x5f, 0x9b, 0x34, 0xfb}}, // AudioSink
        {0x0000110a,
         0x0000,
         0x0000,
         {0x80, 0x00, 0x00, 0x80, 0x5f, 0x9b, 0x34, 0xfb}}, // AudioSource
        {0x0000111e, 0x0000, 0x0000, {0x80, 0x00, 0x00, 0x80, 0x5f, 0x9b, 0x34, 0xfb}}, // Handsfree
    };
    const DWORD flags = connect ? BLUETOOTH_SERVICE_ENABLE : BLUETOOTH_SERVICE_DISABLE;
    bool any = false;
    for (const GUID& service : services) {
        if (BluetoothSetServiceState(nullptr, &info, &service, flags) == ERROR_SUCCESS) {
            any = true;
        }
    }
    if (!any) {
        error = connect ? L"Windows could not connect the device"
                        : L"Windows could not disconnect the device";
        return false;
    }
    return true;
}

bool set_bluetooth_radio(bool on, std::string& error) {
    const RadioStates radios = get_radio_states();
    return set_radio(radios.wifi.on, on, false, error);
}

} // namespace island::platform
