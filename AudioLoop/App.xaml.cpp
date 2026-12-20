#include "pch.h"
#include "App.xaml.h"
#include "MainWindow.xaml.h"
#include "TrayIcon.h"
#include "TrayFlyout.xaml.h"
#include "AudioSession.h"
#include <winnls.h>

using namespace winrt;
using namespace winrt::Microsoft::UI::Xaml;
using namespace winrt::Microsoft::UI::Windowing;

// To learn more about WinUI, the WinUI project structure,
// and more about our project templates, see: http://aka.ms/winui-project-info.

namespace
{
    constexpr double kFlyoutAnimationMs = 180.0;
    constexpr int kFlyoutSlideDip = 64;
    constexpr double kFlyoutWidthDip = 360.0;
    constexpr double kFlyoutHeaderHeightDip = 94.0;
    constexpr double kFlyoutRowHeightDip = 56.0;
    constexpr int kFlyoutVisibleRows = 6;
    constexpr double kFlyoutHeightDip = kFlyoutHeaderHeightDip + kFlyoutVisibleRows * kFlyoutRowHeightDip;

    std::wstring ResolveAppLanguage()
    {
        wchar_t envLanguage[64]{};
        if (GetEnvironmentVariableW(L"AUDIOLOOP_LANG", envLanguage, 64) > 0)
        {
            return envLanguage;
        }

        ULONG languageCount = 0;
        ULONG bufferSize = 0;
        GetUserPreferredUILanguages(MUI_LANGUAGE_NAME, &languageCount, nullptr, &bufferSize);
        if (bufferSize > 0)
        {
            std::vector<wchar_t> languages(bufferSize);
            if (GetUserPreferredUILanguages(MUI_LANGUAGE_NAME, &languageCount, languages.data(), &bufferSize))
            {
                for (size_t i = 0; i < bufferSize;)
                {
                    std::wstring tag = languages.data() + i;
                    if (tag.empty())
                    {
                        break;
                    }
                    if (tag.size() >= 2 && (tag[0] == L'r' || tag[0] == L'R') && (tag[1] == L'u' || tag[1] == L'U'))
                    {
                        return L"ru-RU";
                    }
                    if (tag.size() >= 2 && (tag[0] == L'e' || tag[0] == L'E') && (tag[1] == L'n' || tag[1] == L'N'))
                    {
                        return L"en-US";
                    }
                    i += tag.size() + 1;
                }
            }
        }

        return L"ru-RU";
    }

    std::wstring AppModuleDirectory()
    {
        wchar_t modulePath[MAX_PATH]{};
        GetModuleFileNameW(nullptr, modulePath, MAX_PATH);

        std::wstring path(modulePath);
        const auto slash = path.find_last_of(L'\\');
        if (slash != std::wstring::npos)
        {
            path.resize(slash + 1);
        }
        return path;
    }

    HICON LoadTrayIconForApp()
    {
        const std::wstring iconPath = AppModuleDirectory() + L"Assets\\tray.ico";
        HICON icon = static_cast<HICON>(LoadImageW(nullptr, iconPath.c_str(), IMAGE_ICON,
            GetSystemMetrics(SM_CXICON),
            GetSystemMetrics(SM_CYICON),
            LR_LOADFROMFILE));
        if (!icon)
        {
            HICON shared = LoadIconW(nullptr, IDI_APPLICATION);
            icon = shared ? CopyIcon(shared) : nullptr;
        }
        return icon;
    }

    void ApplyFlyoutWindowStyle(HWND hwnd)
    {
        if (!hwnd)
        {
            return;
        }

        constexpr DWORD kDwmwaWindowCornerPreference = 33;
        constexpr int kDwmwcpRound = 2;
        const int preference = kDwmwcpRound;
        DwmSetWindowAttribute(hwnd, kDwmwaWindowCornerPreference, &preference, sizeof(preference));

        const LONG_PTR exStyle = GetWindowLongPtrW(hwnd, GWL_EXSTYLE);
        SetWindowLongPtrW(hwnd, GWL_EXSTYLE, (exStyle | WS_EX_TOOLWINDOW) & ~WS_EX_APPWINDOW);
    }
}

namespace winrt::AudioLoop::implementation
{
    /// <summary>
    /// Initializes the singleton application object.  This is the first line of authored code
    /// executed, and as such is the logical equivalent of main() or WinMain().
    /// </summary>
    App::App()
    {
        // Xaml objects should not call InitializeComponent during construction.
        // See https://github.com/microsoft/cppwinrt/tree/master/nuget#initializecomponent

#if defined _DEBUG && !defined DISABLE_XAML_GENERATED_BREAK_ON_UNHANDLED_EXCEPTION
        UnhandledException([](IInspectable const&, UnhandledExceptionEventArgs const& e)
        {
            if (IsDebuggerPresent())
            {
                auto errorMessage = e.Message();
                __debugbreak();
            }
        });
#endif
    }

