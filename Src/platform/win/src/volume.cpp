#include "island/platform/volume.hpp"

#include <endpointvolume.h>
#include <mmdeviceapi.h>
#include <windows.h>
#include <wrl/client.h>

#include <algorithm>

namespace island::platform {
namespace {

using Microsoft::WRL::ComPtr;

ComPtr<IAudioEndpointVolume> default_endpoint() {
    ComPtr<IMMDeviceEnumerator> enumerator;
    if (FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL,
                                IID_PPV_ARGS(&enumerator)))) {
        return nullptr;
    }
    ComPtr<IMMDevice> device;
    if (FAILED(enumerator->GetDefaultAudioEndpoint(eRender, eConsole, &device))) {
        return nullptr;
    }
    ComPtr<IAudioEndpointVolume> endpoint;
    if (FAILED(device->Activate(__uuidof(IAudioEndpointVolume), CLSCTX_ALL, nullptr,
                                reinterpret_cast<void**>(endpoint.GetAddressOf())))) {
        return nullptr;
    }
    return endpoint;
}

} // namespace

bool get_volume(VolumeState& state) {
    ComPtr<IAudioEndpointVolume> endpoint = default_endpoint();
    if (endpoint == nullptr) {
        return false;
    }
    float level = 0.0f;
    BOOL muted = FALSE;
    if (FAILED(endpoint->GetMasterVolumeLevelScalar(&level)) || FAILED(endpoint->GetMute(&muted))) {
        return false;
    }
    state.level = std::clamp(level, 0.0f, 1.0f);
    state.muted = muted != FALSE;
    return true;
}

bool set_volume(float level) {
    ComPtr<IAudioEndpointVolume> endpoint = default_endpoint();
    if (endpoint == nullptr) {
        return false;
    }
    return SUCCEEDED(endpoint->SetMasterVolumeLevelScalar(std::clamp(level, 0.0f, 1.0f), nullptr));
}

bool toggle_mute() {
    ComPtr<IAudioEndpointVolume> endpoint = default_endpoint();
    if (endpoint == nullptr) {
        return false;
    }
    BOOL muted = FALSE;
    if (FAILED(endpoint->GetMute(&muted))) {
        return false;
    }
    return SUCCEEDED(endpoint->SetMute(!muted, nullptr));
}

bool set_mute(bool muted) {
    ComPtr<IAudioEndpointVolume> endpoint = default_endpoint();
    if (endpoint == nullptr) {
        return false;
    }
    return SUCCEEDED(endpoint->SetMute(muted ? TRUE : FALSE, nullptr));
}

} // namespace island::platform
