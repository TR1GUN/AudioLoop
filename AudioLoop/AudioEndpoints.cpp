#include "pch.h"
#include <endpointvolume.h>
#include "AudioEndpoints.h"

using Microsoft::WRL::ComPtr;

namespace
{
    // Ключи свойств объявлены локально, чтобы не зависеть от INITGUID.
    const PROPERTYKEY kPKEY_Device_FriendlyName = {
        { 0xa45c254e, 0xdf1c, 0x4efd, { 0x80, 0x20, 0x67, 0xd1, 0x46, 0xa8, 0x50, 0xe0 } }, 14 };
    const PROPERTYKEY kPKEY_DeviceInterface_FriendlyName = {
        { 0x026e516e, 0xb814, 0x414b, { 0x83, 0xcd, 0x85, 0x6d, 0x6f, 0xef, 0x48, 0x22 } }, 2 };
    const PROPERTYKEY kPKEY_AudioEndpoint_FormFactor = {
        { 0x1da5d803, 0xd492, 0x4edd, { 0x8c, 0x23, 0xe0, 0xc0, 0xff, 0xee, 0x7f, 0x0e } }, 0 };

    // Недокументированный COM-интерфейс IPolicyConfig для переключения устройства по умолчанию.
    const CLSID kCLSID_PolicyConfig = { 0x870af99c, 0x171d, 0x4f9e, { 0xaf, 0x0d, 0xe6, 0x3d, 0xf4, 0x0c, 0x2b, 0xc9 } };
    const IID kIID_IPolicyConfig = { 0xf8679f50, 0x850a, 0x41cf, { 0x9c, 0x72, 0x43, 0x0f, 0x29, 0x02, 0x90, 0xc8 } };

    struct DeviceShareMode;

    struct __declspec(novtable) IPolicyConfig : IUnknown
    {
        virtual HRESULT STDMETHODCALLTYPE GetMixFormat(PCWSTR, void**) = 0;
        virtual HRESULT STDMETHODCALLTYPE GetDeviceFormat(PCWSTR, INT, void**) = 0;
        virtual HRESULT STDMETHODCALLTYPE ResetDeviceFormat(PCWSTR) = 0;
        virtual HRESULT STDMETHODCALLTYPE SetDeviceFormat(PCWSTR, void*, void*) = 0;
        virtual HRESULT STDMETHODCALLTYPE GetProcessingPeriod(PCWSTR, INT, PINT64, PINT64) = 0;
        virtual HRESULT STDMETHODCALLTYPE SetProcessingPeriod(PCWSTR, PINT64) = 0;
        virtual HRESULT STDMETHODCALLTYPE GetShareMode(PCWSTR, DeviceShareMode*) = 0;
        virtual HRESULT STDMETHODCALLTYPE SetShareMode(PCWSTR, DeviceShareMode*) = 0;
        virtual HRESULT STDMETHODCALLTYPE GetPropertyValue(PCWSTR, const PROPERTYKEY&, PROPVARIANT*) = 0;
        virtual HRESULT STDMETHODCALLTYPE SetPropertyValue(PCWSTR, const PROPERTYKEY&, PROPVARIANT*) = 0;
        virtual HRESULT STDMETHODCALLTYPE SetDefaultEndpoint(PCWSTR, ERole) = 0;
        virtual HRESULT STDMETHODCALLTYPE SetEndpointVisibility(PCWSTR, INT) = 0;
    };

    std::wstring ReadStringProperty(IPropertyStore* store, const PROPERTYKEY& key)
    {
        PROPVARIANT value;
        PropVariantInit(&value);
        std::wstring result;
        if (SUCCEEDED(store->GetValue(key, &value)) && value.vt == VT_LPWSTR && value.pwszVal)
        {
            result = value.pwszVal;
        }
        PropVariantClear(&value);
        return result;
    }

    unsigned int ReadUIntProperty(IPropertyStore* store, const PROPERTYKEY& key)
    {
        PROPVARIANT value;
        PropVariantInit(&value);
        unsigned int result = 0;
        if (SUCCEEDED(store->GetValue(key, &value)))
        {
            if (value.vt == VT_UI4)
            {
                result = value.ulVal;
            }
            else if (value.vt == VT_I4 && value.lVal >= 0)
            {
                result = static_cast<unsigned int>(value.lVal);
            }
        }
        PropVariantClear(&value);
        return result;
    }

