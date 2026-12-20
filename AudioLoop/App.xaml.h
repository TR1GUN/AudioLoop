#pragma once

#include "App.xaml.g.h"
#include "MainWindow.xaml.h"
#include "TrayFlyout.xaml.h"

#include <cstdint>
#include <memory>

class TrayIcon;
class AudioSession;

namespace winrt::AudioLoop::implementation
{
    struct App : AppT<App>
    {
        App();
        ~App();

        void OnLaunched(Microsoft::UI::Xaml::LaunchActivatedEventArgs const&);

        AudioSession& Session();
        void RefreshTrayFlyoutData();
        void SyncMainWindowFromSession();
        void NotifyMainWindowClosed();
        void HideTrayFlyout();

    private:
        void EnsureMainWindow();
        void ShowMainWindow();
        void ToggleTrayFlyout();
        void ShowTrayFlyout();
        void EnsureTrayFlyout();
        void CloseTrayFlyoutWindow();
        HWND FlyoutWindowHandle();
        void OnFlyoutAnimationTick();
        void OnTrayOpen();
        void OnTrayExit();

        winrt::AudioLoop::MainWindow window{ nullptr };
        winrt::Microsoft::UI::Xaml::Window m_keepAliveWindow{ nullptr };
        std::unique_ptr<TrayIcon> m_tray;
        std::unique_ptr<AudioSession> m_session;
        winrt::Microsoft::UI::Xaml::Window m_flyoutWindow{ nullptr };
        winrt::AudioLoop::TrayFlyout m_flyoutControl{ nullptr };
        winrt::Microsoft::UI::Xaml::DispatcherTimer m_flyoutAnimTimer{ nullptr };
        bool m_flyoutVisible = false;
        bool m_flyoutClosing = false;
        uint64_t m_flyoutAutoHiddenTick = 0;
        int m_flyoutFinalX = 0;
        int m_flyoutFinalY = 0;
        int m_flyoutSlidePx = 0;
        int m_flyoutAnimStartY = 0;
        int m_flyoutAnimEndY = 0;
        uint64_t m_flyoutAnimStartTick = 0;
    };
}
