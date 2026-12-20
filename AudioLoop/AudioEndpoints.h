#pragma once

#include <string>
#include <vector>

// Устройство вывода звука, зарегистрированное в системе.
struct AudioEndpointInfo
{
    std::wstring id;             // IMMDevice::GetId — идентификатор endpoint'а WASAPI
    std::wstring friendlyName;   // "Динамики (Realtek High Definition Audio)"
    std::wstring interfaceName;  // "Realtek High Definition Audio" — имя адаптера
    unsigned int formFactor = 0; // EndpointFormFactor (mmdeviceapi.h)
};

// Все активные устройства воспроизведения.
std::vector<AudioEndpointInfo> EnumerateRenderEndpoints();

// Идентификатор устройства воспроизведения по умолчанию (eMultimedia).
std::wstring GetDefaultRenderEndpointId();

// Делает указанное устройство воспроизведения устройством по умолчанию во всех ролях.
bool SetDefaultRenderEndpoint(const std::wstring& endpointId);

// Громкость endpoint'а (0..1); -1 при ошибке.
float GetEndpointVolumeScalar(const std::wstring& endpointId);

// Устанавливает громкость endpoint'а (0..1).
bool SetEndpointVolumeScalar(const std::wstring& endpointId, float scalar);

// Глиф Segoe Fluent Icons, соответствующий типу устройства.
std::wstring AudioEndpointGlyph(unsigned int formFactor);
