#include "pch.h"
#include "MainWindow.xaml.h"
#if __has_include("MainWindow.g.cpp")
#include "MainWindow.g.cpp"
#endif
#include "App.xaml.h"
#include "AudioSession.h"
#include "Localization.h"

using namespace winrt;
using namespace winrt::Microsoft::UI::Xaml;
using namespace winrt::Microsoft::UI::Xaml::Controls;
using namespace winrt::Microsoft::UI::Windowing;

namespace
{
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
}

namespace winrt::AudioLoop::implementation
{
    MainWindow::~MainWindow()
    {
        if (m_timer)
        {
            m_timer.Stop();
            m_timerRunning = false;
        }
    }

    void MainWindow::InitializeComponent()
    {
        if (m_initialized)
        {
            return;
        }
        m_initialized = true;

        MainWindowT::InitializeComponent();

        winrt::Microsoft::UI::Xaml::Automation::AutomationProperties::SetName(
            SourceCombo(), hstring{ Localization::Get(L"SourceComboAutomationName") });
        ToolTipService::SetToolTip(
            RefreshButton(), box_value(hstring{ Localization::Get(L"RefreshButtonToolTip") }));
        winrt::Microsoft::UI::Xaml::Automation::AutomationProperties::SetName(
            RefreshButton(), hstring{ Localization::Get(L"RefreshButtonAutomationName") });
        winrt::Microsoft::UI::Xaml::Automation::AutomationProperties::SetName(
            RoutingToggle(), hstring{ Localization::Get(L"RoutingToggleAutomationName") });
        ToolTipService::SetToolTip(
            LevelBar(), box_value(hstring{ Localization::Get(L"LevelBarToolTip") }));

        auto appWindow = AppWindow();
        appWindow.Resize({ 896, 796 });
        appWindow.SetIcon(hstring{ AssetPath(L"Assets\\app.ico") });

        if (winrt::Microsoft::UI::Composition::SystemBackdrops::MicaController::IsSupported())
        {
            SystemBackdrop(winrt::Microsoft::UI::Xaml::Media::MicaBackdrop());
            RootLayout().Background(nullptr);
        }

        // Закрытие окна освобождает его ресурсы; приложение продолжает работу в трее.
        Closed([this](auto const&, auto const&)
            {
                if (m_timer)
                {
                    m_timer.Stop();
                    m_timerRunning = false;
                }
                if (m_app)
                {
                    m_app->NotifyMainWindowClosed();
                }
            });

        m_timer = DispatcherTimer();
        m_timer.Interval(std::chrono::milliseconds(200));
        m_timer.Tick([this](auto const&, auto const&) { OnTimerTick(); });
    }

    void MainWindow::AttachApp(App* app)
    {
        m_app = app;
        LoadDevices();
    }

    AudioSession& MainWindow::Session()
    {
        return m_app->Session();
    }

