#pragma once

#include "AudioEndpoints.h"
#include "AudioRouter.h"

#include <map>
#include <memory>
#include <string>
#include <vector>

// Состояние дублирования звука, общее для основного окна и флайаута трея.
// Не зависит от WinUI-окон и переживает закрытие основного окна.
class AudioSession
{
public:
    struct TargetVolume
    {
        float value = 1.0f;
        bool manual = false;
    };

    AudioSession();
    ~AudioSession();

    AudioSession(const AudioSession&) = delete;
    AudioSession& operator=(const AudioSession&) = delete;

    void RefreshDevices();

    std::vector<AudioEndpointInfo> const& Devices() const noexcept { return m_devices; }
    std::vector<std::wstring> const& SelectedTargets() const noexcept { return m_selectedTargets; }
    std::map<std::wstring, TargetVolume> const& TargetVolumes() const noexcept { return m_targetVolumes; }
    std::wstring const& ActiveSource() const noexcept { return m_activeSource; }

    std::wstring SourceDisplayName() const;
    std::wstring RouterActiveSource() const;
    bool IsTargetSelected(std::wstring const& id) const;
    void SetTargetSelected(std::wstring const& id, bool selected);
    void SetSource(std::wstring const& sourceId);
    bool SetActiveSource(std::wstring const& sourceId);
    void SetTargetVolume(std::wstring const& id, float scalar);
    bool StartRouting();
    void StopRouting();
    bool Running() const;
    int ActiveSinks() const;
    float TakePeak();
    bool SyncAutoVolumes();
    size_t CheckedTargetCount() const;

private:
    bool HasDevice(std::wstring const& id) const;
    void InitializeTargetVolume(std::wstring const& id);
    std::vector<AudioRouter::TargetGain> BuildTargetGains() const;

    std::unique_ptr<AudioRouter> m_router;
    std::vector<AudioEndpointInfo> m_devices;
    std::vector<std::wstring> m_selectedTargets;
    std::map<std::wstring, TargetVolume> m_targetVolumes;
    std::wstring m_activeSource;
};
