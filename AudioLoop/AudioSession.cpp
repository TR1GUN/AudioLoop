#include "pch.h"
#include "AudioSession.h"
#include "Localization.h"

AudioSession::AudioSession()
    : m_router(std::make_unique<AudioRouter>())
{
}

AudioSession::~AudioSession() = default;

bool AudioSession::HasDevice(std::wstring const& id) const
{
    return std::any_of(m_devices.begin(), m_devices.end(),
        [&](AudioEndpointInfo const& device) { return device.id == id; });
}

void AudioSession::RefreshDevices()
{
    m_devices = EnumerateRenderEndpoints();

    std::vector<std::wstring> existing;
    existing.reserve(m_devices.size());
    for (auto const& device : m_devices)
    {
        existing.push_back(device.id);
    }

    m_selectedTargets.erase(
        std::remove_if(m_selectedTargets.begin(), m_selectedTargets.end(),
            [&](std::wstring const& id)
            {
                return std::find(existing.begin(), existing.end(), id) == existing.end();
            }),
        m_selectedTargets.end());

    for (auto it = m_targetVolumes.begin(); it != m_targetVolumes.end();)
    {
        if (std::find(existing.begin(), existing.end(), it->first) == existing.end())
        {
            it = m_targetVolumes.erase(it);
        }
        else
        {
            ++it;
        }
    }

    std::wstring source = GetDefaultRenderEndpointId();
    if (source.empty() || !HasDevice(source))
    {
        source = m_devices.empty() ? std::wstring{} : m_devices.front().id;
    }

    const bool sourceChanged = (source != m_activeSource);
    m_activeSource = source;

    bool targetsChanged = false;
    if (!source.empty())
    {
        const auto before = m_selectedTargets.size();
        m_selectedTargets.erase(
            std::remove(m_selectedTargets.begin(), m_selectedTargets.end(), source),
            m_selectedTargets.end());
        if (m_selectedTargets.size() != before)
        {
            m_targetVolumes.erase(source);
            targetsChanged = true;
        }
    }

    if (targetsChanged && m_router)
    {
        m_router->set_targets(BuildTargetGains());
    }

    if (sourceChanged)
    {
        SyncAutoVolumes();
    }
}

std::wstring AudioSession::SourceDisplayName() const
{
    for (auto const& device : m_devices)
    {
        if (device.id == m_activeSource)
        {
            return device.friendlyName;
        }
    }

    return m_activeSource.empty()
        ? Localization::Get(L"SourceNotSelected")
        : Localization::Get(L"SourceUnavailable");
}

std::wstring AudioSession::RouterActiveSource() const
{
    return m_router ? m_router->active_source() : std::wstring{};
}

bool AudioSession::IsTargetSelected(std::wstring const& id) const
{
    if (!m_activeSource.empty() && id == m_activeSource)
    {
        return false;
    }
    return std::find(m_selectedTargets.begin(), m_selectedTargets.end(), id) != m_selectedTargets.end();
}

void AudioSession::SetTargetSelected(std::wstring const& id, bool selected)
{
    if (!m_router || id.empty())
    {
        return;
    }

    bool newlySelected = false;

    if (selected)
    {
        if (!m_activeSource.empty() && id == m_activeSource)
        {
            return;
        }
        if (!IsTargetSelected(id))
        {
            m_selectedTargets.push_back(id);
            newlySelected = true;
        }
    }
    else
    {
        m_selectedTargets.erase(
            std::remove(m_selectedTargets.begin(), m_selectedTargets.end(), id),
            m_selectedTargets.end());
        m_targetVolumes.erase(id);
    }

    if (newlySelected)
    {
        InitializeTargetVolume(id);
    }

    m_router->set_targets(BuildTargetGains());

    if (selected && !m_router->running())
    {
        StartRouting();
    }
    else if (!selected && m_selectedTargets.empty() && m_router->running())
    {
        StopRouting();
    }
}

void AudioSession::SetSource(std::wstring const& sourceId)
{
    if (m_router)
    {
        m_router->set_source(sourceId);
    }
    SetActiveSource(sourceId);
}