    ComPtr<IMMDeviceEnumerator> CreateEnumerator()
    {
        ComPtr<IMMDeviceEnumerator> enumerator;
        CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, IID_PPV_ARGS(&enumerator));
        return enumerator;
    }

    ComPtr<IAudioEndpointVolume> GetEndpointVolume(const std::wstring& endpointId)
    {
        auto enumerator = CreateEnumerator();
        if (!enumerator)
        {
            return nullptr;
        }

        ComPtr<IMMDevice> device;
        if (FAILED(enumerator->GetDevice(endpointId.c_str(), &device)))
        {
            return nullptr;
        }

        ComPtr<IAudioEndpointVolume> volume;
        if (FAILED(device->Activate(__uuidof(IAudioEndpointVolume), CLSCTX_ALL, nullptr,
            reinterpret_cast<void**>(volume.GetAddressOf()))))
        {
            return nullptr;
        }

        return volume;
    }
}

std::vector<AudioEndpointInfo> EnumerateRenderEndpoints()
{
    std::vector<AudioEndpointInfo> result;

    auto enumerator = CreateEnumerator();
    if (!enumerator)
    {
        return result;
    }

    ComPtr<IMMDeviceCollection> collection;
    if (FAILED(enumerator->EnumAudioEndpoints(eRender, DEVICE_STATE_ACTIVE, &collection)))
    {
        return result;
    }

    UINT count = 0;
    collection->GetCount(&count);

    for (UINT i = 0; i < count; ++i)
    {
        ComPtr<IMMDevice> device;
        if (FAILED(collection->Item(i, &device)))
        {
            continue;
        }

        LPWSTR id = nullptr;
        if (FAILED(device->GetId(&id)))
        {
            continue;
        }

        AudioEndpointInfo info;
        info.id = id;
        CoTaskMemFree(id);

        ComPtr<IPropertyStore> store;
        if (SUCCEEDED(device->OpenPropertyStore(STGM_READ, &store)))
        {
            info.friendlyName = ReadStringProperty(store.Get(), kPKEY_Device_FriendlyName);
            info.interfaceName = ReadStringProperty(store.Get(), kPKEY_DeviceInterface_FriendlyName);
            info.formFactor = ReadUIntProperty(store.Get(), kPKEY_AudioEndpoint_FormFactor);
        }

        if (info.friendlyName.empty())
        {
            info.friendlyName = info.id;
        }

        result.push_back(std::move(info));
    }

    return result;
}

bool SetDefaultRenderEndpoint(const std::wstring& endpointId)
{
    if (endpointId.empty())
    {
        return false;
    }

    ComPtr<IPolicyConfig> policy;
    const HRESULT hr = CoCreateInstance(kCLSID_PolicyConfig, nullptr, CLSCTX_ALL, kIID_IPolicyConfig,
        reinterpret_cast<void**>(policy.GetAddressOf()));
    if (FAILED(hr) || !policy)
    {
        return false;
    }

    const HRESULT hrConsole = policy->SetDefaultEndpoint(endpointId.c_str(), eConsole);
    const HRESULT hrMultimedia = policy->SetDefaultEndpoint(endpointId.c_str(), eMultimedia);
    const HRESULT hrCommunications = policy->SetDefaultEndpoint(endpointId.c_str(), eCommunications);
    return SUCCEEDED(hrConsole) && SUCCEEDED(hrMultimedia) && SUCCEEDED(hrCommunications);
}

std::wstring GetDefaultRenderEndpointId()
{
    auto enumerator = CreateEnumerator();
    if (!enumerator)
    {
        return {};
    }

    ComPtr<IMMDevice> device;
    if (FAILED(enumerator->GetDefaultAudioEndpoint(eRender, eMultimedia, &device)))
    {
        return {};
    }

    LPWSTR id = nullptr;
    if (FAILED(device->GetId(&id)))
    {
        return {};
    }

    std::wstring result = id;
    CoTaskMemFree(id);
    return result;
}

float GetEndpointVolumeScalar(const std::wstring& endpointId)
{
    auto volume = GetEndpointVolume(endpointId);
    if (!volume)
    {
        return -1.0f;
    }

    float scalar = 0.0f;
    if (FAILED(volume->GetMasterVolumeLevelScalar(&scalar)))
    {
        return -1.0f;
    }

    return scalar;
}

bool SetEndpointVolumeScalar(const std::wstring& endpointId, float scalar)
{
    auto volume = GetEndpointVolume(endpointId);
    if (!volume)
    {
        return false;
    }

    scalar = std::clamp(scalar, 0.0f, 1.0f);
    return SUCCEEDED(volume->SetMasterVolumeLevelScalar(scalar, nullptr));
}

std::wstring AudioEndpointGlyph(unsigned int formFactor)
{
    switch (formFactor)
    {
    case 3: // Headphones
    case 5: // Headset
        return L"\uE7F6";
    case 8: // SPDIF
    case 9: // DigitalAudioDisplayDevice
        return L"\uE7F4";
    case 1: // Speakers
        return L"\uE7F5";
    default:
        return L"\uE767";
    }
}
