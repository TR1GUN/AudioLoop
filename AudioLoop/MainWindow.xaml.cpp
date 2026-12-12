#include "pch.h"
#include "MainWindow.xaml.h"
#if __has_include("MainWindow.g.cpp")
#include "MainWindow.g.cpp"
#endif

using namespace winrt;
using namespace winrt::Microsoft::UI::Xaml;
using namespace winrt::Microsoft::UI::Xaml::Controls;

namespace winrt::AudioLoop::implementation
{
    MainWindow::~MainWindow()
    {
        if (m_timer)
        {
            m_timer.Stop();
        }
        if (m_router)
        {
            m_router->stop();
        }
    }

    void MainWindow::InitializeComponent()
    {
        MainWindowT::InitializeComponent();

        AppWindow().Resize({ 940, 640 });

        m_router = std::make_unique<AudioRouter>();

        m_timer = DispatcherTimer();
        m_timer.Interval(std::chrono::milliseconds(120));
        m_timer.Tick([this](auto const&, auto const&) { OnTimerTick(); });
        m_timer.Start();

        LoadDevices();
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
            badge.Margin({ 12, 0, 0, 0 });
            badge.Visibility(Visibility::Collapsed);

            Grid grid;
            ColumnDefinition nameColumn;
            nameColumn.Width(GridLengthHelper::FromValueAndType(1, GridUnitType::Star));
            ColumnDefinition badgeColumn;
            badgeColumn.Width(GridLengthHelper::Auto());
            grid.ColumnDefinitions().Append(nameColumn);
            grid.ColumnDefinitions().Append(badgeColumn);
            grid.Children().Append(check);
            grid.Children().Append(badge);
            Grid::SetColumn(check, 0);
            Grid::SetColumn(badge, 1);

            ListViewItem item;
            item.HorizontalContentAlignment(HorizontalAlignment::Stretch);
            item.Padding({ 12, 8, 12, 8 });
            item.Content(grid);

            check.Checked([this](auto const&, auto const&)
                {
                    if (!m_suppressEvents)
                    {
                        ApplyTargets();
                    }
                });
            check.Unchecked([this](auto const&, auto const&)
                {
                    if (!m_suppressEvents)
                    {
                        ApplyTargets();
                    }
                });

            row->item = item;
            row->check = check;
            row->name = name;
            row->badge = badge;

            TargetsList().Items().Append(item);
            SourceCombo().Items().Append(box_value(hstring{ row->info.friendlyName }));

            m_rows.push_back(std::move(row));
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
            auto targets = CheckedTargets();
            if (targets.empty())
            {
                m_suppressEvents = true;
                RoutingToggle().IsOn(false);
                m_suppressEvents = false;
                UpdateStatus();
                return;
            }

            m_router->set_source(SelectedSourceId());
            m_router->set_targets(std::move(targets));
            m_router->start();
        }
        else
        {
            m_router->stop();
            LevelBar().Value(0.0);
        }

        UpdateRowStates();
        UpdateStatus();
    }

    void MainWindow::RefreshButton_Click(
        winrt::Windows::Foundation::IInspectable const&,
        winrt::Microsoft::UI::Xaml::RoutedEventArgs const&)
    {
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

    void MainWindow::ApplyTargets()
    {
        if (!m_router)
        {
            return;
        }

        m_router->set_targets(CheckedTargets());
        UpdateStatus();
    }

    void MainWindow::UpdateRowStates()
    {
        std::wstring source = SelectedSourceId();
        if (source.empty())
        {
            source = GetDefaultRenderEndpointId();
        }
        m_activeSource = source;

        bool targetsChanged = false;

        m_suppressEvents = true;
        for (auto& row : m_rows)
        {
            const bool isSource = !source.empty() && row->info.id == source;
            row->check.IsEnabled(!isSource);
            row->badge.Visibility(isSource ? Visibility::Visible : Visibility::Collapsed);

            const auto checked = row->check.IsChecked();
            if (isSource && checked && checked.Value())
            {
                row->check.IsChecked(false);
                targetsChanged = true;
            }
        }
        m_suppressEvents = false;

        if (targetsChanged && m_router && m_router->running())
        {
            m_router->set_targets(CheckedTargets());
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

        // Раз в ~1 секунду обновляем пометку источника: устройство по умолчанию могло измениться.
        if ((m_ticks % 10) == 0)
        {
            UpdateRowStates();
        }

        UpdateStatus();
    }

    std::vector<std::wstring> MainWindow::CheckedTargets() const
    {
        std::vector<std::wstring> ids;

        for (const auto& row : m_rows)
        {
            const auto checked = row->check.IsChecked();
            if (checked && checked.Value() && row->info.id != m_activeSource)
            {
                ids.push_back(row->info.id);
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
}
