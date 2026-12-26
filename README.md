# Desktop Clock Native

A native C++20 / Win32 desktop clock for Windows 11 and Windows 10 (2004 or later), drawn with
Direct2D and DirectWrite. It is a single portable executable with no runtime or third-party
dependencies, a small tray application and a full Settings window.

## Features

- Clock widget with a per-pixel transparent layered window: Persian (Jalali) and Gregorian dates,
  12/24-hour time, seconds, colon blink, AM/PM designators, Persian or Latin digits, fonts,
  weights 100-900, colours with alpha, outline/shadow text styles, rounded card, border, card
  shadow, fixed size or fit-to-text.
- Digital and analog clock modes; three Direct2D analog faces (Minimal, Classic, Luxury),
  numerals none/4/12, size, accent colour, optional 1 Hz second hand and dates below the face.
- Window behaviour: always on top with fullscreen guard, position lock, click-through, dragging,
  auto-hide for chosen applications, per-monitor DPI v2, remembered display and position with
  stable display identity by EDID (`monitors.json`), global hotkeys, single instance, portable mode
  and startup registration.
- Settings window with five top tabs (Clock, Appearance, Date, Window, System), live preview,
  real widget preview card, visual display map, search with Ctrl+F, undo/redo and page reset,
  appearance presets, colour picker with alpha and recent colours, English and Persian (RTL),
  keyboard navigation, high contrast and a Dark / Light / Follow Windows theme.
- UI Automation: names, roles, bounds, focus, tree navigation and the Invoke, Toggle and
  RangeValue action patterns for buttons, checkboxes/switches and sliders.
- Import and export of `settings.json`, JSON validation and repair notes, daily file log with
  7-day retention.

## Building

Requirements: CMake 3.20+ and a C++20 compiler. Windows builds use MSVC (x64, Release, static
CRT). No third-party dependencies.

Core and tests on Linux:

```sh
cmake -S . -B build -DDESKTOPCLOCK_BUILD_APP=OFF
cmake --build build
ctest --test-dir build --output-on-failure
```

Windows x64 Release:

```powershell
cmake -S . -B build -A x64
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
```

CMake uses the installed Visual Studio generator; add `-G "Visual Studio 17 2022"` if needed. The
executable is written to `build/bin/Release/DesktopClockNative.exe`. The CI workflow on `main`
builds and tests it, packages `DesktopClockNative-1.0.0-windows-x64.zip` and publishes the release
when a new version is tagged.

## Architecture

- `src/core` - portable C++20 core, no `windows.h`, builds and tests on Linux and Windows.
- `src/platform` - Win32 platform services.
- `src/render` - Direct2D / DirectWrite rendering.
- `src/ui` - custom lightweight UI framework and Settings model.
- `src/app` - application entry point, manifest and resources.

## Documentation

- [Persian user guide](docs/User-Guide-FA.md)
- [Project status](docs/PROJECT_STATUS.md)
- [Release notes 1.0.0](docs/RELEASE_NOTES_1.0.0.md)
- [Manual checks (FA)](docs/Manual-Checks-FA.md)
