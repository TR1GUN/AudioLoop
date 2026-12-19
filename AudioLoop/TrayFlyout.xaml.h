#pragma once

#include "TrayFlyout.g.h"

#include <functional>
#include <string>
#include <vector>

namespace winrt::AudioLoop::implementation
{
    struct FlyoutDevice
    {
        std::wstring id;
        std::wstring name;
        std::wstring glyph;
        bool enabled = false;
    };

    struct TrayFlyout : TrayFlyoutT<TrayFlyout>
    {
        TrayFlyout();

        void SetData(std::wstring sourceName, std::wstring sourceGlyph, std::vector<FlyoutDevice> devices);
        void SetDeviceState(std::wstring const& id, bool enabled);

        std::function<void(std::wstring const&, bool)> OnToggle;
        std::function<void()> OnOpenSettings;

        void OpenSettings_Click(
            winrt::Windows::Foundation::IInspectable const& sender,
            winrt::Microsoft::UI::Xaml::RoutedEventArgs const& args);

    private:
        struct RowControl
        {
            std::wstring id;
            winrt::Microsoft::UI::Xaml::Controls::ToggleSwitch toggle{ nullptr };
        };

        void RebuildSource();
        void RebuildList();

        std::wstring m_sourceName;
        std::wstring m_sourceGlyph = L"\uE767";
        std::vector<FlyoutDevice> m_devices;
        std::vector<RowControl> m_rows;
        bool m_suppressEvents = false;
    };
}

namespace winrt::AudioLoop::factory_implementation
{
    struct TrayFlyout : TrayFlyoutT<TrayFlyout, implementation::TrayFlyout>
    {
    };
}