    App::~App() = default;

    /// <summary>
    /// Invoked when the application is launched.
    /// </summary>
    /// <param name="e">Details about the launch request and process.</param>
    void App::OnLaunched([[maybe_unused]] LaunchActivatedEventArgs const& e)
    {
        const std::wstring appLanguage = ResolveAppLanguage();
        winrt::Microsoft::Windows::Globalization::ApplicationLanguages::PrimaryLanguageOverride(hstring{ appLanguage });

        m_session = std::make_unique<AudioSession>();
        m_session->RefreshDevices();

        // WinUI завершает процесс при закрытии последнего Window; скрытое пустое окно
        // удерживает приложение в трее, пока живы MainWindow/флайаут.
        m_keepAliveWindow = Window();

        m_tray = std::make_unique<TrayIcon>(
            LoadTrayIconForApp(),
            L"AudioLoop",
            [this] { OnTrayOpen(); },
            [this]
            {
                auto queue = winrt::Microsoft::UI::Dispatching::DispatcherQueue::GetForCurrentThread();
                if (queue)
                {
                    queue.TryEnqueue([this] { OnTrayExit(); });
                }
                else
                {
                    OnTrayExit();
                }
            });
    }

    AudioSession& App::Session()
    {
        return *m_session;
    }

    void App::EnsureMainWindow()
    {
        if (window)
        {
            return;
        }

        window = make<MainWindow>();
        if (auto* impl = winrt::get_self<MainWindow>(window))
        {
            impl->AttachApp(this);
        }
    }

    void App::ShowMainWindow()
    {
        EnsureMainWindow();
        if (!window)
        {
            return;
        }

        if (auto* impl = winrt::get_self<MainWindow>(window))
        {
            impl->ShowFromSession();
        }
    }

    void App::NotifyMainWindowClosed()
    {
        // Освобождаем окно после возврата из обработчика Closed, чтобы не удалить объект
        // во время исполнения его собственного события.
        auto release = [this]
        {
            window = nullptr;
            // Возвращаем ОС рабочие страницы, оставшиеся после закрытия тяжёлого окна.
            SetProcessWorkingSetSize(GetCurrentProcess(), static_cast<SIZE_T>(-1), static_cast<SIZE_T>(-1));
        };

        auto queue = winrt::Microsoft::UI::Dispatching::DispatcherQueue::GetForCurrentThread();
        if (queue)
        {
            queue.TryEnqueue(release);
        }
        else
        {
            release();
        }
    }

    void App::SyncMainWindowFromSession()
    {
        if (!window)
        {
            return;
        }

        if (auto* impl = winrt::get_self<MainWindow>(window))
        {
            impl->SyncFromSession();
        }
    }

    void App::RefreshTrayFlyoutData()
    {
        if (!m_flyoutControl || !m_session)
        {
            return;
        }

        std::vector<FlyoutDevice> devices;
        std::wstring sourceGlyph = L"\uE767";
        const std::wstring& activeSource = m_session->ActiveSource();

        for (auto const& deviceInfo : m_session->Devices())
        {
            if (!activeSource.empty() && deviceInfo.id == activeSource)
            {
                sourceGlyph = AudioEndpointGlyph(deviceInfo.formFactor);
                continue;
            }

            FlyoutDevice device;
            device.id = deviceInfo.id;
            device.name = deviceInfo.friendlyName;
            device.glyph = AudioEndpointGlyph(deviceInfo.formFactor);
            device.enabled = m_session->IsTargetSelected(deviceInfo.id);
            devices.push_back(std::move(device));
        }

        auto* control = winrt::get_self<TrayFlyout>(m_flyoutControl);
        control->SetData(m_session->SourceDisplayName(), std::move(sourceGlyph), std::move(devices));
    }

    void App::OnTrayOpen()
    {
        ToggleTrayFlyout();
    }

    void App::OnTrayExit()
    {
        if (m_session)
        {
            m_session->StopRouting();
        }
        CloseTrayFlyoutWindow();

        if (window)
        {
            auto closing = window;
            window = nullptr;
            try
            {
                closing.Close();
            }
            catch (...)
            {
            }
        }

        if (m_keepAliveWindow)
        {
            auto keepAlive = m_keepAliveWindow;
            m_keepAliveWindow = nullptr;
            try
            {
                keepAlive.Close();
            }
            catch (...)
            {
            }
        }

        Application::Current().Exit();
    }

