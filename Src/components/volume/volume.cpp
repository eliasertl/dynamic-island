#include "volume.hpp"

#include "island/components/render_chip.hpp"
#include "island/platform/brightness.hpp"
#include "island/platform/volume.hpp"

#include <endpointvolume.h>
#include <mmdeviceapi.h>
#include <windows.h>
#include <wrl/client.h>

#include <algorithm>
#include <cstdio>
#include <mutex>

namespace island::components {

using Microsoft::WRL::ComPtr;

struct VolumeComponent::Shared {
    std::mutex mutex;
    platform::VolumeState volume;
    bool has_volume = false;
    bool has_brightness = false;
    int brightness = -1;
    std::function<void()> request_redraw;
};

namespace {

class VolumeCallback final : public IAudioEndpointVolumeCallback {
public:
    explicit VolumeCallback(std::function<void(float, bool)> on_change)
        : on_change_(std::move(on_change)) {}

    IFACEMETHODIMP_(ULONG) AddRef() override {
        return InterlockedIncrement(&ref_count_);
    }
    IFACEMETHODIMP_(ULONG) Release() override {
        const ULONG count = InterlockedDecrement(&ref_count_);
        if (count == 0) {
            delete this;
        }
        return count;
    }
    IFACEMETHODIMP QueryInterface(REFIID iid, void** out) override {
        if (out == nullptr) {
            return E_POINTER;
        }
        *out = nullptr;
        if (iid == __uuidof(IAudioEndpointVolumeCallback) || iid == __uuidof(IUnknown)) {
            *out = static_cast<IAudioEndpointVolumeCallback*>(this);
            AddRef();
            return S_OK;
        }
        return E_NOINTERFACE;
    }
    IFACEMETHODIMP OnNotify(PAUDIO_VOLUME_NOTIFICATION_DATA data) override {
        if (data != nullptr && on_change_) {
            on_change_(std::clamp(data->fMasterVolume, 0.0f, 1.0f), data->bMuted != FALSE);
        }
        return S_OK;
    }

private:
    ~VolumeCallback() = default;
    LONG ref_count_ = 1;
    std::function<void(float, bool)> on_change_;
};

} // namespace

VolumeComponent::~VolumeComponent() {
    stop();
}

void VolumeComponent::refresh_brightness() {
    if (shared_ == nullptr) {
        return;
    }
    int percent = 0;
    const bool ok = platform::get_brightness(percent);
    brightness_ok_ = ok;
    brightness_ = ok ? percent : -1;
    std::lock_guard<std::mutex> lock(shared_->mutex);
    shared_->has_brightness = ok;
    shared_->brightness = percent;
}

void VolumeComponent::start(ComponentServices services) {
    Component::start(std::move(services));
    shared_ = std::make_shared<Shared>();
    shared_->request_redraw = services_.request_redraw;
    {
        std::lock_guard<std::mutex> lock(shared_->mutex);
        shared_->has_brightness = false;
    }
    refresh_brightness();
    stop_event_ = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    std::shared_ptr<Shared> shared = shared_;
    void* stop_event = stop_event_;
    worker_ = std::thread([this, shared, stop_event] { run_audio_listener(shared, stop_event); });
}

void VolumeComponent::stop() {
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
    shared_.reset();
}

void VolumeComponent::run_audio_listener(std::shared_ptr<Shared> shared, void* stop_event) {
    const HRESULT com = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    const bool com_owned = SUCCEEDED(com);
    auto publish = [&](float level, bool muted) {
        bool changed = false;
        {
            std::lock_guard<std::mutex> lock(shared->mutex);
            changed = !shared->has_volume || std::abs(shared->volume.level - level) > 0.001f ||
                      shared->volume.muted != muted;
            shared->has_volume = true;
            shared->volume.level = level;
            shared->volume.muted = muted;
        }
        if (changed && shared->request_redraw) {
            shared->request_redraw();
        }
    };

    HANDLE stop_handle = static_cast<HANDLE>(stop_event);
    ComPtr<IMMDeviceEnumerator> enumerator;
    ComPtr<IMMDevice> device;
    ComPtr<IAudioEndpointVolume> endpoint;
    bool registered = false;
    if (stop_handle != nullptr &&
        SUCCEEDED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL,
                                   IID_PPV_ARGS(&enumerator))) &&
        SUCCEEDED(enumerator->GetDefaultAudioEndpoint(eRender, eConsole, &device)) &&
        SUCCEEDED(device->Activate(__uuidof(IAudioEndpointVolume), CLSCTX_ALL, nullptr,
                                   reinterpret_cast<void**>(endpoint.GetAddressOf())))) {
        float level = 0.0f;
        BOOL muted = FALSE;
        if (SUCCEEDED(endpoint->GetMasterVolumeLevelScalar(&level)) &&
            SUCCEEDED(endpoint->GetMute(&muted))) {
            publish(level, muted != FALSE);
        }
        auto* callback = new VolumeCallback(publish);
        if (SUCCEEDED(endpoint->RegisterControlChangeNotify(callback))) {
            registered = true;
        }
        // The endpoint holds its own reference after successful registration.
        callback->Release();
        if (registered && stop_handle != nullptr) {
            WaitForSingleObject(stop_handle, INFINITE);
            endpoint->UnregisterControlChangeNotify(callback);
        }
    }
    endpoint.Reset();
    device.Reset();
    enumerator.Reset();
    if (com_owned) {
        CoUninitialize();
    }
}

