# AudioLoop — Windows Audio Duplicator for Multiple Output Devices

[Русский](README.md) | **English**

**AudioLoop** is an open-source Windows 10/11 utility that duplicates system audio from a selected playback device to several output devices at once — headphones, speakers, a monitor, an internal sound card, or a USB DAC. Audio is captured through **WASAPI loopback** in shared mode, so no virtual audio cables or custom drivers are required.

The project is written in **C++20 / C++/WinRT** and uses a **WinUI 3 (Windows App SDK 2.7.2)** interface. It ships as a packaged MSIX application and stays available in the system tray while running.

> **Keywords:** Windows audio duplicator, play audio on multiple devices at once, duplicate system sound Windows, WASAPI loopback, WinUI 3, C++/WinRT, Windows 10, Windows 11, no virtual audio cable, multi-output audio.

![AudioLoop main window: duplicate Windows audio to multiple output devices](docs/screenshots/main-window.png)

*Main window: source selection, active output devices, per-device volume, and the duplication toggle.*

## Table of Contents

- [Features](#features)
- [Screenshots](#screenshots)
- [How It Works](#how-it-works)
- [Architecture and Implementation Details](#architecture-and-implementation-details)
- [Memory Optimizations](#memory-optimizations)
- [Icons and Visual Style](#icons-and-visual-style)
- [Build and Run](#build-and-run)
- [FAQ](#faq)
- [Limitations](#limitations)
- [License](#license)

## Features

- **System audio duplication** from one selected playback endpoint to multiple active output devices at the same time.
- **Source selection** across all active Windows render endpoints, with a manual device refresh button.
- **Independent per-device controls**: on/off toggle and a 0–100% volume slider.
- **Automatic volume following**: until a target volume is changed manually, it follows the source volume.
- **Signal level meter** and a status bar (connecting state, target count, capture errors).
- **Compact tray flyout**: source summary, quick target toggles, and a gear button that opens the main window.
- **Background operation**: closing the main window releases its resources while the app stays in the tray; routing state lives in a separate session and keeps working.
- **Tray icon recovery** after Windows Explorer restarts (`TaskbarCreated`).
- **Localization**: Russian and English; the language follows Windows settings and can be forced with the `AUDIOLOOP_LANG` environment variable (`ru-RU` / `en-US`).
- **Native WinUI 3 dark/light UI** with Mica backdrop support where available.

## Screenshots

### Compact tray flyout

![AudioLoop tray flyout with output device switches](docs/screenshots/tray-flyout.png)

*Tray flyout: the primary source device, other playback devices, and quick toggles.*

### Application and tray icons

![AudioLoop app icon and monochrome tray icon](docs/screenshots/app-icon-and-tray.png)

*The blue app tile and the white monochrome tray glyph share one primitive: a circular arrow loop around a speaker.*

![AudioLoop icon at 16–64 px](docs/screenshots/app-icon-small-enlarged.png)

*Small-size readability check (16, 24, 32, 48, and 64 px).*

## How It Works

1. **Source capture.** `AudioRouter` opens a WASAPI loopback client on the selected playback endpoint in shared mode (`AUDCLNT_STREAMFLAGS_LOOPBACK`) with a 200 ms capture buffer. It receives the final mix that Windows renders to that endpoint.
2. **Distribution to targets.** Captured PCM packets (float32 or 16-bit) are written to every `RenderSink` — a separate WASAPI render client for each checked output device. Each sink enables automatic format and sample-rate conversion (`AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM | AUDCLNT_STREAMFLAGS_SRC_DEFAULT_QUALITY`), so devices with different formats can play together.
3. **Latency and stability.** Each `RenderSink` pre-fills 30 ms of silence and caps its queued audio at 80 ms; if a device falls behind, excess frames are dropped instead of accumulating delay. The capture thread runs with the MMCSS “Pro Audio” priority class.
4. **Change monitoring.** The `AudioRouter` thread checks for source changes every second and recreates unavailable sinks every two seconds; on capture failure it reopens the loopback client. The source endpoint is excluded from the target list because it already plays the audio itself.
5. **Volume.** Each target stores a 0…1 value and a manual-adjustment flag. When the flag is not set, the target volume follows the source volume; moving the slider switches that target to manual mode and applies the value immediately through `IAudioEndpointVolume`.
6. **UI updates.** `MainWindow` and `TrayFlyout` are views over a shared `AudioSession`. They do not own the audio engine and can open or close independently.

## Architecture and Implementation Details

```
AudioLoop/
├─ App.xaml(.h/.cpp)          # app lifetime, tray, flyout, window ownership
├─ MainWindow.xaml(.h/.cpp)   # main window view
├─ TrayFlyout.xaml(.h/.cpp)   # compact tray panel
├─ TrayIcon.cpp/.h            # Win32 Shell_NotifyIcon and message window
├─ AudioSession.cpp/.h        # routing state and commands
├─ AudioRouter.cpp/.h         # WASAPI loopback capture and fan-out
├─ RenderSink.cpp/.h          # playback to one output device
├─ AudioEndpoints.cpp/.h      # device enumeration, volume, glyphs
├─ Assets/                    # icons, tile logos, splash assets
├─ Package.appxmanifest       # MSIX package manifest
└─ AudioLoop.vcxproj          # C++/WinRT + WinUI 3 project
```

| Component | Responsibilities and details |
|---|---|
| **`AudioSession`** | Independent of WinUI windows. Stores device info, the active source, selected targets, volumes, and manual-volume flags; owns `std::unique_ptr<AudioRouter>`. Survives `MainWindow` closure. |
| **`AudioRouter`** | A `std::thread` with `CoInitializeEx(COINIT_MULTITHREADED)` and `AvSetMmThreadCharacteristicsW(L"Pro Audio")`. Uses `IAudioClient`/`IAudioCaptureClient` for loopback, `std::map<std::wstring, std::unique_ptr<RenderSink>>` for targets, and atomics `m_running`, `m_dirty`, `m_peak`, `m_activeSinks`. |
| **`RenderSink`** | `IAudioClient` + `IAudioRenderClient` in shared mode. `AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM` and `SRC_DEFAULT_QUALITY`, 30 ms prefill, 80 ms queue cap, and `AUDCLNT_E_DEVICE_INVALIDATED` handling through the `m_ok` flag. |
| **`AudioEndpoints`** | Enumerates `eRender` + `DEVICE_STATE_ACTIVE`, reads `PKEY_Device_FriendlyName` and `PKEY_AudioEndpoint_FormFactor`, controls volume through `IAudioEndpointVolume`, switches the default endpoint (including an `IPolicyConfig` call for all roles), and maps endpoint form factors to Segoe Fluent Icons glyphs. |
| **`App`** | Owns `TrayIcon`, `AudioSession`, the flyout window, and a hidden WinUI keep-alive window. Lazily creates `MainWindow`; when it closes, releases the reference and trims the process working set. |
| **`MainWindow`** | Device list, source picker, duplication switch, `ProgressBar` level meter, and status. Its 200 ms `DispatcherTimer` runs only while duplication is active; UI updates are gated by window visibility and status text is cached. |
| **`TrayIcon`** | Hidden `AudioLoopTrayWindow`, `Shell_NotifyIconW` (`NIM_ADD`, `NIM_SETVERSION` v4), context menu “Open / Exit” (Russian UI: «Открыть / Выход»), `WM_APP + 1` callback, and `TaskbarCreated` icon restoration. Loads `Assets\tray.ico`. |
| **`TrayFlyout`** | `UserControl` for the compact window: source header, settings button, and target list with `ToggleSwitch` controls. Events are forwarded to `App`, which updates state through `AudioSession`. |
| **Packaging** | Single-project MSIX (`Package.appxmanifest`), `runFullTrust`, minimum Windows 10 1809 (`10.0.17763.0`), x64 target. |

### Why closing the window does not stop the app

WinUI 3 terminates the message loop when the last `Microsoft.UI.Xaml.Window` closes. `App` therefore keeps an invisible keep-alive window so that `MainWindow` and the flyout window can be destroyed without exiting the process. When the main window is closed:

1. `Closed` fires and the UI timer stops;
2. `App` asynchronously (through `DispatcherQueue`) releases `MainWindow`, avoiding destruction from inside its own event handler;
3. `SetProcessWorkingSetSize` returns working-set pages to the OS;
4. `AudioSession` and `AudioRouter` keep running, and opening settings from the tray again creates a new window and restores state from the session.

## Memory Optimizations

The app deliberately separates the heavy WinUI presentation from audio state:

- **lazy `MainWindow` creation** — startup creates only the tray and audio session;
- **tray flyout decoupled from the main window** and recreated after its hide animation;
- **`MainWindow` destruction on close** instead of simply calling `Hide()`;
- **200 ms timer only while duplication is running**, UI updates only for a visible window, cached status text;
- **working-set trim** after releasing the main window.

Approximate Debug-build measurements on the test machine: tray-only mode is about 80 MB Working Set and 74 MB Private; with the main window open it is about 104 MB WS and 86 MB Private; after closing the window, Working Set drops to about 15 MB while Private remains around 85 MB because the WinUI runtime, keep-alive window, and heap caches stay loaded. Actual numbers depend on Windows, GPU drivers, and the audio devices present.

## Icons and Visual Style

- `Assets/app.ico` — blue rounded tile with a white “circular arrow + speaker” primitive; 16–256 px frames.
- `Assets/tray.ico` — white monochrome glyph on a transparent background for the tray and taskbar; 16–256 px frames.
- MSIX tile logos (`Square150x150Logo`, `Square44x44Logo`, `StoreLogo`, `LockScreenLogo`, 24 px unplated variant), `Wide310x150Logo`, and `SplashScreen` share the same artwork and blue gradient `#28D0D6 → #1898E0 → #0858A8`.
- The interface uses vector glyphs from the system **Segoe Fluent Icons** font (refresh, speaker, gear, device types).

## Build and Run

### Requirements

- Windows 10 version 1809 (build 17763) or later, x64 (Windows 11 recommended).
- Visual Studio with the “Desktop development with C++” workload, Windows SDK 10.0.28000, and Windows App SDK / MSIX tooling.
- NuGet packages from `packages.config`, including **Microsoft.WindowsAppSDK 2.7.2**, **Microsoft.Windows.CppWinRT 3.1.261203.4**, and **Microsoft.Windows.SDK.BuildTools.MSIX**.
- Windows Developer Mode enabled if you register the unsigned dev package with `Add-AppxPackage -Register`.

### Build

Open `AudioLoop.slnx` in Visual Studio, select **Debug | x64**, and build/deploy (F5). Alternatively, build from a Developer Command Prompt:

```powershell
msbuild AudioLoop.slnx /p:Configuration=Debug /p:Platform=x64
```

### Run

AudioLoop is a packaged WinUI 3/MSIX application. Launch it from the Start menu after deploying from Visual Studio, or register the package layout:

```powershell
Add-AppxPackage -Register "x64\Debug\AudioLoop\AppX\AppxManifest.xml"
explorer.exe "shell:AppsFolder\65bf8b93-f831-4a79-b54d-2f2fa100cdce_8t6814shwc11r!App"
```

> Launching `AudioLoop.exe` directly outside a registered package is not supported: WinUI 3 requires package identity and packaged resources.

## FAQ

### How do I play the same audio through headphones and speakers at once on Windows?

Start AudioLoop, choose the source device in the top card, check the desired devices in the output list, and turn on the duplication switch (Russian UI: «Устройства вывода» and «Дублирование»). The source keeps playing normally while a copy is routed to every checked output.

### Do I need virtual audio cables such as VB-Cable or VoiceMeeter?

No. AudioLoop uses the built-in Windows WASAPI loopback mechanism and renders the captured stream directly to the selected output devices.

### Does it capture audio from one specific application?

No. It captures the system mix of the selected playback endpoint. To separate applications, use different output endpoints or the Windows volume mixer.

### Why does the app stay in the tray after closing the main window?

It is a background utility: closing the window only stops its UI. Duplication and tray controls keep working. To exit completely, use the tray icon context menu → “Exit”.

### Why does memory not drop to zero after closing the window?

The window and its XAML tree are freed, but the loaded WinUI runtime, the hidden keep-alive window, and allocator caches remain in the process while the app lives in the tray. The working set is trimmed on close.

### Does AudioLoop need an internet connection?

No. It works entirely offline through the Windows Core Audio API.

### Which Windows versions are supported?

Windows 10 version 1809 (build 17763) and later, plus Windows 11. The UI supports Russian and English, follows Windows language settings, and can be forced with the `AUDIOLOOP_LANG` environment variable.

## Limitations

- Captures the system mix of one selected playback endpoint, not individual processes.
- Only active playback devices are listed; disconnected targets are automatically removed from the selection.
- No equalizer, audio effects, per-target delay, or global hotkeys.
- Distributed as a dev/MSIX layout for Windows x64; UI localization covers Russian and English.

## License

This project is distributed under the **GNU Affero General Public License v3.0 (AGPL-3.0)**. See [`LICENSE.txt`](LICENSE.txt) for the full text.