    void MainWindow::LoadDevices()
    {
        m_suppressEvents = true;

        TargetsList().Items().Clear();
        SourceList().Items().Clear();
        m_rows.clear();

        for (auto const& info : Session().Devices())
        {
            auto row = std::make_unique<DeviceRow>();
            row->info = info;

            FontIcon deviceIcon;
            deviceIcon.Glyph(hstring{ AudioEndpointGlyph(row->info.formFactor) });
            deviceIcon.FontSize(16);
            deviceIcon.Opacity(0.85);
            deviceIcon.VerticalAlignment(VerticalAlignment::Center);

            TextBlock name;
            name.Text(row->info.friendlyName);
            name.VerticalAlignment(VerticalAlignment::Center);
            name.TextTrimming(TextTrimming::CharacterEllipsis);

            Slider slider;
            slider.Minimum(0.0);
            slider.Maximum(100.0);
            slider.StepFrequency(1.0);
            slider.Width(140);
            slider.VerticalAlignment(VerticalAlignment::Center);
            ToolTipService::SetToolTip(slider, box_value(hstring{ Localization::Get(L"DeviceVolumeToolTip") }));

            TextBlock volumeText;
            volumeText.Width(40);
            volumeText.FontSize(12);
            volumeText.VerticalAlignment(VerticalAlignment::Center);
            volumeText.Opacity(0.75);

            StackPanel volumePanel;
            volumePanel.Orientation(Orientation::Horizontal);
            volumePanel.Spacing(6);
            volumePanel.MinWidth(190);
            volumePanel.VerticalAlignment(VerticalAlignment::Center);
            volumePanel.Visibility(Visibility::Collapsed);
            volumePanel.Children().Append(slider);
            volumePanel.Children().Append(volumeText);

            ToggleSwitch toggle;
            toggle.MinWidth(0);
            toggle.OnContent(box_value(hstring{ L"" }));
            toggle.OffContent(box_value(hstring{ L"" }));
            toggle.VerticalAlignment(VerticalAlignment::Center);
            toggle.HorizontalAlignment(HorizontalAlignment::Right);

            Grid nameGrid;
            ColumnDefinition iconColumn;
            iconColumn.Width(GridLengthHelper::Auto());
            ColumnDefinition nameColumn;
            nameColumn.Width(GridLengthHelper::FromValueAndType(1, GridUnitType::Star));
            nameGrid.ColumnDefinitions().Append(iconColumn);
            nameGrid.ColumnDefinitions().Append(nameColumn);
            nameGrid.ColumnSpacing(10);
            nameGrid.Children().Append(deviceIcon);
            nameGrid.Children().Append(name);
            Grid::SetColumn(deviceIcon, 0);
            Grid::SetColumn(name, 1);

            Grid grid;
            ColumnDefinition deviceNameColumn;
            deviceNameColumn.Width(GridLengthHelper::FromValueAndType(1, GridUnitType::Star));
            ColumnDefinition volumeColumn;
            volumeColumn.Width(GridLengthHelper::FromPixels(190));
            ColumnDefinition toggleColumn;
            toggleColumn.Width(GridLengthHelper::FromPixels(96));
            grid.ColumnDefinitions().Append(deviceNameColumn);
            grid.ColumnDefinitions().Append(volumeColumn);
            grid.ColumnDefinitions().Append(toggleColumn);
            grid.ColumnSpacing(10);
            grid.Children().Append(nameGrid);
            grid.Children().Append(volumePanel);
            grid.Children().Append(toggle);
            Grid::SetColumn(nameGrid, 0);
            Grid::SetColumn(volumePanel, 1);
            Grid::SetColumn(toggle, 2);

            ListViewItem item;
            item.HorizontalContentAlignment(HorizontalAlignment::Stretch);
            item.Padding({ 12, 8, 12, 8 });
            item.Content(grid);

            const std::wstring id = row->info.id;
            toggle.Toggled([this, id](winrt::Windows::Foundation::IInspectable const& sender, winrt::Microsoft::UI::Xaml::RoutedEventArgs const&)
                {
                    if (m_suppressEvents || !m_app)
                    {
                        return;
                    }
                    Session().SetTargetSelected(id, sender.as<ToggleSwitch>().IsOn());
                    SyncTargetControls();
                    UpdateStatus();
                    UpdateTimerState();
                    m_app->RefreshTrayFlyoutData();
                });

            DeviceRow* raw = row.get();
            slider.ValueChanged([this, id, raw](
                winrt::Windows::Foundation::IInspectable const&,
                winrt::Microsoft::UI::Xaml::Controls::Primitives::RangeBaseValueChangedEventArgs const& args)
                {
                    if (m_suppressEvents || !m_app)
                    {
                        return;
                    }

                    const double percent = std::clamp(args.NewValue(), 0.0, 100.0);
                    const float scalar = static_cast<float>(percent / 100.0);

                    Session().SetTargetVolume(id, scalar);

                    if (raw && raw->volumeText)
                    {
                        raw->volumeText.Text(hstring{ std::to_wstring(static_cast<int>(std::lround(percent))) + L"%" });
                    }
                });

            row->item = item;
            row->name = name;
            row->toggle = toggle;
            row->volumePanel = volumePanel;
            row->volumeSlider = slider;
            row->volumeText = volumeText;

            TargetsList().Items().Append(item);

            FontIcon sourceIcon;
            sourceIcon.Glyph(hstring{ AudioEndpointGlyph(row->info.formFactor) });
            sourceIcon.FontSize(16);
            sourceIcon.Opacity(0.85);
            sourceIcon.VerticalAlignment(VerticalAlignment::Center);

            TextBlock sourceName;
            sourceName.Text(row->info.friendlyName);
            sourceName.VerticalAlignment(VerticalAlignment::Center);
            sourceName.TextTrimming(TextTrimming::CharacterEllipsis);

            Grid sourceGrid;
            ColumnDefinition sourceIconColumn;
            sourceIconColumn.Width(GridLengthHelper::Auto());
            ColumnDefinition sourceNameColumn;
            sourceNameColumn.Width(GridLengthHelper::FromValueAndType(1, GridUnitType::Star));
            sourceGrid.ColumnDefinitions().Append(sourceIconColumn);
            sourceGrid.ColumnDefinitions().Append(sourceNameColumn);
            sourceGrid.ColumnSpacing(10);
            sourceGrid.Children().Append(sourceIcon);
            sourceGrid.Children().Append(sourceName);
            Grid::SetColumn(sourceIcon, 0);
            Grid::SetColumn(sourceName, 1);

            ListViewItem sourceItem;
            sourceItem.HorizontalContentAlignment(HorizontalAlignment::Stretch);
            sourceItem.Padding({ 8, 6, 8, 6 });
            sourceItem.Content(sourceGrid);
            SourceList().Items().Append(sourceItem);

            m_rows.push_back(std::move(row));
        }

        const bool hasDevices = !m_rows.empty();
        TargetsList().Visibility(hasDevices ? Visibility::Visible : Visibility::Collapsed);
        EmptyHint().Visibility(hasDevices ? Visibility::Collapsed : Visibility::Visible);
        SourceCombo().IsEnabled(hasDevices);

        const std::wstring activeSource = Session().ActiveSource();
        int32_t sourceIndex = 0;
        for (size_t i = 0; i < m_rows.size(); ++i)
        {
            if (!activeSource.empty() && m_rows[i]->info.id == activeSource)
            {
                sourceIndex = static_cast<int32_t>(i);
                break;
            }
        }
        m_sourceIndex = sourceIndex;
        UpdateSourceButtonText();
        m_suppressEvents = false;

        UpdateRowStates();
        UpdateStatus();
    }

