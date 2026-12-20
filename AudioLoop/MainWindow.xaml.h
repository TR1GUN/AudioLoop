#pragma once

#include "MainWindow.g.h"

#include "AudioEndpoints.h"

#include <memory>
#include <string>
#include <vector>

class AudioSession;

namespace winrt::AudioLoop::implementation
{
    struct App;

    struct MainWindow : MainWindowT<MainWindow>
    {
        MainWindow() = default;
        ~MainWindow();

        void InitializeComponent();
        void AttachApp(App* app);
        void ShowFromSession();
        void SyncFromSession();
        HWND WindowHandle();

        void SourceList_ItemClick(
            winrt::Windows::Foundation::IInspectable const& sender,
            winrt::Microsoft::UI::Xaml::Controls::ItemClickEventArgs const& args);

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
            winrt::Microsoft::UI::Xaml::Controls::ToggleSwitch toggle{ nullptr };
            winrt::Microsoft::UI::Xaml::Controls::TextBlock name{ nullptr };
            winrt::Microsoft::UI::Xaml::Controls::StackPanel volumePanel{ nullptr };
            winrt::Microsoft::UI::Xaml::Controls::Slider volumeSlider{ nullptr };
            winrt::Microsoft::UI::Xaml::Controls::TextBlock volumeText{ nullptr };
        };

        AudioSession& Session();

        void LoadDevices();
        void UpdateRowStates();
        void UpdateStatus();
        void OnTimerTick();
        void SyncTargetControls();

        bool StartRouting();
        void StopRouting();
        void SyncRoutingToggle();

        bool IsMainWindowVisible();
        void UpdateTimerState();

        std::wstring SelectedSourceId();
        void UpdateSourceButtonText();

        App* m_app = nullptr;
        std::vector<std::unique_ptr<DeviceRow>> m_rows;
        winrt::Microsoft::UI::Xaml::DispatcherTimer m_timer{ nullptr };
        int32_t m_sourceIndex = 0;
        int m_ticks = 0;
        bool m_suppressEvents = false;
        bool m_timerRunning = false;
        std::wstring m_lastStatusText;
        std::wstring m_lastStatusDetails;
        int m_lastStatusState = -1;
        bool m_initialized = false;
    };
}

namespace winrt::AudioLoop::factory_implementation
{
    struct MainWindow : MainWindowT<MainWindow, implementation::MainWindow>
    {
    };
}
