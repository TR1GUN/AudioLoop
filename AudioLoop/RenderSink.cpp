#include "pch.h"
#include "RenderSink.h"

using Microsoft::WRL::ComPtr;

namespace
{
    constexpr REFERENCE_TIME kRenderBufferDuration = 2'000'000; // 200 мс
    constexpr UINT32 kMaxLatencyMs = 80;  // больше этого в очереди не держим — лишнее отбрасывается
    constexpr UINT32 kPrefillMs = 30;     // запас тишины на старте против щелчков
}

RenderSink::RenderSink(const std::wstring& endpointId, const WAVEFORMATEX* format)
{
    if (!format)
    {
        return;
    }

    m_frameBytes = format->nBlockAlign;

    ComPtr<IMMDeviceEnumerator> enumerator;
    if (FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, IID_PPV_ARGS(&enumerator))))
    {
        return;
    }

    ComPtr<IMMDevice> device;
    if (FAILED(enumerator->GetDevice(endpointId.c_str(), &device)))
    {
        return;
    }

    if (FAILED(device->Activate(__uuidof(IAudioClient), CLSCTX_ALL, nullptr,
        reinterpret_cast<void**>(m_client.GetAddressOf()))))
    {
        return;
    }

    // AUTOCONVERTPCM: система сама преобразует частоту и число каналов под устройство.
    const DWORD flags = AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM | AUDCLNT_STREAMFLAGS_SRC_DEFAULT_QUALITY;
    if (FAILED(m_client->Initialize(AUDCLNT_SHAREMODE_SHARED, flags, kRenderBufferDuration, 0, format, nullptr)))
    {
        return;
    }

    if (FAILED(m_client->GetBufferSize(&m_bufferFrames)))
    {
        return;
    }

    if (FAILED(m_client->GetService(IID_PPV_ARGS(&m_render))))
    {
        return;
    }

    const UINT32 rate = static_cast<UINT32>(format->nSamplesPerSec);
    m_maxQueuedFrames = std::min(m_bufferFrames, rate * kMaxLatencyMs / 1000);

    const UINT32 prefill = std::min(m_bufferFrames, rate * kPrefillMs / 1000);
    BYTE* buffer = nullptr;
    if (prefill > 0 && SUCCEEDED(m_render->GetBuffer(prefill, &buffer)))
    {
        m_render->ReleaseBuffer(prefill, AUDCLNT_BUFFERFLAGS_SILENT);
    }

    if (FAILED(m_client->Start()))
    {
        return;
    }

    m_ok = true;
}

RenderSink::~RenderSink()
{
    if (m_client)
    {
        m_client->Stop();
    }
}

void RenderSink::write(const BYTE* data, UINT32 frames, bool silent)
{
    if (!m_ok || frames == 0)
    {
        return;
    }

    UINT32 padding = 0;
    HRESULT hr = m_client->GetCurrentPadding(&padding);
    if (FAILED(hr))
    {
        m_ok = false; // например, AUDCLNT_E_DEVICE_INVALIDATED — устройство отключено
        return;
    }

    if (padding >= m_maxQueuedFrames)
    {
        return; // устройство не успевает — отбрасываем, чтобы не копить задержку
    }

    const UINT32 count = std::min(frames, m_maxQueuedFrames - padding);

    BYTE* destination = nullptr;
    hr = m_render->GetBuffer(count, &destination);
    if (FAILED(hr))
    {
        m_ok = false;
        return;
    }

    if (silent || !data)
    {
        hr = m_render->ReleaseBuffer(count, AUDCLNT_BUFFERFLAGS_SILENT);
    }
    else
    {
        memcpy(destination, data, static_cast<size_t>(count) * m_frameBytes);
        hr = m_render->ReleaseBuffer(count, 0);
    }

    if (FAILED(hr))
    {
        m_ok = false;
    }
}