    void App::EnsureTrayFlyout()
    {
        if (m_flyoutWindow)
        {
            return;
        }

        if (!m_flyoutAnimTimer)
        {
            m_flyoutAnimTimer = DispatcherTimer();
            m_flyoutAnimTimer.Interval(std::chrono::milliseconds(15));
            m_flyoutAnimTimer.Tick([this](auto const&, auto const&) { OnFlyoutAnimationTick(); });
        }

        m_flyoutWindow = Window();
        m_flyoutWindow.Title(L"AudioLoop");
        m_flyoutWindow.SystemBackdrop(winrt::Microsoft::UI::Xaml::Media::DesktopAcrylicBackdrop());

        auto appWindow = m_flyoutWindow.AppWindow();
        auto presenter = OverlappedPresenter::CreateForContextMenu();
        presenter.IsAlwaysOnTop(true);
        appWindow.SetPresenter(presenter);

        m_flyoutControl = winrt::AudioLoop::TrayFlyout();
        auto* control = winrt::get_self<TrayFlyout>(m_flyoutControl);
        control->OnToggle = [this](std::wstring const& id, bool enabled)
            {
                if (!m_session)
                {
                    return;
                }
                m_session->SetTargetSelected(id, enabled);
                SyncMainWindowFromSession();
            };
        control->OnOpenSettings = [this]
            {
                HideTrayFlyout();
                ShowMainWindow();
            };

        m_flyoutWindow.Content(m_flyoutControl);

        m_flyoutWindow.Activated([this](auto const&, WindowActivatedEventArgs const& args)
            {
                if (args.WindowActivationState() == WindowActivationState::Deactivated && m_flyoutVisible)
                {
                    m_flyoutAutoHiddenTick = GetTickCount64();
                    HideTrayFlyout();
                }
            });

        ApplyFlyoutWindowStyle(FlyoutWindowHandle());
    }

    void App::ShowTrayFlyout()
    {
        if (!m_session)
        {
            return;
        }

        EnsureTrayFlyout();
        RefreshTrayFlyoutData();

        HWND hwnd = FlyoutWindowHandle();
        const double scale = hwnd ? static_cast<double>(GetDpiForWindow(hwnd)) / 96.0 : 1.0;
        const int widthPx = static_cast<int>(std::lround(kFlyoutWidthDip * scale));
        const int heightPx = static_cast<int>(std::lround(kFlyoutHeightDip * scale));

        RECT anchor{};
        bool hasAnchor = false;
        if (m_tray && m_tray->GetIconRect(anchor))
        {
            hasAnchor = true;
        }
        else
        {
            POINT cursor{};
            if (GetCursorPos(&cursor))
            {
                anchor = { cursor.x, cursor.y, cursor.x + 1, cursor.y + 1 };
                hasAnchor = true;
            }
        }

        int x = 0;
        int y = 0;
        bool positioned = false;

        if (hasAnchor)
        {
            MONITORINFO mi{};
            mi.cbSize = sizeof(mi);
            if (GetMonitorInfoW(MonitorFromRect(&anchor, MONITOR_DEFAULTTONEAREST), &mi))
            {
                const RECT& work = mi.rcWork;
                const RECT& mon = mi.rcMonitor;
                const int gap = static_cast<int>(std::lround(8.0 * scale));
                const int centerX = (anchor.left + anchor.right) / 2;

                if (work.bottom < mon.bottom)
                {
                    x = centerX - widthPx / 2;
                    y = work.bottom - heightPx - gap;
                }
                else if (work.top > mon.top)
                {
                    x = centerX - widthPx / 2;
                    y = work.top + gap;
                }
                else if (work.right < mon.right)
                {
                    x = work.right - widthPx - gap;
                    y = anchor.top - heightPx / 2;
                }
                else if (work.left > mon.left)
                {
                    x = work.left + gap;
                    y = anchor.top - heightPx / 2;
                }
                else
                {
                    x = centerX - widthPx / 2;
                    y = anchor.top - heightPx - gap;
                }

                x = std::clamp(x,
                    static_cast<int>(work.left),
                    std::max(static_cast<int>(work.left), static_cast<int>(work.right) - widthPx));
                y = std::clamp(y,
                    static_cast<int>(work.top),
                    std::max(static_cast<int>(work.top), static_cast<int>(work.bottom) - heightPx));
                positioned = true;
            }
        }

        if (!positioned)
        {
            RECT work{};
            SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
            x = work.right - widthPx - 8;
            y = work.bottom - heightPx - 8;
        }

        const int slidePx = static_cast<int>(std::lround(kFlyoutSlideDip * scale));
        const bool wasVisible = hwnd && IsWindowVisible(hwnd);
        int startY = y + slidePx;

        if (wasVisible)
        {
            RECT current{};
            if (GetWindowRect(hwnd, &current))
            {
                startY = current.top;
            }
            m_flyoutWindow.AppWindow().MoveAndResize(winrt::Windows::Graphics::RectInt32{ x, startY, widthPx, heightPx });
        }
        else
        {
            m_flyoutWindow.AppWindow().MoveAndResize(winrt::Windows::Graphics::RectInt32{ x, startY, widthPx, heightPx });
        }

        m_flyoutAutoHiddenTick = 0;
        m_flyoutFinalX = x;
        m_flyoutFinalY = y;
        m_flyoutSlidePx = slidePx;
        m_flyoutVisible = true;
        m_flyoutClosing = false;
        m_flyoutAnimStartY = startY;
        m_flyoutAnimEndY = y;
        m_flyoutAnimStartTick = GetTickCount64();

        if (!wasVisible)
        {
            m_flyoutWindow.AppWindow().Show();
            m_flyoutWindow.Activate();
            hwnd = FlyoutWindowHandle();
            ApplyFlyoutWindowStyle(hwnd);
        }
        else
        {
            m_flyoutWindow.Activate();
        }

        if (hwnd)
        {
            SetForegroundWindow(hwnd);
        }

        if (m_flyoutAnimTimer)
        {
            m_flyoutAnimTimer.Start();
        }
    }

