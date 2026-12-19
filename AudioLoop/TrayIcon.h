#pragma once

#include <windows.h>
#include <shellapi.h>
#include <functional>
#include <string>

// Иконка в области уведомлений. Скрытое окно создаётся в UI-потоке и использует его цикл сообщений.
class TrayIcon
{
public:
    TrayIcon(HICON icon, std::wstring tooltip, std::function<void()> onOpen, std::function<void()> onExit);
    ~TrayIcon();

    TrayIcon(const TrayIcon&) = delete;
    TrayIcon& operator=(const TrayIcon&) = delete;

    // Прямоугольник иконки на экране (для позиционирования всплывающего окна).
    bool GetIconRect(RECT& rect) const;

private:
    static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
    LRESULT handle(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
    void addIcon();
    void showMenu(int x, int y);

    static constexpr UINT kCallbackMessage = WM_APP + 1;
    static constexpr UINT kIconId = 1;
    static constexpr UINT kCmdOpen = 1001;
    static constexpr UINT kCmdExit = 1002;

    HWND m_hwnd = nullptr;
    HICON m_icon = nullptr;
    std::wstring m_tooltip;
    std::function<void()> m_onOpen;
    std::function<void()> m_onExit;
    UINT m_taskbarCreatedMessage = 0;
};
