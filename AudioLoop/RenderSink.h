#pragma once

#include <string>
#include <audioclient.h>
#include <wrl/client.h>

// Поток воспроизведения на одно устройство вывода.
class RenderSink
{
public:
    RenderSink(const std::wstring& endpointId, const WAVEFORMATEX* format);
    ~RenderSink();

    RenderSink(const RenderSink&) = delete;
    RenderSink& operator=(const RenderSink&) = delete;

    bool ok() const noexcept { return m_ok; }

    // data — кадры в формате, переданном в конструктор.
    void write(const BYTE* data, UINT32 frames, bool silent);

private:
    Microsoft::WRL::ComPtr<IAudioClient> m_client;
    Microsoft::WRL::ComPtr<IAudioRenderClient> m_render;
    UINT32 m_bufferFrames = 0;
    UINT32 m_frameBytes = 0;
    UINT32 m_maxQueuedFrames = 0;
    bool m_ok = false;
};
