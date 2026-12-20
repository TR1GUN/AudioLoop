#include "pch.h"
#include "TrayIcon.h"
#include "Localization.h"

namespace
{
    constexpr wchar_t kWindowClass[] = L"AudioLoopTrayWindow";
}

TrayIcon::TrayIcon(HICON icon, std::wstring tooltip, std::function<void()> onOpen, std::function<void()> onExit)
    : m_icon(icon), m_tooltip(std::move(tooltip)), m_onOpen(std::move(onOpen)), m_onExit(std::move(onExit))
{
    m_taskbarCreatedMessage = RegisterWindowMessageW(L"TaskbarCreated");

    HINSTANCE instance = GetModuleHandleW(nullptr);

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = &TrayIcon::WndProc;
    wc.hInstance = instance;
    wc.lpszClassName = kWindowClass;
    RegisterClassExW(&wc); // повторная регистрация вернёт ошибку — это не страшно

    // Скрытое обычное окно (не message-only), чтобы получать TaskbarCreated после перезапуска Explorer.
    m_hwnd = CreateWindowExW(0, kWindowClass, L"", WS_OVERLAPPED,
        0, 0, 0, 0, nullptr, nullptr, instance, this);

    addIcon();
}

TrayIcon::~TrayIcon()
{
    if (m_hwnd)
    {
        NOTIFYICONDATAW nid{};
        nid.cbSize = sizeof(nid);
        nid.hWnd = m_hwnd;
        nid.uID = kIconId;
        Shell_NotifyIconW(NIM_DELETE, &nid);

        SetWindowLongPtrW(m_hwnd, GWLP_USERDATA, 0);
        DestroyWindow(m_hwnd);
    }

    if (m_icon)
    {
        DestroyIcon(m_icon);
    }
}

bool TrayIcon::GetIconRect(RECT& rect) const
{
    if (!m_hwnd)
    {
        return false;
    }

    NOTIFYICONIDENTIFIER identifier{};
    identifier.cbSize = sizeof(identifier);
    identifier.hWnd = m_hwnd;
    identifier.uID = kIconId;

    rect = {};
    return SUCCEEDED(Shell_NotifyIconGetRect(&identifier, &rect));
}

void TrayIcon::addIcon()
{
    if (!m_hwnd || !m_icon)
    {
        return;
    }

    NOTIFYICONDATAW nid{};
    nid.cbSize = sizeof(nid);
    nid.hWnd = m_hwnd;
    nid.uID = kIconId;
    nid.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP | NIF_SHOWTIP;
    nid.uCallbackMessage = kCallbackMessage;
    nid.hIcon = m_icon;
    wcsncpy_s(nid.szTip, m_tooltip.c_str(), _TRUNCATE);

    Shell_NotifyIconW(NIM_ADD, &nid);

    nid.uVersion = NOTIFYICON_VERSION_4;
    Shell_NotifyIconW(NIM_SETVERSION, &nid);
}

LRESULT CALLBACK TrayIcon::WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
    if (msg == WM_NCCREATE)
    {
        auto create = reinterpret_cast<CREATESTRUCTW*>(lParam);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(create->lpCreateParams));
    }

    auto self = reinterpret_cast<TrayIcon*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (self)
    {
        return self->handle(hwnd, msg, wParam, lParam);
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

LRESULT TrayIcon::handle(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
    if (msg == m_taskbarCreatedMessage && m_taskbarCreatedMessage != 0)
    {
        addIcon(); // Explorer перезапустился — восстанавливаем иконку
        return 0;
    }

    if (msg == kCallbackMessage)
    {
        switch (LOWORD(lParam))
        {
        case NIN_SELECT:
        case NIN_KEYSELECT:
            if (m_onOpen)
            {
                m_onOpen();
            }
            return 0;

        case WM_CONTEXTMENU:
            showMenu(static_cast<int>(static_cast<short>(LOWORD(wParam))),
                static_cast<int>(static_cast<short>(HIWORD(wParam))));
            return 0;
        }
        return 0;
    }

    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

void TrayIcon::showMenu(int x, int y)
{
    HMENU menu = CreatePopupMenu();
    const std::wstring openLabel = Localization::Get(L"TrayMenuOpen");
    const std::wstring exitLabel = Localization::Get(L"TrayMenuExit");
    AppendMenuW(menu, MF_STRING, kCmdOpen, openLabel.c_str());
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, kCmdExit, exitLabel.c_str());

    SetForegroundWindow(m_hwnd);
    const UINT command = static_cast<UINT>(TrackPopupMenuEx(
        menu, TPM_RETURNCMD | TPM_NONOTIFY | TPM_RIGHTBUTTON, x, y, m_hwnd, nullptr));
    PostMessageW(m_hwnd, WM_NULL, 0, 0);
    DestroyMenu(menu);

    if (command == kCmdOpen && m_onOpen)
    {
        m_onOpen();
    }
    else if (command == kCmdExit && m_onExit)
    {
        m_onExit();
    }
}