    void MainWindow::UpdateSourceButtonText()
    {
        std::wstring label = Localization::Get(L"NoOutputDevices");
        if (m_sourceIndex >= 0 && m_sourceIndex < static_cast<int32_t>(m_rows.size()))
        {
            label = m_rows[static_cast<size_t>(m_sourceIndex)]->info.friendlyName;
        }

        SourceComboText().Text(hstring{ label });
    }

    void MainWindow::SourceList_ItemClick(
        winrt::Windows::Foundation::IInspectable const&,
        winrt::Microsoft::UI::Xaml::Controls::ItemClickEventArgs const& args)
    {
        if (m_suppressEvents || !m_app)
        {
            return;
        }

        uint32_t index = 0;
        if (!SourceList().Items().IndexOf(args.ClickedItem(), index))
        {
            return;
        }

        m_sourceIndex = static_cast<int32_t>(index);
        UpdateSourceButtonText();
        SourceFlyout().Hide();

        const std::wstring sourceId = SelectedSourceId();
        if (!sourceId.empty() && sourceId != GetDefaultRenderEndpointId())
        {
            SetDefaultRenderEndpoint(sourceId);
        }

        Session().SetSource(sourceId);
        UpdateRowStates();
        UpdateStatus();
        UpdateTimerState();
        m_app->RefreshTrayFlyoutData();
    }

