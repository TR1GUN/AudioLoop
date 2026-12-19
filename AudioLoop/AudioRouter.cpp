#include "pch.h"
#include "AudioRouter.h"

#include "AudioEndpoints.h"
#include "RenderSink.h"

using Microsoft::WRL::ComPtr;

namespace
{
    constexpr REFERENCE_TIME kCaptureBufferDuration = 2'000'000; // 200 РјСЃ
    constexpr DWORD kPollIntervalMs = 5;
    constexpr DWORD kSinkRetryIntervalMs = 2000;
    constexpr DWORD kSourceCheckIntervalMs = 1000;
    constexpr DWORD kCaptureRetryIntervalMs = 1000;

    bool OpenLoopbackCapture(const std::wstring& endpointId,
        ComPtr<IAudioClient>& client,
        ComPtr<IAudioCaptureClient>& capture,
        WAVEFORMATEX*& format)
    {
        format = nullptr;

        ComPtr<IMMDeviceEnumerator> enumerator;
        if (FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, IID_PPV_ARGS(&enumerator))))
        {
            return false;
        }

        ComPtr<IMMDevice> device;
        if (FAILED(enumerator->GetDevice(endpointId.c_str(), &device)))
        {
            return false;
        }

        if (FAILED(device->Activate(__uuidof(IAudioClient), CLSCTX_ALL, nullptr,
            reinterpret_cast<void**>(client.GetAddressOf()))))
        {
            return false;
        }

        if (FAILED(client->GetMixFormat(&format)))
        {
            return false;
        }

        // LOOPBACK РЅР° render-endpoint: РїРѕР»СѓС‡Р°РµРј РёС‚РѕРіРѕРІС‹Р№ РјРёРєСЃ, РєРѕС‚РѕСЂС‹Р№ СЃРёСЃС‚РµРјР° РІС‹РІРѕРґРёС‚ РЅР° СѓСЃС‚СЂРѕР№СЃС‚РІРѕ.
        if (FAILED(client->Initialize(AUDCLNT_SHAREMODE_SHARED, AUDCLNT_STREAMFLAGS_LOOPBACK,
            kCaptureBufferDuration, 0, format, nullptr)) ||
            FAILED(client->GetService(IID_PPV_ARGS(&capture))) ||
            FAILED(client->Start()))
        {
            CoTaskMemFree(format);
            format = nullptr;
            return false;
        }

        return true;
    }

    // РћР±С‰РёР№ С„РѕСЂРјР°С‚ РјРёРєСЃР° РІ shared mode вЂ” float32; РЅР° РІСЃСЏРєРёР№ СЃР»СѓС‡Р°Р№ РїРѕРґРґРµСЂР¶РёРІР°РµРј Рё 16 Р±РёС‚.
    float ComputePeak(const BYTE* data, UINT32 frames, const WAVEFORMATEX* format, bool silent)
    {
        if (silent || !data || !format || format->nChannels == 0)
        {
            return 0.0f;
        }

        const size_t count = static_cast<size_t>(frames) * format->nChannels;
        if (count == 0)
        {
            return 0.0f;
        }

        float peak = 0.0f;

        if (format->wBitsPerSample == 32)
        {
            const float* samples = reinterpret_cast<const float*>(data);
            for (size_t i = 0; i < count; ++i)
            {
                peak = std::max(peak, std::fabs(samples[i]));
            }
        }
        else if (format->wBitsPerSample == 16)
        {
            const int16_t* samples = reinterpret_cast<const int16_t*>(data);
            for (size_t i = 0; i < count; ++i)
            {
                const float value = static_cast<float>(samples[i]) / 32768.0f;
                peak = std::max(peak, std::fabs(value));
            }
        }

        return std::min(peak, 1.0f);
    }
}

AudioRouter::AudioRouter()
{
    m_stopEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
}

AudioRouter::~AudioRouter()
{
    stop();
    if (m_stopEvent)
    {
        CloseHandle(m_stopEvent);
        m_stopEvent = nullptr;
    }
}

void AudioRouter::start()
{
    if (m_thread.joinable())
    {
        return;
    }

    ResetEvent(m_stopEvent);
    m_running.store(true);
    m_thread = std::thread(&AudioRouter::thread_main, this);
}

void AudioRouter::stop()
{
    if (m_thread.joinable())
    {
        SetEvent(m_stopEvent);
        m_thread.join();
    }

    m_running.store(false);
    m_peak.store(0.0f);
    m_activeSinks.store(0);

    std::lock_guard lock(m_mutex);
    m_activeSource.clear();
}

void AudioRouter::set_source(std::wstring endpointId)
{
    std::lock_guard lock(m_mutex);
    m_sourceId = std::move(endpointId);
}

void AudioRouter::set_targets(std::vector<TargetGain> targets)
{
    {
        std::lock_guard lock(m_mutex);
        m_targets = std::move(targets);
    }
    m_dirty.store(true);
}

