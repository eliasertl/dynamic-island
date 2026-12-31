#include "island/platform/audio_outputs.hpp"

#include <endpointvolume.h>
#include <mmdeviceapi.h>
#include <mmreg.h>
#include <windows.h>
#include <wrl/client.h>

#include <string>

namespace island::platform {
namespace {

using Microsoft::WRL::ComPtr;

// PKEY_Device_FriendlyName = {a45c254e-df1c-4efd-8020-67d146a850e0}, pid 14.
constexpr PROPERTYKEY kFriendlyName = {
    {0xa45c254e, 0xdf1c, 0x4efd, {0x80, 0x20, 0x67, 0xd1, 0x46, 0xa8, 0x50, 0xe0}}, 14};

struct __declspec(uuid("f8679f50-850a-41cf-9c72-430f290290c8")) IPolicyConfig : IUnknown {
    virtual HRESULT STDMETHODCALLTYPE GetMixFormat(PCWSTR device_id, WAVEFORMATEX** format) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetDeviceFormat(PCWSTR device_id, INT default_device,
                                                      WAVEFORMATEX** format) = 0;
    virtual HRESULT STDMETHODCALLTYPE ResetDeviceFormat(PCWSTR device_id) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetDeviceFormat(PCWSTR device_id, WAVEFORMATEX* endpoint,
                                                      WAVEFORMATEX* mix) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetProcessingPeriod(PCWSTR device_id, INT default_device,
                                                          PINT64 period, PINT64 min_period) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetProcessingPeriod(PCWSTR device_id, PINT64 period) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetShareMode(PCWSTR device_id, void* mode) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetShareMode(PCWSTR device_id, void* mode) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetPropertyValue(PCWSTR device_id, const PROPERTYKEY& key,
                                                       PROPVARIANT* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetPropertyValue(PCWSTR device_id, const PROPERTYKEY& key,
                                                       PROPVARIANT* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetDefaultEndpoint(PCWSTR device_id, ERole role) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetEndpointVisibility(PCWSTR device_id, INT visible) = 0;
};

struct __declspec(uuid("568b9108-44bf-40b4-9006-86afe5b5a620")) IPolicyConfigVista : IUnknown {
    virtual HRESULT STDMETHODCALLTYPE GetMixFormat(PCWSTR device_id, WAVEFORMATEX** format) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetDeviceFormat(PCWSTR device_id, INT default_device,
                                                      WAVEFORMATEX** format) = 0;
    virtual HRESULT STDMETHODCALLTYPE ResetDeviceFormat(PCWSTR device_id) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetDeviceFormat(PCWSTR device_id, WAVEFORMATEX* endpoint,
                                                      WAVEFORMATEX* mix) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetProcessingPeriod(PCWSTR device_id, INT default_device,
                                                          PINT64 period, PINT64 min_period) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetProcessingPeriod(PCWSTR device_id, PINT64 period) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetShareMode(PCWSTR device_id, void* mode) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetShareMode(PCWSTR device_id, void* mode) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetPropertyValue(PCWSTR device_id, const PROPERTYKEY& key,
                                                       PROPVARIANT* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetPropertyValue(PCWSTR device_id, const PROPERTYKEY& key,
                                                       PROPVARIANT* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetDefaultEndpoint(PCWSTR device_id, ERole role) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetEndpointVisibility(PCWSTR device_id, INT visible) = 0;
};

constexpr CLSID kPolicyConfigClient = {
    0x870af99c, 0x171d, 0x4f9e, {0xaf, 0x0d, 0xe6, 0x3d, 0xf4, 0x0c, 0x2b, 0xc9}};
constexpr CLSID kPolicyConfigVistaClient = {
    0x294935ce, 0xf637, 0x4e7c, {0xa4, 0x1b, 0xab, 0x25, 0x54, 0x60, 0xb8, 0x62}};

template <typename Interface>
bool set_default_with(const CLSID& clsid, const std::wstring& id, std::wstring& error) {
    ComPtr<Interface> policy;
    const HRESULT create = CoCreateInstance(clsid, nullptr, CLSCTX_ALL, __uuidof(Interface),
                                            reinterpret_cast<void**>(policy.GetAddressOf()));
    if (FAILED(create) || policy == nullptr) {
        error = L"could not open the Windows audio policy interface";
        return false;
    }
    bool any = false;
    for (const ERole role : {eConsole, eMultimedia, eCommunications}) {
        if (SUCCEEDED(policy->SetDefaultEndpoint(id.c_str(), role))) {
            any = true;
        }
    }
    if (!any) {
        error = L"Windows refused to change the default output device";
        return false;
    }
    return true;
}

std::wstring friendly_name(IMMDevice* device) {
    if (device == nullptr) {
        return {};
    }
    ComPtr<IPropertyStore> store;
    if (FAILED(device->OpenPropertyStore(STGM_READ, &store)) || store == nullptr) {
        return {};
    }
    PROPVARIANT value;
    PropVariantInit(&value);
    std::wstring name;
    if (SUCCEEDED(store->GetValue(kFriendlyName, &value)) && value.vt == VT_LPWSTR &&
        value.pwszVal != nullptr) {
        name = value.pwszVal;
    }
    PropVariantClear(&value);
    return name;
}

} // namespace

bool list_audio_outputs(std::vector<AudioOutput>& out) {
    out.clear();
    ComPtr<IMMDeviceEnumerator> enumerator;
    if (FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL,
                                IID_PPV_ARGS(&enumerator))) ||
        enumerator == nullptr) {
        return false;
    }
    std::wstring default_id;
    ComPtr<IMMDevice> default_device;
    if (SUCCEEDED(enumerator->GetDefaultAudioEndpoint(eRender, eConsole, &default_device)) &&
        default_device != nullptr) {
        LPWSTR id = nullptr;
        if (SUCCEEDED(default_device->GetId(&id)) && id != nullptr) {
            default_id = id;
            CoTaskMemFree(id);
        }
    }
    ComPtr<IMMDeviceCollection> collection;
    if (FAILED(enumerator->EnumAudioEndpoints(eRender, DEVICE_STATE_ACTIVE, &collection)) ||
        collection == nullptr) {
        return false;
    }
    UINT count = 0;
    if (FAILED(collection->GetCount(&count))) {
        return false;
    }
    for (UINT i = 0; i < count; ++i) {
        ComPtr<IMMDevice> device;
        if (FAILED(collection->Item(i, &device)) || device == nullptr) {
            continue;
        }
        LPWSTR raw_id = nullptr;
        if (FAILED(device->GetId(&raw_id)) || raw_id == nullptr) {
            continue;
        }
        AudioOutput output;
        output.id = raw_id;
        CoTaskMemFree(raw_id);
        output.name = friendly_name(device.Get());
        if (output.name.empty()) {
            output.name = L"Audio output";
        }
        output.is_default = !default_id.empty() && output.id == default_id;
        out.push_back(std::move(output));
    }
    return true;
}

bool set_default_audio_output(const std::wstring& id, std::wstring& error) {
    error.clear();
    if (id.empty()) {
        error = L"no output device selected";
        return false;
    }
    std::wstring first_error;
    if (set_default_with<IPolicyConfig>(kPolicyConfigClient, id, first_error)) {
        return true;
    }
    std::wstring second_error;
    if (set_default_with<IPolicyConfigVista>(kPolicyConfigVistaClient, id, second_error)) {
        return true;
    }
    error = first_error.empty() ? second_error : first_error;
    return false;
}

} // namespace island::platform