int VolumeComponent::next_tick_ms() const {
    if (shared_ != nullptr) {
        std::lock_guard<std::mutex> lock(shared_->mutex);
        if (shared_->has_volume) {
            return 0;
        }
    }
    return 5000;
}

void VolumeComponent::tick() {
    platform::VolumeState state;
    if (platform::get_volume(state) && shared_ != nullptr) {
        bool changed = false;
        {
            std::lock_guard<std::mutex> lock(shared_->mutex);
            changed = !shared_->has_volume || shared_->volume.muted != state.muted ||
                      std::abs(shared_->volume.level - state.level) > 0.001f;
            shared_->has_volume = true;
            shared_->volume = state;
        }
        if (changed && services_.request_redraw) {
            services_.request_redraw();
        }
    }
    refresh_brightness();
    if (services_.request_redraw) {
        services_.request_redraw();
    }
}

bool VolumeComponent::activate() {
    const auto it = services_.options.find("muteOnClick");
    if (it != services_.options.end() && it->second == "off") {
        return false;
    }
    const bool ok = platform::toggle_mute();
    if (ok && services_.request_redraw) {
        services_.request_redraw();
    }
    return ok;
}

bool VolumeComponent::handle_key(wchar_t ch) {
    platform::VolumeState state;
    if (shared_ == nullptr) {
        return false;
    }
    switch (ch) {
    case L'+':
    case L'=': {
        platform::get_volume(state);
        platform::set_volume(state.level + 0.05f);
        break;
    }
    case L'-':
    case L'_': {
        platform::get_volume(state);
        platform::set_volume(state.level - 0.05f);
        break;
    }
    case L'[':
        if (brightness_ >= 0) {
            platform::set_brightness(brightness_ - 10);
            refresh_brightness();
        }
        break;
    case L']':
        if (brightness_ >= 0) {
            platform::set_brightness(brightness_ + 10);
            refresh_brightness();
        }
        break;
    default:
        return false;
    }
    if (services_.request_redraw) {
        services_.request_redraw();
    }
    return true;
}

std::vector<Action> VolumeComponent::actions() const {
    std::vector<Action> list;
    auto add = [&](const wchar_t* title, const wchar_t* symbol, std::function<void()> run) {
        Action action;
        action.title = title;
        action.subtitle = L"Volume";
        action.run = std::move(run);
        action.symbol = symbol;
        list.push_back(std::move(action));
    };
    add(L"Volume up", L"\uE767", [] {
        platform::VolumeState state;
        if (platform::get_volume(state)) {
            platform::set_volume(state.level + 0.1f);
        }
    });
    add(L"Volume down", L"\uE767", [] {
        platform::VolumeState state;
        if (platform::get_volume(state)) {
            platform::set_volume(state.level - 0.1f);
        }
    });
    add(L"Mute or unmute", L"\uE767", [] { platform::toggle_mute(); });
    add(L"Brightness up", L"\uE706", [] {
        int percent = 0;
        if (platform::get_brightness(percent)) {
            platform::set_brightness(percent + 10);
        }
    });
    add(L"Brightness down", L"\uE706", [] {
        int percent = 0;
        if (platform::get_brightness(percent)) {
            platform::set_brightness(percent - 10);
        }
    });
    return list;
}

Snapshot VolumeComponent::snapshot() const {
    platform::VolumeState volume;
    bool has_volume = false;
    bool has_brightness = false;
    int brightness = -1;
    if (shared_ != nullptr) {
        std::lock_guard<std::mutex> lock(shared_->mutex);
        volume = shared_->volume;
        has_volume = shared_->has_volume;
        has_brightness = shared_->has_brightness;
        brightness = shared_->brightness;
    }
    Snapshot s;
    if (!has_volume) {
        s.symbol = L"\uE767"; // volume
        s.value = L"Volume";
        s.detail = L"Audio unavailable";
        s.compact = L"Volume";
        s.state = L"default";
        return s;
    }
    // Value state glyphs: mute, low (<34 %), medium (34-67 %), high (>67 %).
    std::wstring state_symbol = L"\uE767";
    if (volume.muted) {
        state_symbol = L"\uE74F";
        s.state = L"mute";
    } else if (volume.level < 0.34f) {
        state_symbol = L"\uE993";
        s.state = L"low";
    } else if (volume.level < 0.67f) {
        state_symbol = L"\uE994";
        s.state = L"medium";
    } else {
        state_symbol = L"\uE767";
        s.state = L"high";
    }
    s.symbol = state_symbol;
    const auto show_it = services_.options.find("showPercent");
    const bool show_percent =
        show_it == services_.options.end() || show_it->second.empty() || show_it->second != "off";
    wchar_t value[32]{};
    if (volume.muted) {
        wcscpy_s(value, L"Muted");
    } else if (show_percent) {
        swprintf_s(value, L"%d%%", static_cast<int>(volume.level * 100.0f + 0.5f));
    } else {
        wcscpy_s(value, L"Volume");
    }
    s.value = value;
    s.compact = value;
    if (has_brightness && brightness >= 0) {
        wchar_t detail[32]{};
        swprintf_s(detail, L"Brightness %d%%", brightness);
        s.detail = detail;
    } else {
        s.detail = L"Brightness n/a";
    }
    return s;
}

void VolumeComponent::render(ui::Renderer& renderer, const ui::RectF& rect,
                             const ViewStyle& style) {
    const Snapshot s = snapshot();
    render_chip(renderer, rect, style, s, is_compact(rect));
}

} // namespace island::components
