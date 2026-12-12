#pragma once

#include "MainWindow.g.h"

#include "AudioEndpoints.h"
#include "AudioRouter.h"

#include <memory>
#include <string>
#include <vector>

namespace winrt::AudioLoop::implementation
{
    struct MainWindow : MainWindowT<MainWindow>
    {
        MainWindow() = default;
        ~MainWindow();

        void InitializeComponent();

        void SourceCombo_SelectionChanged(
            winrt::Windows::Foundation::IInspectable const& sender,
            winrt::Microsoft::UI::Xaml::Controls::SelectionChangedEventArgs const& args);

        void RoutingToggle_Toggled(
            winrt::Windows::Foundation::IInspectable const& sender,
            winrt::Microsoft::UI::Xaml::RoutedEventArgs const& args);

        void RefreshButton_Click(
            winrt::Windows::Foundation::IInspectable const& sender,
            winrt::Microsoft::UI::Xaml::RoutedEventArgs const& args);

    private:
        struct DeviceRow
        {
            AudioEndpointInfo info;
            winrt::Microsoft::UI::Xaml::Controls::ListViewItem item{ nullptr };
            winrt::Microsoft::UI::Xaml::Controls::CheckBox check{ nullptr };
            winrt::Microsoft::UI::Xaml::Controls::TextBlock name{ nullptr };
            winrt::Microsoft::UI::Xaml::Controls::TextBlock badge{ nullptr };
        };

        void LoadDevices();
        void UpdateRowStates();
        void UpdateStatus();
        void OnTimerTick();
        void ApplyTargets();

        std::vector<std::wstring> CheckedTargets() const;
        std::wstring SelectedSourceId();
        std::wstring SourceDisplayName() const;

        std::unique_ptr<AudioRouter> m_router;
        std::vector<std::unique_ptr<DeviceRow>> m_rows;
        winrt::Microsoft::UI::Xaml::DispatcherTimer m_timer{ nullptr };
        std::wstring m_activeSource;
        int m_ticks = 0;
        bool m_suppressEvents = false;
    };
}

namespace winrt::AudioLoop::factory_implementation
{
    struct MainWindow : MainWindowT<MainWindow, implementation::MainWindow>
    {
    };
}
