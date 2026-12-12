#include "pch.h"
#include "AudioEndpoints.h"

using Microsoft::WRL::ComPtr;

namespace
{
    // Ключи свойств объявлены локально, чтобы не зависеть от INITGUID.
    const PROPERTYKEY kPKEY_Device_FriendlyName = {
        { 0xa45c254e, 0xdf1c, 0x4efd, { 0x80, 0x20, 0x67, 0xd1, 0x46, 0xa8, 0x50, 0xe0 } }, 14 };
    const PROPERTYKEY kPKEY_DeviceInterface_FriendlyName = {
        { 0x026e516e, 0xb814, 0x414b, { 0x83, 0xcd, 0x85, 0x6d, 0x6f, 0xef, 0x48, 0x22 } }, 2 };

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

    ComPtr<IMMDeviceEnumerator> CreateEnumerator()
    {
        ComPtr<IMMDeviceEnumerator> enumerator;
        CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, IID_PPV_ARGS(&enumerator));
        return enumerator;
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
        }

        if (info.friendlyName.empty())
        {
            info.friendlyName = info.id;
        }

        result.push_back(std::move(info));
    }

    return result;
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
