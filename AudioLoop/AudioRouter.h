#pragma once

#include <windows.h>

#include <atomic>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

// Захватывает системный звук с устройства-источника (loopback WASAPI)
// и воспроизводит его на всех выбранных устройствах вывода.
class AudioRouter
{
public:
    AudioRouter();
    ~AudioRouter();

    AudioRouter(const AudioRouter&) = delete;
    AudioRouter& operator=(const AudioRouter&) = delete;

    void start();
    void stop();
    bool running() const noexcept { return m_running; }

    // Пустой id — устройство воспроизведения по умолчанию (с отслеживанием смены).
    void set_source(std::wstring endpointId);

    // Устройства-цели с индивидуальной громкостью (0..1); < 0 — следовать за источником.
    struct TargetGain
    {
        std::wstring id;
        float gain = -1.0f;
    };

    void set_targets(std::vector<TargetGain> targets);

    // Реально открытый источник; пусто, пока захват не запущен.
    std::wstring active_source() const;

    // Сколько выходов сейчас реально воспроизводят звук.
    int active_sinks() const noexcept { return m_activeSinks.load(std::memory_order_relaxed); }

    // Пиковый уровень с момента прошлого вызова (0..1).
    float take_peak() noexcept;

private:
    struct SourceSelection
    {
        std::wstring id;
        bool followDefault = false;
    };

    SourceSelection resolve_source() const;
    void thread_main();

    mutable std::mutex m_mutex;
    std::wstring m_sourceId;              // пусто — источник по умолчанию
    std::vector<TargetGain> m_targets;
    std::wstring m_activeSource;

    std::atomic<bool> m_dirty{ false };
    std::atomic<float> m_peak{ 0.0f };
    std::atomic<int> m_activeSinks{ 0 };
    std::atomic<bool> m_running{ false };

    HANDLE m_stopEvent = nullptr;
    std::thread m_thread;
};
