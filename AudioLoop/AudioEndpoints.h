#pragma once

#include <string>
#include <vector>

// Устройство вывода звука, зарегистрированное в системе.
struct AudioEndpointInfo
{
    std::wstring id;             // IMMDevice::GetId — идентификатор endpoint'а WASAPI
    std::wstring friendlyName;   // "Динамики (Realtek High Definition Audio)"
    std::wstring interfaceName;  // "Realtek High Definition Audio" — имя адаптера
};

// Все активные устройства воспроизведения.
std::vector<AudioEndpointInfo> EnumerateRenderEndpoints();

// Идентификатор устройства воспроизведения по умолчанию (eMultimedia).
std::wstring GetDefaultRenderEndpointId();
