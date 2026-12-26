# Project Status

Desktop Clock Native **1.0.0** is released as the official GitHub release `v1.0.0` with the archive
`DesktopClockNative-1.0.0-windows-x64.zip` attached. The source is on `main`; CI on `main` builds,
tests and packages every push.

## What the application includes

- **Widget and rendering:** Direct2D/DirectWrite layered per-pixel transparent window, rounded card,
  border, shadow/outline text, fixed or fit-to-text size, Persian and Gregorian dates, clock
  formats, digits, colours, fonts and true weights 100-900, analog clock mode (Minimal, Classic,
  Luxury faces) with 1 Hz discrete tick and no render loop.
- **Window behaviour:** always-on-top guard with back-off, position lock, click-through, dragging,
  auto-hide per application, per-monitor DPI v2, remembered display/position with stable EDID
  identity (`monitors.json`), global hotkeys, single instance, portable mode and startup
  registration with verification.
- **Settings window:** five top tabs (Clock, Appearance, Date, Window, System) covering all
  settings, live preview, real widget preview card, visual display map, search (Ctrl+F), undo/redo
  and page reset, Dark/Light/Follow Windows theme, presets, alpha colour picker with recent
  colours, English and Persian with RTL, keyboard navigation, high contrast and UI Automation
  action patterns (Invoke, Toggle, RangeValue).
- **Data:** `settings.json` (schemaVersion 2), `analog.json`, `settings.ui.json`, `monitors.json`,
  daily logs with 7-day retention (`desktopclocknative-YYYYMMDD.log`), export/import of settings.
- **Tools:** `tools/Measure-Process.ps1`, `tools/Test-LongRun.ps1`, screenshot and render tools.

## Verification

- CI on `main`: Linux core build and tests, Windows Release x64 build and tests (six test
  executables: `core_tests`, `ui_tests`, `render_tests`, `widget_window_tests`,
  `phase4_platform_tests`, `settings_window_tests`), Settings screenshots (59 images including
  the light theme set), memory/CPU measurement with the 3 MB after-close target, the 1.0.0 release
  archive and a 2-minute long-run smoke test.
- Manual checks still open on the Windows 11 target: full 8-hour soak, real multi-monitor
  EDID/renumbering test and a normal acceptance pass of the Settings pages; see
  [Manual-Checks-FA.md](Manual-Checks-FA.md).

## Docs

- [Persian user guide](User-Guide-FA.md)
- [Release notes 1.0.0](RELEASE_NOTES_1.0.0.md)
- [Manual checks (FA)](Manual-Checks-FA.md)
