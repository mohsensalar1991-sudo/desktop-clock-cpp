# Desktop Clock Native 1.0.0 - release notes

Desktop Clock Native 1.0.0 is the first stable release: a native C++20 / Win32 desktop clock for
Windows 10 and 11, drawn with Direct2D and DirectWrite as a single portable executable with no
runtime or third-party dependencies.

## What is in the archive

- `DesktopClockNative.exe` - single portable executable, Windows x64, Release, static CRT (`/MT`),
  no third-party libraries.
- `User-Guide-FA.md` - full Persian user guide.
- `README.md` - project overview and build instructions.
- `RELEASE_NOTES.md` - these release notes.

## Highlights

- Clock widget with Direct2D/DirectWrite rendering, event-driven redraws, per-monitor DPI v2,
  always-on-top guard, click-through, lock position, auto-hide for chosen applications and
  global hotkeys.
- Persian (Jalali) and Gregorian dates, 12/24-hour time, seconds, colon blink, AM/PM designators,
  Persian or Latin digits, fonts, true weights 100-900, colours with alpha, outline/shadow text
  styles, rounded card, border, card shadow, fixed size or fit-to-text.
- Analog clock mode: Digital/Analog switch, Minimal, Classic and Luxury Direct2D faces, numerals
  none/4/12 in Persian or Latin, size 120-420 px, accent colour, optional 1 Hz second hand and
  dates below the face, stored in its own `analog.json`.
- Settings window under five top tabs (Clock, Appearance, Date, Window, System): live preview,
  real widget preview card, visual display map with click-select and a draggable clock marker,
  Settings search with Ctrl+F and English/Persian synonym matching, undo/redo (Ctrl+Z,
  Ctrl+Shift+Z, Ctrl+Y and footer buttons, 30 steps), per-page Reset page, appearance presets,
  colour picker with alpha and eight recent colours, font previews, and a Dark / Light / Follow
  Windows Settings theme with a light title bar and AA contrast.
- UI Automation: names, roles, bounds, focus, tree navigation and the Invoke, Toggle and
  RangeValue action patterns for buttons, checkboxes/switches and sliders.
- Window behaviour: single instance, portable mode (`portable.txt` or `--portable`), startup
  registration with verification, stable display identity by EDID (`monitors.json`), and full
  English and Persian UI with RTL layout, keyboard navigation and high contrast.
- Import and export of `settings.json`, validation and repair notes, daily file log with 7-day
  retention, and memory/soak measurement tooling under `tools/`.

## Verification status

- CI runs Linux core tests and a Windows Release x64 build with all six test executables
  (`core_tests`, `ui_tests`, `render_tests`, `widget_window_tests`, `phase4_platform_tests`,
  `settings_window_tests`), renders the Settings and analog screenshots, measures memory and
  Settings open time and runs a 2-minute long-run smoke test.
- Manual checks on Windows 11 hardware remain open: the full 8-hour soak, a real multi-monitor
  EDID/renumbering test and a normal acceptance pass of the Settings pages. The steps are in
  `docs/Manual-Checks-FA.md`.

## Known limits

- UI Automation exposes names, roles, bounds, focus state and the Invoke/Toggle/RangeValue action
  patterns for buttons, checkboxes and sliders; Selection, ExpandCollapse and Value patterns are
  not implemented.
- Settings controls are custom-drawn by the native UI framework and dialogs are modal overlays
  inside the Settings window.
- The tray and clock menus are native Win32 popup menus, localized but not RTL-mirrored.
- The tray tooltip is fixed `Desktop Clock Native`.
