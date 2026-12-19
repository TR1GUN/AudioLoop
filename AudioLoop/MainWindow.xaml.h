#pragma once

#include "MainWindow.g.h"

#include "AudioEndpoints.h"
#include "AudioRouter.h"
#include "TrayFlyout.xaml.h"
#include "TrayIcon.h"

#include <map>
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
            winrt::Microsoft::UI::Xaml::Controls::StackPanel volumePanel{ nullptr };
            winrt::Microsoft::UI::Xaml::Controls::Slider volumeSlider{ nullptr };
            winrt::Microsoft::UI::Xaml::Controls::TextBlock volumeText{ nullptr };
        };

        struct TargetVolume
        {
            float value = 1.0f;
            bool manual = false;
        };

        void LoadDevices();
        void UpdateRowStates();
        void UpdateStatus();
        void OnTimerTick();
        void SyncTargetControls();
        void SyncAutoVolumes();

        bool IsTargetSelected(std::wstring const& id) const;
        void SetTargetSelected(std::wstring const& id, bool selected, bool fromFlyout);
        std::vector<AudioRouter::TargetGain> BuildTargetGains() const;
        void InitializeTargetVolume(std::wstring const& id);

        bool StartRouting();
        void StopRouting();
        void SyncRoutingToggle();

        void ShowFromTray();
        void ExitApplication();
        HWND WindowHandle();

        void EnsureTrayFlyout();
        void RefreshFlyoutData();
        void ShowTrayFlyout();
        void HideTrayFlyout();
        void ToggleTrayFlyout();
        HWND FlyoutWindowHandle();
        void OnFlyoutAnimationTick();

        std::vector<std::wstring> CheckedTargets() const;
        std::wstring SelectedSourceId();
        std::wstring SourceDisplayName() const;

        std::unique_ptr<AudioRouter> m_router;
        std::unique_ptr<TrayIcon> m_tray;
        std::vector<std::unique_ptr<DeviceRow>> m_rows;
        std::vector<std::wstring> m_selectedTargets;
        std::map<std::wstring, TargetVolume> m_targetVolumes;
        winrt::Microsoft::UI::Xaml::Window m_flyoutWindow{ nullptr };
        winrt::AudioLoop::TrayFlyout m_flyoutControl{ nullptr };
        winrt::Microsoft::UI::Xaml::DispatcherTimer m_timer{ nullptr };
        winrt::Microsoft::UI::Xaml::DispatcherTimer m_flyoutAnimTimer{ nullptr };
        std::wstring m_activeSource;
        int m_ticks = 0;
        bool m_suppressEvents = false;
        bool m_flyoutVisible = false;
        bool m_flyoutClosing = false;
        ULONGLONG m_flyoutAutoHiddenTick = 0;
        int m_flyoutFinalX = 0;
        int m_flyoutFinalY = 0;
        int m_flyoutSlidePx = 0;
        int m_flyoutAnimStartY = 0;
        int m_flyoutAnimEndY = 0;
        ULONGLONG m_flyoutAnimStartTick = 0;
        bool m_initialized = false;
        bool m_exiting = false;
    };
}

namespace winrt::AudioLoop::factory_implementation
{
    struct MainWindow : MainWindowT<MainWindow, implementation::MainWindow>
    {
    };
}