bool AudioSession::SetActiveSource(std::wstring const& sourceId)
{
    const bool sourceChanged = (sourceId != m_activeSource);
    m_activeSource = sourceId;

    bool targetsChanged = false;
    if (!sourceId.empty())
    {
        const auto before = m_selectedTargets.size();
        m_selectedTargets.erase(
            std::remove(m_selectedTargets.begin(), m_selectedTargets.end(), sourceId),
            m_selectedTargets.end());
        if (m_selectedTargets.size() != before)
        {
            m_targetVolumes.erase(sourceId);
            targetsChanged = true;
        }
    }

    if (targetsChanged && m_router)
    {
        m_router->set_targets(BuildTargetGains());
    }

    if (sourceChanged)
    {
        SyncAutoVolumes();
    }

    return sourceChanged;
}

void AudioSession::SetTargetVolume(std::wstring const& id, float scalar)
{
    auto& state = m_targetVolumes[id];
    state.value = scalar;
    state.manual = true;
    SetEndpointVolumeScalar(id, scalar);

    if (m_router)
    {
        m_router->set_targets(BuildTargetGains());
    }
}

bool AudioSession::StartRouting()
{
    if (!m_router)
    {
        return false;
    }

    auto targets = BuildTargetGains();
    if (targets.empty())
    {
        return false;
    }

    m_router->set_source(m_activeSource);
    m_router->set_targets(std::move(targets));
    m_router->start();
    return true;
}

void AudioSession::StopRouting()
{
    if (m_router)
    {
        m_router->stop();
    }
}

bool AudioSession::Running() const
{
    return m_router && m_router->running();
}

int AudioSession::ActiveSinks() const
{
    return m_router ? m_router->active_sinks() : 0;
}

float AudioSession::TakePeak()
{
    return m_router ? m_router->take_peak() : 0.0f;
}

bool AudioSession::SyncAutoVolumes()
{
    if (m_selectedTargets.empty() || m_activeSource.empty())
    {
        return false;
    }

    const float sourceVolume = GetEndpointVolumeScalar(m_activeSource);
    if (sourceVolume < 0.0f)
    {
        return false;
    }

    bool changed = false;
    for (auto const& id : m_selectedTargets)
    {
        if (id == m_activeSource)
        {
            continue;
        }

        auto it = m_targetVolumes.find(id);
        if (it != m_targetVolumes.end() && !it->second.manual)
        {
            if (std::fabs(it->second.value - sourceVolume) > 0.005f)
            {
                it->second.value = sourceVolume;
                SetEndpointVolumeScalar(id, sourceVolume);
                changed = true;
            }
        }
    }

    return changed;
}

size_t AudioSession::CheckedTargetCount() const
{
    size_t count = 0;
    for (auto const& id : m_selectedTargets)
    {
        if (m_activeSource.empty() || id != m_activeSource)
        {
            ++count;
        }
    }
    return count;
}

void AudioSession::InitializeTargetVolume(std::wstring const& id)
{
    float sourceVolume = 1.0f;
    if (!m_activeSource.empty())
    {
        const float value = GetEndpointVolumeScalar(m_activeSource);
        if (value >= 0.0f)
        {
            sourceVolume = value;
        }
    }

    sourceVolume = std::clamp(sourceVolume, 0.0f, 1.0f);

    TargetVolume state;
    state.value = sourceVolume;
    state.manual = false;
    m_targetVolumes[id] = state;
    SetEndpointVolumeScalar(id, sourceVolume);
}

std::vector<AudioRouter::TargetGain> AudioSession::BuildTargetGains() const
{
    std::vector<AudioRouter::TargetGain> targets;
    for (auto const& id : m_selectedTargets)
    {
        if (!m_activeSource.empty() && id == m_activeSource)
        {
            continue;
        }

        AudioRouter::TargetGain target;
        target.id = id;

        auto it = m_targetVolumes.find(id);
        if (it != m_targetVolumes.end() && it->second.manual)
        {
            target.gain = it->second.value;
        }

        targets.push_back(std::move(target));
    }
    return targets;
}