    void MainWindow::RoutingToggle_Toggled(
        winrt::Windows::Foundation::IInspectable const&,
        winrt::Microsoft::UI::Xaml::RoutedEventArgs const&)
    {
        if (m_suppressEvents || !m_app)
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
        m_app->RefreshTrayFlyoutData();
    }

    void MainWindow::RefreshButton_Click(
        winrt::Windows::Foundation::IInspectable const&,
        winrt::Microsoft::UI::Xaml::RoutedEventArgs const&)
    {
        if (!m_app)
        {
            return;
        }

        m_app->HideTrayFlyout();
        Session().StopRouting();
        UpdateTimerState();

        m_suppressEvents = true;
        RoutingToggle().IsOn(false);
        m_suppressEvents = false;
        LevelBar().Value(0.0);

        Session().RefreshDevices();
        LoadDevices();
        m_app->RefreshTrayFlyoutData();
    }

    void MainWindow::SyncTargetControls()
    {
        if (!IsMainWindowVisible() || !m_app)
        {
            return;
        }

        auto& session = Session();
        const std::wstring& activeSource = session.ActiveSource();
        const auto& targetVolumes = session.TargetVolumes();

        const bool previousSuppress = m_suppressEvents;
        m_suppressEvents = true;

        for (auto& row : m_rows)
        {
            const bool isSource = !activeSource.empty() && row->info.id == activeSource;
            const bool activeTarget = !isSource && session.IsTargetSelected(row->info.id);

            row->item.Visibility(isSource ? Visibility::Collapsed : Visibility::Visible);
            row->volumePanel.Visibility(activeTarget ? Visibility::Visible : Visibility::Collapsed);

            if (row->toggle.IsOn() != activeTarget)
            {
                row->toggle.IsOn(activeTarget);
            }

            if (activeTarget)
            {
                auto it = targetVolumes.find(row->info.id);
                const float scalar = (it != targetVolumes.end()) ? it->second.value : 1.0f;
                const double percent = std::clamp(scalar * 100.0, 0.0, 100.0);

                if (std::fabs(row->volumeSlider.Value() - percent) > 0.25)
                {
                    row->volumeSlider.Value(percent);
                }
                row->volumeText.Text(hstring{ std::to_wstring(static_cast<int>(std::lround(percent))) + L"%" });
            }
        }

        m_suppressEvents = previousSuppress;
    }

    bool MainWindow::StartRouting()
    {
        if (!m_app || !Session().StartRouting())
        {
            return false;
        }

        SyncRoutingToggle();
        UpdateTimerState();
        return true;
    }

    void MainWindow::StopRouting()
    {
        if (!m_app)
        {
            return;
        }

        Session().StopRouting();
        LevelBar().Value(0.0);
        SyncRoutingToggle();
        UpdateTimerState();
    }

    void MainWindow::SyncRoutingToggle()
    {
        if (!m_app)
        {
            return;
        }

        const bool running = Session().Running();
        if (RoutingToggle().IsOn() != running)
        {
            m_suppressEvents = true;
            RoutingToggle().IsOn(running);
            m_suppressEvents = false;
        }
    }

    void MainWindow::UpdateRowStates()
    {
        if (!m_app)
        {
            return;
        }

        std::wstring source = SelectedSourceId();
        if (source.empty())
        {
            source = GetDefaultRenderEndpointId();
        }

        const bool sourceChanged = Session().SetActiveSource(source);
        SyncTargetControls();

        if (sourceChanged)
        {
            m_app->RefreshTrayFlyoutData();
        }
    }

