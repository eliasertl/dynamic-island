#include "bluetooth.hpp"

#include "island/components/render_chip.hpp"
#include "island/platform/bluetooth.hpp"

#include <windows.h>

namespace island::components {

BluetoothComponent::~BluetoothComponent() {
    stop();
}

bool BluetoothComponent::show_label() const {
    const auto it = services_.options.find("showLabel");
    return it == services_.options.end() || it->second.empty() || it->second != "off";
}

void BluetoothComponent::start(ComponentServices services) {
    Component::start(std::move(services));
    stopping_.store(false);
    stop_event_ = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    worker_ = std::thread([this] { run_worker(); });
}

void BluetoothComponent::stop() {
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

void BluetoothComponent::run_worker() {
    const bool com = SUCCEEDED(CoInitializeEx(nullptr, COINIT_MULTITHREADED));
    HANDLE stop_handle = static_cast<HANDLE>(stop_event_);
    while (!stopping_.load()) {
        const platform::BluetoothState state = platform::get_bluetooth_state();
        bool changed = false;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            Snapshot next;
            next.symbol = L"\uE702"; // Bluetooth
            next.state = L"default";
            next.dim = !(state.available && state.on && state.connected);
            const std::wstring label = show_label() ? L"Bluetooth" : L"";
            next.value = label;
            next.compact = label;
            if (state.available) {
                next.detail = state.on ? (state.connected ? L"Connected" : L"On") : L"Off";
            } else {
                next.detail = L"Unavailable";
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

Snapshot BluetoothComponent::snapshot() const {
    std::lock_guard<std::mutex> lock(mutex_);
    if (ready_) {
        return cached_;
    }
    Snapshot s;
    s.symbol = L"\uE702";
    s.state = L"default";
    s.dim = true;
    const std::wstring label = show_label() ? L"Bluetooth" : L"";
    s.value = label;
    s.compact = label;
    s.detail = L"On";
    return s;
}

void BluetoothComponent::render(ui::Renderer& renderer, const ui::RectF& rect,
                                const ViewStyle& style) {
    render_chip(renderer, rect, style, snapshot(), is_compact(rect));
}

} // namespace island::components
