#include "pch.h"
#include "TrayFlyout.xaml.h"
#if __has_include("TrayFlyout.g.cpp")
#include "TrayFlyout.g.cpp"
#endif
#include "Localization.h"

using namespace winrt;
using namespace winrt::Microsoft::UI::Xaml;
using namespace winrt::Microsoft::UI::Xaml::Controls;

namespace winrt::AudioLoop::implementation
{
    TrayFlyout::TrayFlyout()
    {
        InitializeComponent();

        ToolTipService::SetToolTip(
            SettingsButton(), box_value(hstring{ Localization::Get(L"SettingsButtonToolTip") }));
        winrt::Microsoft::UI::Xaml::Automation::AutomationProperties::SetName(
            SettingsButton(), hstring{ Localization::Get(L"SettingsButtonAutomationName") });
    }

    void TrayFlyout::SetData(std::wstring sourceName, std::wstring sourceGlyph, std::vector<FlyoutDevice> devices)
    {
        m_sourceName = std::move(sourceName);
        m_sourceGlyph = std::move(sourceGlyph);
        m_devices = std::move(devices);
        RebuildSource();
        RebuildList();
    }

    void TrayFlyout::SetDeviceState(std::wstring const& id, bool enabled)
    {
        for (auto& row : m_rows)
        {
            if (row.id == id)
            {
                if (row.toggle.IsOn() != enabled)
                {
                    m_suppressEvents = true;
                    row.toggle.IsOn(enabled);
                    m_suppressEvents = false;
                }
                return;
            }
        }
    }

    void TrayFlyout::RebuildSource()
    {
        SourceName().Text(hstring{ m_sourceName });
        ToolTipService::SetToolTip(SourceName(), box_value(hstring{ m_sourceName }));
        SourceIcon().Glyph(hstring{ m_sourceGlyph });
    }

    void TrayFlyout::RebuildList()
    {
        DevicesList().Items().Clear();
        m_rows.clear();

        for (const auto& device : m_devices)
        {
            FontIcon icon;
            icon.Glyph(hstring{ device.glyph });
            icon.FontSize(16);
            icon.VerticalAlignment(VerticalAlignment::Center);
            icon.Margin({ 0, 0, 10, 0 });
            icon.Opacity(0.9);

            TextBlock name;
            name.Text(device.name);
            name.VerticalAlignment(VerticalAlignment::Center);
            name.TextTrimming(TextTrimming::CharacterEllipsis);

            ToggleSwitch toggle;
            toggle.OnContent(box_value(hstring{ L"" }));
            toggle.OffContent(box_value(hstring{ L"" }));
            toggle.MinWidth(0);
            toggle.VerticalAlignment(VerticalAlignment::Center);
            toggle.IsOn(device.enabled);

            const std::wstring id = device.id;
            toggle.Toggled([this, id](
                winrt::Windows::Foundation::IInspectable const& sender,
                winrt::Microsoft::UI::Xaml::RoutedEventArgs const&)
                {
                    if (m_suppressEvents)
                    {
                        return;
                    }
                    const bool on = sender.as<ToggleSwitch>().IsOn();
                    if (OnToggle)
                    {
                        OnToggle(id, on);
                    }
                });

            Grid grid;
            ColumnDefinition iconColumn;
            iconColumn.Width(GridLengthHelper::Auto());
            ColumnDefinition nameColumn;
            nameColumn.Width(GridLengthHelper::FromValueAndType(1, GridUnitType::Star));
            ColumnDefinition toggleColumn;
            toggleColumn.Width(GridLengthHelper::Auto());
            grid.ColumnDefinitions().Append(iconColumn);
            grid.ColumnDefinitions().Append(nameColumn);
            grid.ColumnDefinitions().Append(toggleColumn);
            grid.Children().Append(icon);
            grid.Children().Append(name);
            grid.Children().Append(toggle);
            Grid::SetColumn(icon, 0);
            Grid::SetColumn(name, 1);
            Grid::SetColumn(toggle, 2);

            ListViewItem item;
            item.HorizontalContentAlignment(HorizontalAlignment::Stretch);
            item.Padding({ 8, 6, 8, 6 });
            item.Content(grid);

            DevicesList().Items().Append(item);
            m_rows.push_back(RowControl{ id, toggle });
        }

        EmptyHint().Visibility(m_devices.empty() ? Visibility::Visible : Visibility::Collapsed);
        DevicesList().Visibility(m_devices.empty() ? Visibility::Collapsed : Visibility::Visible);
    }

    void TrayFlyout::OpenSettings_Click(
        winrt::Windows::Foundation::IInspectable const&,
        winrt::Microsoft::UI::Xaml::RoutedEventArgs const&)
    {
        if (OnOpenSettings)
        {
            OnOpenSettings();
        }
    }
}