    void MainWindow::UpdateStatus()
    {
        if (!m_app || !IsMainWindowVisible())
        {
            return;
        }

        auto& session = Session();
        const size_t targetCount = session.CheckedTargetCount();
        const bool running = session.Running();
        const bool connecting = running && targetCount > 0 && session.ActiveSinks() == 0;
        std::wstring text;
        std::wstring details;

        if (running)
        {
            text = Localization::Get(L"StatusRunning");
            if (connecting)
            {
                text += Localization::Get(L"StatusConnectingSuffix");
            }

            details = Localization::Format(L"StatusDetails",
                { session.SourceDisplayName(), std::to_wstring(targetCount) });
        }
        else if (targetCount == 0)
        {
            text = Localization::Get(L"StatusOffNoTargets");
        }
        else
        {
            text = Localization::Format(L"StatusOffWithTargets", { std::to_wstring(targetCount) });
        }

        if (m_lastStatusText != text)
        {
            StatusText().Text(hstring{ text });
            m_lastStatusText = text;
        }

        if (m_lastStatusDetails != details)
        {
            StatusDetailsText().Text(hstring{ details });
            StatusDetailsText().Visibility(details.empty() ? Visibility::Collapsed : Visibility::Visible);
            m_lastStatusDetails = details;
        }

        const int state = running ? (connecting ? 2 : 1) : 0;
        if (m_lastStatusState != state)
        {
            StatusDotOn().Visibility(running && !connecting ? Visibility::Visible : Visibility::Collapsed);
            StatusDotOff().Visibility(running ? Visibility::Collapsed : Visibility::Visible);
            StatusRing().Visibility(connecting ? Visibility::Visible : Visibility::Collapsed);

            if (StatusRing().IsActive() != connecting)
            {
                StatusRing().IsActive(connecting);
            }

            m_lastStatusState = state;
        }
    }

    void MainWindow::OnTimerTick()
    {
        if (!m_app)
        {
            return;
        }

        auto& session = Session();
        const bool windowVisible = IsMainWindowVisible();
        const float peak = session.TakePeak();
        if (windowVisible)
        {
            const double current = LevelBar().Value();
            LevelBar().Value(std::max(std::min(1.0, static_cast<double>(peak) * 2.0), current * 0.7));
        }

        ++m_ticks;

        if (session.Running())
        {
            const std::wstring active = session.RouterActiveSource();
            if (!active.empty() && active != session.ActiveSource())
            {
                UpdateRowStates();
            }
        }

        // Раз в ~1 секунду (5 тиков по 200 мс) обновляем пометку источника и громкость авто-целей.
        if ((m_ticks % 5) == 0)
        {
            UpdateRowStates();
            if (session.SyncAutoVolumes())
            {
                SyncTargetControls();
            }
        }

        UpdateStatus();
    }

    std::wstring MainWindow::SelectedSourceId()
    {
        if (m_sourceIndex >= 0 && m_sourceIndex < static_cast<int32_t>(m_rows.size()))
        {
            return m_rows[static_cast<size_t>(m_sourceIndex)]->info.id;
        }

        return {};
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

    bool MainWindow::IsMainWindowVisible()
    {
        HWND hwnd = WindowHandle();
        return hwnd && IsWindowVisible(hwnd);
    }

    void MainWindow::UpdateTimerState()
    {
        if (!m_timer || !m_app)
        {
            return;
        }

        const bool shouldRun = Session().Running();
        if (shouldRun && !m_timerRunning)
        {
            m_timer.Start();
            m_timerRunning = true;
        }
        else if (!shouldRun && m_timerRunning)
        {
            m_timer.Stop();
            m_timerRunning = false;
        }
    }

    void MainWindow::ShowFromSession()
    {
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

        SyncFromSession();
    }

    void MainWindow::SyncFromSession()
    {
        if (!m_app)
        {
            return;
        }

        SyncRoutingToggle();
        UpdateRowStates();

        if (!Session().Running())
        {
            LevelBar().Value(0.0);
        }

        UpdateStatus();
        UpdateTimerState();
    }
}