std::wstring AudioRouter::active_source() const
{
    std::lock_guard lock(m_mutex);
    return m_activeSource;
}

float AudioRouter::take_peak() noexcept
{
    return m_peak.exchange(0.0f, std::memory_order_relaxed);
}

AudioRouter::SourceSelection AudioRouter::resolve_source() const
{
    SourceSelection selection;
    {
        std::lock_guard lock(m_mutex);
        selection.id = m_sourceId;
        selection.followDefault = m_sourceId.empty();
    }

    if (selection.id.empty())
    {
        selection.id = GetDefaultRenderEndpointId();
    }

    return selection;
}

void AudioRouter::thread_main()
{
    const HRESULT hrCo = CoInitializeEx(nullptr, COINIT_MULTITHREADED);

    DWORD taskIndex = 0;
    HANDLE mmcss = AvSetMmThreadCharacteristicsW(L"Pro Audio", &taskIndex);

    auto stopRequested = [this] { return WaitForSingleObject(m_stopEvent, 0) == WAIT_OBJECT_0; };

    while (!stopRequested())
    {
        const SourceSelection source = resolve_source();
        if (source.id.empty())
        {
            WaitForSingleObject(m_stopEvent, kCaptureRetryIntervalMs);
            continue;
        }

        ComPtr<IAudioClient> captureClient;
        ComPtr<IAudioCaptureClient> capture;
        WAVEFORMATEX* format = nullptr;

        if (!OpenLoopbackCapture(source.id, captureClient, capture, format))
        {
            WaitForSingleObject(m_stopEvent, kCaptureRetryIntervalMs);
            continue;
        }

        {
            std::lock_guard lock(m_mutex);
            m_activeSource = source.id;
        }

        std::map<std::wstring, std::unique_ptr<RenderSink>> sinks;
        std::map<std::wstring, float> autoGains; // СѓСЃС‚СЂРѕР№СЃС‚РІР°, СЃР»РµРґСѓСЋС‰РёРµ Р·Р° РіСЂРѕРјРєРѕСЃС‚СЊСЋ РёСЃС‚РѕС‡РЅРёРєР°
        m_dirty.store(true);
        ULONGLONG lastRetry = GetTickCount64();
        ULONGLONG lastSourceCheck = GetTickCount64();
        bool reopen = false;
        bool captureFailed = false;

        while (!reopen && WaitForSingleObject(m_stopEvent, kPollIntervalMs) == WAIT_TIMEOUT)
        {
            const ULONGLONG now = GetTickCount64();
            const bool retryTime = (now - lastRetry) >= kSinkRetryIntervalMs;

            // 1. РЎРёРЅС…СЂРѕРЅРёР·Р°С†РёСЏ СЃРїРёСЃРєР° РІС‹С…РѕРґРѕРІ СЃ РІС‹Р±СЂР°РЅРЅС‹РјРё РІ GUI СѓСЃС‚СЂРѕР№СЃС‚РІР°РјРё
            if (m_dirty.exchange(false) || retryTime)
            {
                if (retryTime)
                {
                    lastRetry = now;
                }

                std::vector<TargetGain> wanted;
                {
                    std::lock_guard lock(m_mutex);
                    wanted = m_targets;
                }

                // РСЃС‚РѕС‡РЅРёРє СѓР¶Рµ РІРѕСЃРїСЂРѕРёР·РІРѕРґРёС‚ Р·РІСѓРє СЃР°Рј вЂ” РґСѓР±Р»РёСЂРѕРІР°С‚СЊ РЅР° РЅРµРіРѕ РЅРµР»СЊР·СЏ.
                wanted.erase(std::remove_if(wanted.begin(), wanted.end(),
                    [&](const TargetGain& t) { return t.id == source.id; }), wanted.end());

                for (auto it = sinks.begin(); it != sinks.end();)
                {
                    const bool stillWanted = std::any_of(wanted.begin(), wanted.end(),
                        [&](const TargetGain& t) { return t.id == it->first; });
                    if (!stillWanted)
                    {
                        autoGains.erase(it->first);
                        it = sinks.erase(it);
                    }
                    else
                    {
                        ++it;
                    }
                }

                const float sourceVolume = GetEndpointVolumeScalar(source.id);

                for (const auto& target : wanted)
                {
                    auto& sink = sinks[target.id];
                    if (!sink || !sink->ok())
                    {
                        sink = std::make_unique<RenderSink>(target.id, format);
                        autoGains.erase(target.id);
                    }

                    // Р“СЂРѕРјРєРѕСЃС‚СЊ: СЏРІРЅРѕ Р·Р°РґР°РЅРЅР°СЏ РїРѕР»СЊР·РѕРІР°С‚РµР»РµРј РёР»Рё СЂР°РІРЅР°СЏ РіСЂРѕРјРєРѕСЃС‚Рё РёСЃС‚РѕС‡РЅРёРєР°.
                    if (target.gain >= 0.0f)
                    {
                        autoGains.erase(target.id);
                        SetEndpointVolumeScalar(target.id, target.gain);
                    }
                    else
                    {
                        autoGains[target.id] = -1.0f;
                        if (sourceVolume >= 0.0f)
                        {
                            SetEndpointVolumeScalar(target.id, sourceVolume);
                            autoGains[target.id] = sourceVolume;
                        }
                    }
                }

                int activeSinks = 0;
                for (auto& entry : sinks)
                {
                    if (entry.second && entry.second->ok())
                    {
                        ++activeSinks;
                    }
                }
                m_activeSinks.store(activeSinks);
            }

            // 2. РЎРјРµРЅР° РёСЃС‚РѕС‡РЅРёРєР°: СЏРІРЅРѕ РІС‹Р±СЂР°РЅРЅРѕРіРѕ РІ GUI РёР»Рё СѓСЃС‚СЂРѕР№СЃС‚РІР° РїРѕ СѓРјРѕР»С‡Р°РЅРёСЋ
            if ((now - lastSourceCheck) >= kSourceCheckIntervalMs)
            {
                lastSourceCheck = now;
                if (resolve_source().id != source.id)
                {
                    reopen = true;
                    break;
                }

                // РЈСЃС‚СЂРѕР№СЃС‚РІР° РІ СЂРµР¶РёРјРµ В«РєР°Рє РёСЃС‚РѕС‡РЅРёРєВ» СЃР»РµРґСѓСЋС‚ Р·Р° РµРіРѕ РіСЂРѕРјРєРѕСЃС‚СЊСЋ.
                if (!autoGains.empty())
                {
                    const float sourceVolume = GetEndpointVolumeScalar(source.id);
                    if (sourceVolume >= 0.0f)
                    {
                        for (auto& entry : autoGains)
                        {
                            if (std::fabs(entry.second - sourceVolume) > 0.005f)
                            {
                                entry.second = sourceVolume;
                                auto it = sinks.find(entry.first);
                                SetEndpointVolumeScalar(entry.first, sourceVolume);
                            }
                        }
                    }
                }
            }

            // 3. Р—Р°Р±РёСЂР°РµРј РІСЃС‘, С‡С‚Рѕ РЅР°РєРѕРїРёР»РѕСЃСЊ РІ loopback, Рё СЂР°СЃСЃС‹Р»Р°РµРј РїРѕ РІС‹С…РѕРґР°Рј
            UINT32 packetFrames = 0;
            HRESULT hr = capture->GetNextPacketSize(&packetFrames);

            while (SUCCEEDED(hr) && packetFrames > 0)
            {
                BYTE* data = nullptr;
                UINT32 frames = 0;
                DWORD flags = 0;

                hr = capture->GetBuffer(&data, &frames, &flags, nullptr, nullptr);
                if (FAILED(hr))
                {
                    break;
                }

                const bool silent = (flags & AUDCLNT_BUFFERFLAGS_SILENT) != 0;
                const float peak = ComputePeak(data, frames, format, silent);
                if (peak > 0.0f)
                {
                    float current = m_peak.load(std::memory_order_relaxed);
                    while (peak > current &&
                        !m_peak.compare_exchange_weak(current, peak, std::memory_order_relaxed))
                    {
                    }
                }

                for (auto& entry : sinks)
                {
                    if (entry.second && entry.second->ok())
                    {
                        entry.second->write(data, frames, silent);
                    }
                }

                hr = capture->ReleaseBuffer(frames);
                if (FAILED(hr))
                {
                    break;
                }

                hr = capture->GetNextPacketSize(&packetFrames);
            }

            if (FAILED(hr))
            {
                reopen = true; // endpoint РїСЂРѕРїР°Р»/СЃРјРµРЅРёР» С„РѕСЂРјР°С‚ вЂ” РїРµСЂРµРѕС‚РєСЂРѕРµРј
                captureFailed = true;
            }
        }

        sinks.clear();
        autoGains.clear();
        if (captureClient)
        {
            captureClient->Stop();
        }
        CoTaskMemFree(format);

        m_activeSinks.store(0);

        if (captureFailed && !stopRequested())
        {
            // Р”Р°С‘Рј СѓСЃС‚СЂРѕР№СЃС‚РІСѓ СЃС‚Р°Р±РёР»РёР·РёСЂРѕРІР°С‚СЊСЃСЏ РїРµСЂРµРґ РїРѕРІС‚РѕСЂРЅС‹Рј РѕС‚РєСЂС‹С‚РёРµРј.
            WaitForSingleObject(m_stopEvent, kCaptureRetryIntervalMs);
        }
    }

    {
        std::lock_guard lock(m_mutex);
        m_activeSource.clear();
    }
    m_activeSinks.store(0);

    if (mmcss)
    {
        AvRevertMmThreadCharacteristics(mmcss);
    }
    if (SUCCEEDED(hrCo))
    {
        CoUninitialize();
    }
}

