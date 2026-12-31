#include "wifi.hpp"

#include "island/components/render_chip.hpp"
#include "island/platform/wifi.hpp"

#include <windows.h>

#include <algorithm>
#include <vector>

namespace island::components {
namespace {

struct WifiSnapshotData {
    std::wstring symbol;
    std::wstring state;
    std::wstring value;
    std::wstring detail;
    bool dim = false;
};

WifiSnapshotData read_state() {
    WifiSnapshotData data;
    const platform::WifiState state = platform::get_wifi_state();
    data.dim = false;
    if (!state.available) {
        data.symbol = L"\uE871";
        data.state = L"off";
        data.dim = true;
        data.value = L"Not connected";
        data.detail = L"Wi-Fi unavailable";
        return data;
    }
    if (!state.on) {
        data.symbol = L"\uE871";
        data.state = L"off";
        data.dim = true;
        data.value = L"Off";
        data.detail = L"Wi-Fi";
        return data;
    }
    if (!state.connected || state.ssid.empty()) {
        data.symbol = L"\uE871";
        data.state = L"off";
        data.dim = true;
        data.value = L"Not connected";
        data.detail = L"Wi-Fi";
        return data;
    }
    int signal = 0;
    std::vector<platform::WifiNetwork> networks;
    std::wstring error;
    if (platform::list_wifi_networks(networks, error)) {
        for (const platform::WifiNetwork& network : networks) {
            if (network.ssid == state.ssid) {
                signal = std::clamp(network.signal, 0, 100);
                break;
            }
        }
    }
    if (signal < 25) {
        data.symbol = L"\uE872"; // Wifi1
        data.state = L"1";
    } else if (signal < 50) {
        data.symbol = L"\uE873"; // Wifi2
        data.state = L"2";
    } else if (signal < 75) {
        data.symbol = L"\uE874"; // Wifi3
        data.state = L"3";
    } else {
        data.symbol = L"\uE701"; // Wifi (full)
        data.state = L"4";
    }
    data.value = state.ssid;
    data.detail = L"Wi-Fi";
    return data;
}

} // namespace

WifiComponent::~WifiComponent() {
    stop();
}

bool WifiComponent::show_ssid() const {
    const auto it = services_.options.find("showSsid");
    return it == services_.options.end() || it->second.empty() || it->second != "off";
}

void WifiComponent::start(ComponentServices services) {
    Component::start(std::move(services));
    stopping_.store(false);
    stop_event_ = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    worker_ = std::thread([this] { run_worker(); });
}

void WifiComponent::stop() {
    stopping_.store(true);
    if (stop_event_ != nullptr) {
        SetEvent(static_cast<HANDLE>(stop_event_));
    }
    if (worker_.joinable()) {
        worker_.join();
    }
    if (stop_event_ != nullptr) {
        CloseHandle(static_cast<HANDLE>(stop_event_));
        stop_event_ = nullptr;
    }
}

void WifiComponent::run_worker() {
    const bool com = SUCCEEDED(CoInitializeEx(nullptr, COINIT_MULTITHREADED));
    HANDLE stop_handle = static_cast<HANDLE>(stop_event_);
    while (!stopping_.load()) {
        WifiSnapshotData data = read_state();
        bool changed = false;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            Snapshot next;
            next.symbol = data.symbol;
            next.state = data.state;
            next.dim = data.dim;
            next.detail = data.detail;
            if (show_ssid()) {
                next.value = data.value;
                next.compact = data.value;
            } else {
                next.value = L"Wi-Fi";
                next.compact = L"Wi-Fi";
            }
            changed = !ready_ || cached_.symbol != next.symbol || cached_.value != next.value ||
                      cached_.detail != next.detail || cached_.dim != next.dim ||
                      cached_.state != next.state;
            cached_ = next;
            ready_ = true;
        }
        if (changed && services_.request_redraw) {
            services_.request_redraw();
        }
        if (stop_handle != nullptr) {
            if (WaitForSingleObject(stop_handle, 5000) == WAIT_OBJECT_0) {
                break;
            }
        } else {
            break;
        }
    }
    if (com) {
        CoUninitialize();
    }
}

Snapshot WifiComponent::snapshot() const {
    std::lock_guard<std::mutex> lock(mutex_);
    if (ready_) {
        return cached_;
    }
    Snapshot s;
    s.symbol = L"\uE701";
    s.state = L"4";
    s.value = show_ssid() ? L"Wi-Fi" : L"Wi-Fi";
    s.detail = L"Wi-Fi";
    s.compact = L"Wi-Fi";
    return s;
}

void WifiComponent::render(ui::Renderer& renderer, const ui::RectF& rect, const ViewStyle& style) {
    render_chip(renderer, rect, style, snapshot(), is_compact(rect));
}

} // namespace island::components