    void App::HideTrayFlyout()
    {
        m_flyoutVisible = false;

        if (!m_flyoutWindow)
        {
            m_flyoutClosing = false;
            return;
        }

        HWND hwnd = FlyoutWindowHandle();
        if (!hwnd || !IsWindowVisible(hwnd))
        {
            CloseTrayFlyoutWindow();
            return;
        }

        if (m_flyoutClosing)
        {
            return;
        }

        RECT current{};
        GetWindowRect(hwnd, &current);
        m_flyoutClosing = true;
        m_flyoutAnimStartY = current.top;
        m_flyoutAnimEndY = m_flyoutFinalY + m_flyoutSlidePx;
        m_flyoutAnimStartTick = GetTickCount64();

        if (m_flyoutAnimTimer)
        {
            m_flyoutAnimTimer.Start();
        }
    }

    void App::ToggleTrayFlyout()
    {
        if (m_flyoutVisible)
        {
            HideTrayFlyout();
            return;
        }

        // Клик по иконке трея одновременно деактивирует уже открытое окно;
        // не открываем его заново в том же жесте.
        if (m_flyoutAutoHiddenTick != 0 && (GetTickCount64() - m_flyoutAutoHiddenTick) < 300)
        {
            m_flyoutAutoHiddenTick = 0;
            return;
        }

        ShowTrayFlyout();
    }

    void App::CloseTrayFlyoutWindow()
    {
        if (m_flyoutAnimTimer)
        {
            m_flyoutAnimTimer.Stop();
        }

        m_flyoutVisible = false;
        m_flyoutClosing = false;

        if (m_flyoutWindow)
        {
            auto flyout = m_flyoutWindow;
            m_flyoutWindow = nullptr;
            m_flyoutControl = nullptr;
            try
            {
                flyout.Close();
            }
            catch (...)
            {
            }
        }
        else
        {
            m_flyoutControl = nullptr;
        }
    }

    HWND App::FlyoutWindowHandle()
    {
        HWND hwnd{};
        if (m_flyoutWindow)
        {
            if (auto native = m_flyoutWindow.try_as<::IWindowNative>())
            {
                native->get_WindowHandle(&hwnd);
            }
        }
        return hwnd;
    }

    void App::OnFlyoutAnimationTick()
    {
        if (!m_flyoutWindow)
        {
            if (m_flyoutAnimTimer)
            {
                m_flyoutAnimTimer.Stop();
            }
            return;
        }

        const double elapsed = static_cast<double>(GetTickCount64() - m_flyoutAnimStartTick);
        const double t = std::min(1.0, elapsed / kFlyoutAnimationMs);
        const double eased = m_flyoutClosing
            ? (t * t * t)
            : (1.0 - std::pow(1.0 - t, 3.0));

        const int y = static_cast<int>(std::lround(
            m_flyoutAnimStartY + (m_flyoutAnimEndY - m_flyoutAnimStartY) * eased));

        HWND hwnd = FlyoutWindowHandle();
        if (hwnd)
        {
            SetWindowPos(hwnd, nullptr, m_flyoutFinalX, y, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
        }

        if (t >= 1.0)
        {
            if (m_flyoutAnimTimer)
            {
                m_flyoutAnimTimer.Stop();
            }

            if (m_flyoutClosing)
            {
                CloseTrayFlyoutWindow();
            }
        }
    }
}
