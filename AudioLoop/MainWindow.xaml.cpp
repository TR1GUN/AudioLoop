#include "pch.h"
#include "MainWindow.xaml.h"
#if __has_include("MainWindow.g.cpp")
#include "MainWindow.g.cpp"
#endif

using namespace winrt;
using namespace winrt::Microsoft::UI::Xaml;
using namespace winrt::Microsoft::UI::Xaml::Controls;
using namespace winrt::Microsoft::UI::Windowing;

namespace
{
    constexpr double kFlyoutAnimationMs = 180.0;
    constexpr int kFlyoutSlideDip = 64;

    std::wstring ModuleDirectory()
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

    std::wstring AssetPath(const wchar_t* relative)
    {
        return ModuleDirectory() + relative;
    }

    HICON LoadTrayIconFromAssets()
    {
        HICON icon = static_cast<HICON>(LoadImageW(nullptr, AssetPath(L"Assets\\tray.ico").c_str(), IMAGE_ICON,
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
    MainWindow::~MainWindow()
    {
        if (m_timer)
        {
            m_timer.Stop();
        }
        if (m_flyoutAnimTimer)
        {
            m_flyoutAnimTimer.Stop();
        }
        if (m_router)
        {
            m_router->stop();
        }
        if (m_flyoutWindow)
        {
            try
            {
                m_flyoutVisible = false;
                m_flyoutClosing = false;
                m_flyoutWindow.Close();
            }
            catch (...)
            {
            }
            m_flyoutWindow = nullptr;
            m_flyoutControl = nullptr;
        }
        m_tray.reset();
    }

    void MainWindow::InitializeComponent()
    {
        if (m_initialized)
        {
            return;
        }
        m_initialized = true;

        MainWindowT::InitializeComponent();

        auto appWindow = AppWindow();
        appWindow.Resize({ 940, 640 });
        appWindow.SetIcon(hstring{ AssetPath(L"Assets\\app.ico") });

        // Кнопка закрытия прячет окно в трей, а не завершает программу.
        appWindow.Closing([this](auto const& sender, auto const& args)
            {
                if (!m_exiting)
                {
                    args.Cancel(true);
                    sender.Hide();
                }
            });

        m_router = std::make_unique<AudioRouter>();

        m_timer = DispatcherTimer();
        m_timer.Interval(std::chrono::milliseconds(120));
        m_timer.Tick([this](auto const&, auto const&) { OnTimerTick(); });
        m_timer.Start();

        m_flyoutAnimTimer = DispatcherTimer();
        m_flyoutAnimTimer.Interval(std::chrono::milliseconds(15));
        m_flyoutAnimTimer.Tick([this](auto const&, auto const&) { OnFlyoutAnimationTick(); });

        LoadDevices();

        m_tray = std::make_unique<TrayIcon>(
            LoadTrayIconFromAssets(),
            L"AudioLoop — дублирование звука",
            [this] { ToggleTrayFlyout(); },
            [this] { DispatcherQueue().TryEnqueue([this] { ExitApplication(); }); });
    }

    void MainWindow::LoadDevices()
    {
        m_suppressEvents = true;

        TargetsList().Items().Clear();
        SourceCombo().Items().Clear();
        m_rows.clear();

        SourceCombo().Items().Append(box_value(hstring{ L"Системное устройство по умолчанию" }));

        for (auto& info : EnumerateRenderEndpoints())
        {
            auto row = std::make_unique<DeviceRow>();
            row->info = std::move(info);

            CheckBox check;
            check.MinWidth(0);
            check.HorizontalAlignment(HorizontalAlignment::Stretch);
            check.HorizontalContentAlignment(HorizontalAlignment::Stretch);
            check.VerticalAlignment(VerticalAlignment::Center);

            TextBlock name;
            name.Text(row->info.friendlyName);
            name.VerticalAlignment(VerticalAlignment::Center);
            name.TextTrimming(TextTrimming::CharacterEllipsis);
            check.Content(name);

            TextBlock badge;
            badge.Text(L"источник");
            badge.FontSize(12);
            badge.Opacity(0.6);
            badge.VerticalAlignment(VerticalAlignment::Center);
            badge.Margin({ 8, 0, 0, 0 });
            badge.Visibility(Visibility::Collapsed);

            StackPanel volumePanel;
            volumePanel.Orientation(Orientation::Horizontal);
            volumePanel.Spacing(6);
            volumePanel.VerticalAlignment(VerticalAlignment::Center);
            volumePanel.Visibility(Visibility::Collapsed);

            Slider slider;
            slider.Minimum(0.0);
            slider.Maximum(100.0);
            slider.StepFrequency(1.0);
            slider.Width(130);
            slider.VerticalAlignment(VerticalAlignment::Center);
            ToolTipService::SetToolTip(slider, box_value(hstring{ L"Громкость устройства" }));

            TextBlock volumeText;
            volumeText.Width(38);
            volumeText.FontSize(12);
            volumeText.VerticalAlignment(VerticalAlignment::Center);
            volumeText.Opacity(0.75);

            volumePanel.Children().Append(slider);
            volumePanel.Children().Append(volumeText);

            Grid grid;
            ColumnDefinition nameColumn;
            nameColumn.Width(GridLengthHelper::FromValueAndType(1, GridUnitType::Star));
            ColumnDefinition extraColumn;
            extraColumn.Width(GridLengthHelper::Auto());
            grid.ColumnDefinitions().Append(nameColumn);
            grid.ColumnDefinitions().Append(extraColumn);
            grid.Children().Append(check);
            grid.Children().Append(badge);
            grid.Children().Append(volumePanel);
            Grid::SetColumn(check, 0);
            Grid::SetColumn(badge, 1);
            Grid::SetColumn(volumePanel, 1);

            ListViewItem item;
            item.HorizontalContentAlignment(HorizontalAlignment::Stretch);
            item.Padding({ 12, 8, 12, 8 });
            item.Content(grid);

            const std::wstring id = row->info.id;
            check.Checked([this, id](auto const&, auto const&)
                {
                    if (!m_suppressEvents)
                    {
                        SetTargetSelected(id, true, false);
                    }
                });
            check.Unchecked([this, id](auto const&, auto const&)
                {
                    if (!m_suppressEvents)
                    {
                        SetTargetSelected(id, false, false);
                    }
                });

            DeviceRow* raw = row.get();
            slider.ValueChanged([this, id, raw](
                winrt::Windows::Foundation::IInspectable const&,
                winrt::Microsoft::UI::Xaml::Controls::Primitives::RangeBaseValueChangedEventArgs const& args)
                {
                    if (m_suppressEvents)
                    {
                        return;
                    }

                    const double percent = std::clamp(args.NewValue(), 0.0, 100.0);
                    const float scalar = static_cast<float>(percent / 100.0);

                    auto& state = m_targetVolumes[id];
                    state.value = scalar;
                    state.manual = true;
                    SetEndpointVolumeScalar(id, scalar);

                    if (raw && raw->volumeText)
                    {
                        raw->volumeText.Text(hstring{ std::to_wstring(static_cast<int>(std::lround(percent))) + L"%" });
                    }

                    if (m_router)
                    {
                        m_router->set_targets(BuildTargetGains());
                    }
                });

            row->item = item;
            row->check = check;
            row->name = name;
            row->badge = badge;
            row->volumePanel = volumePanel;
            row->volumeSlider = slider;
            row->volumeText = volumeText;

            TargetsList().Items().Append(item);
            SourceCombo().Items().Append(box_value(hstring{ row->info.friendlyName }));

            m_rows.push_back(std::move(row));
        }

        // Убираем из выбранных устройств те, что больше не существуют.
        std::vector<std::wstring> existing;
        existing.reserve(m_rows.size());
        for (const auto& row : m_rows)
        {
            existing.push_back(row->info.id);
        }
        m_selectedTargets.erase(
            std::remove_if(m_selectedTargets.begin(), m_selectedTargets.end(),
                [&](const std::wstring& id)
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

        SourceCombo().SelectedIndex(0);
        m_suppressEvents = false;

        UpdateRowStates();
        UpdateStatus();
    }

    void MainWindow::SourceCombo_SelectionChanged(
        winrt::Windows::Foundation::IInspectable const&,
        winrt::Microsoft::UI::Xaml::Controls::SelectionChangedEventArgs const&)
    {
        if (m_suppressEvents || !m_router)
        {
            return;
        }

        m_router->set_source(SelectedSourceId());
        UpdateRowStates();
        UpdateStatus();
    }

    void MainWindow::RoutingToggle_Toggled(
        winrt::Windows::Foundation::IInspectable const&,
        winrt::Microsoft::UI::Xaml::RoutedEventArgs const&)
    {
        if (m_suppressEvents || !m_router)
        {
            return;
        }

        if (RoutingToggle().IsOn())
        {
            UpdateRowStates();
            if (!StartRouting())
            {
                SyncRoutingToggle();
                UpdateStatus();
                return;
            }
        }
        else
        {
            StopRouting();
        }

        UpdateStatus();
    }

    void MainWindow::RefreshButton_Click(
        winrt::Windows::Foundation::IInspectable const&,
        winrt::Microsoft::UI::Xaml::RoutedEventArgs const&)
    {
        HideTrayFlyout();

        if (m_router)
        {
            m_router->stop();
        }

        m_suppressEvents = true;
        RoutingToggle().IsOn(false);
        m_suppressEvents = false;
        LevelBar().Value(0.0);

        LoadDevices();
    }

    void MainWindow::SyncTargetControls()
    {
        const bool previousSuppress = m_suppressEvents;
        m_suppressEvents = true;

        for (auto& row : m_rows)
        {
            const bool isSource = !m_activeSource.empty() && row->info.id == m_activeSource;
            const bool activeTarget = !isSource && IsTargetSelected(row->info.id);

            row->check.IsEnabled(!isSource);
            row->badge.Visibility(isSource ? Visibility::Visible : Visibility::Collapsed);
            row->volumePanel.Visibility(activeTarget ? Visibility::Visible : Visibility::Collapsed);

            const auto current = row->check.IsChecked();
            const bool isChecked = current && current.Value();
            if (isChecked != activeTarget)
            {
                row->check.IsChecked(activeTarget);
            }

            if (activeTarget)
            {
                auto it = m_targetVolumes.find(row->info.id);
                const float scalar = (it != m_targetVolumes.end()) ? it->second.value : 1.0f;
                const double percent = std::clamp(scalar * 100.0, 0.0, 100.0);

                if (std::fabs(row->volumeSlider.Value() - percent) > 0.25)
                {
                    row->volumeSlider.Value(percent);
                }
                row->volumeText.Text(hstring{ std::to_wstring(static_cast<int>(std::lround(percent))) + L"%" });
            }
        }

        m_suppressEvents = previousSuppress;

        if (m_flyoutControl)
        {
            auto* control = winrt::get_self<TrayFlyout>(m_flyoutControl);
            for (const auto& row : m_rows)
            {
                if (!m_activeSource.empty() && row->info.id == m_activeSource)
                {
                    continue;
                }
                control->SetDeviceState(row->info.id, IsTargetSelected(row->info.id));
            }
        }
    }

    void MainWindow::SyncAutoVolumes()
    {
        if (m_selectedTargets.empty() || m_activeSource.empty())
        {
            return;
        }

        const float sourceVolume = GetEndpointVolumeScalar(m_activeSource);
        if (sourceVolume < 0.0f)
        {
            return;
        }

        bool changed = false;
        for (const auto& id : m_selectedTargets)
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

        if (changed)
        {
            SyncTargetControls();
        }
    }

    bool MainWindow::IsTargetSelected(std::wstring const& id) const
    {
        if (!m_activeSource.empty() && id == m_activeSource)
        {
            return false;
        }
        return std::find(m_selectedTargets.begin(), m_selectedTargets.end(), id) != m_selectedTargets.end();
    }

    void MainWindow::SetTargetSelected(std::wstring const& id, bool selected, bool fromFlyout)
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
                SyncTargetControls();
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

        if (fromFlyout)
        {
            if (selected && !m_router->running())
            {
                StartRouting();
            }
            else if (!selected && m_selectedTargets.empty() && m_router->running())
            {
                StopRouting();
            }
        }

        SyncTargetControls();
        UpdateStatus();
    }

    std::vector<AudioRouter::TargetGain> MainWindow::BuildTargetGains() const
    {
        std::vector<AudioRouter::TargetGain> targets;
        for (const auto& id : m_selectedTargets)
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

    void MainWindow::InitializeTargetVolume(std::wstring const& id)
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

    bool MainWindow::StartRouting()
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

        m_router->set_source(SelectedSourceId());
        m_router->set_targets(std::move(targets));
        m_router->start();
        SyncRoutingToggle();
        return true;
    }

    void MainWindow::StopRouting()
    {
        if (!m_router)
        {
            return;
        }

        m_router->stop();
        LevelBar().Value(0.0);
        SyncRoutingToggle();
    }

    void MainWindow::SyncRoutingToggle()
    {
        if (!m_router)
        {
            return;
        }

        const bool running = m_router->running();
        if (RoutingToggle().IsOn() != running)
        {
            m_suppressEvents = true;
            RoutingToggle().IsOn(running);
            m_suppressEvents = false;
        }
    }

    void MainWindow::UpdateRowStates()
    {
        std::wstring source = SelectedSourceId();
        if (source.empty())
        {
            source = GetDefaultRenderEndpointId();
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

        SyncTargetControls();

        if (targetsChanged && m_router)
        {
            m_router->set_targets(BuildTargetGains());
        }

        if (sourceChanged)
        {
            SyncAutoVolumes();
        }

        if (m_flyoutVisible && sourceChanged)
        {
            RefreshFlyoutData();
        }
    }

    void MainWindow::UpdateStatus()
    {
        if (!m_router)
        {
            return;
        }

        const size_t targetCount = CheckedTargets().size();
        std::wstring text;

        if (m_router->running())
        {
            text = L"Дублирование включено";
            text += L" · источник: " + SourceDisplayName();
            text += L" · устройств: " + std::to_wstring(targetCount);

            if (targetCount > 0 && m_router->active_sinks() == 0)
            {
                text += L" · подключение…";
            }
        }
        else if (targetCount == 0)
        {
            text = L"Дублирование выключено. Отметьте устройства и включите переключатель.";
        }
        else
        {
            text = L"Дублирование выключено. Выбрано устройств: " + std::to_wstring(targetCount);
        }

        StatusText().Text(hstring{ text });
    }

    void MainWindow::OnTimerTick()
    {
        if (!m_router)
        {
            return;
        }

        const float peak = m_router->take_peak();
        const double current = LevelBar().Value();
        LevelBar().Value(std::max(std::min(1.0, static_cast<double>(peak) * 2.0), current * 0.7));

        ++m_ticks;

        if (m_router->running())
        {
            const std::wstring active = m_router->active_source();
            if (!active.empty() && active != m_activeSource)
            {
                UpdateRowStates();
            }
        }

        // Раз в ~1 секунду обновляем пометку источника и громкость авто-целей.
        if ((m_ticks % 10) == 0)
        {
            UpdateRowStates();
            SyncAutoVolumes();
        }

        UpdateStatus();
    }

    std::vector<std::wstring> MainWindow::CheckedTargets() const
    {
        std::vector<std::wstring> ids;
        for (const auto& id : m_selectedTargets)
        {
            if (id != m_activeSource)
            {
                ids.push_back(id);
            }
        }
        return ids;
    }

    std::wstring MainWindow::SelectedSourceId()
    {
        const int32_t index = SourceCombo().SelectedIndex();
        if (index > 0 && index <= static_cast<int32_t>(m_rows.size()))
        {
            return m_rows[static_cast<size_t>(index - 1)]->info.id;
        }

        return {};
    }

    std::wstring MainWindow::SourceDisplayName() const
    {
        for (const auto& row : m_rows)
        {
            if (row->info.id == m_activeSource)
            {
                return row->info.friendlyName;
            }
        }

        return m_activeSource.empty() ? L"системное устройство по умолчанию" : L"недоступное устройство";
    }

    HWND MainWindow::WindowHandle()
    {
        HWND hwnd{};
        if (auto native = this->try_as<::IWindowNative>())
        {
            native->get_WindowHandle(&hwnd);
        }
        return hwnd;
    }

    HWND MainWindow::FlyoutWindowHandle()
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

    void MainWindow::EnsureTrayFlyout()
    {
        if (m_flyoutWindow)
        {
            return;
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
                SetTargetSelected(id, enabled, true);
            };
        control->OnOpenSettings = [this]
            {
                HideTrayFlyout();
                ShowFromTray();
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

    void MainWindow::RefreshFlyoutData()
    {
        if (!m_flyoutControl)
        {
            return;
        }

        std::vector<FlyoutDevice> devices;
        std::wstring sourceGlyph = L"\uE767";

        for (const auto& row : m_rows)
        {
            if (!m_activeSource.empty() && row->info.id == m_activeSource)
            {
                sourceGlyph = AudioEndpointGlyph(row->info.formFactor);
                continue;
            }

            FlyoutDevice device;
            device.id = row->info.id;
            device.name = row->info.friendlyName;
            device.glyph = AudioEndpointGlyph(row->info.formFactor);
            device.enabled = IsTargetSelected(row->info.id);
            devices.push_back(std::move(device));
        }

        auto* control = winrt::get_self<TrayFlyout>(m_flyoutControl);
        control->SetData(SourceDisplayName(), std::move(sourceGlyph), std::move(devices));
    }

    void MainWindow::ShowTrayFlyout()
    {
        if (!m_router)
        {
            return;
        }

        UpdateRowStates();
        EnsureTrayFlyout();
        RefreshFlyoutData();

        int deviceCount = 0;
        for (const auto& row : m_rows)
        {
            if (row->info.id != m_activeSource)
            {
                ++deviceCount;
            }
        }

        const double widthDip = 360.0;
        const double listDip = deviceCount > 0 ? deviceCount * 56.0 : 64.0;
        const double heightDip = std::clamp(94.0 + listDip, 170.0, 620.0);

        HWND hwnd = FlyoutWindowHandle();
        const double scale = hwnd ? static_cast<double>(GetDpiForWindow(hwnd)) / 96.0 : 1.0;
        const int widthPx = static_cast<int>(std::lround(widthDip * scale));
        const int heightPx = static_cast<int>(std::lround(heightDip * scale));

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

    void MainWindow::HideTrayFlyout()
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
            m_flyoutClosing = false;
            if (m_flyoutAnimTimer)
            {
                m_flyoutAnimTimer.Stop();
            }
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

    void MainWindow::ToggleTrayFlyout()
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

    void MainWindow::OnFlyoutAnimationTick()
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
                m_flyoutClosing = false;
                if (m_flyoutWindow)
                {
                    m_flyoutWindow.AppWindow().Hide();
                }
            }
        }
    }

    void MainWindow::ShowFromTray()
    {
        HideTrayFlyout();

        auto appWindow = AppWindow();

        if (auto presenter = appWindow.Presenter().try_as<OverlappedPresenter>())
        {
            if (presenter.State() == OverlappedPresenterState::Minimized)
            {
                presenter.Restore();
            }
        }

        appWindow.Show();
        Activate();
        SetForegroundWindow(WindowHandle());
    }

    void MainWindow::ExitApplication()
    {
        if (m_exiting)
        {
            return;
        }
        m_exiting = true;

        if (m_timer)
        {
            m_timer.Stop();
        }
        if (m_flyoutAnimTimer)
        {
            m_flyoutAnimTimer.Stop();
        }
        if (m_router)
        {
            m_router->stop();
        }
        if (m_flyoutWindow)
        {
            m_flyoutVisible = false;
            m_flyoutClosing = false;
            m_flyoutWindow.Close();
            m_flyoutWindow = nullptr;
            m_flyoutControl = nullptr;
        }
        m_tray.reset();

        Application::Current().Exit();
    }
}
