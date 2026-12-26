#include "desktop_clock/core/localization/strings.hpp"

#include <algorithm>
#include <unordered_map>

namespace desktop_clock::core::localization {
namespace {

using Table = std::unordered_map<std::string_view, std::string_view>;

const Table& english_table() {
  static const Table table = {
      {"app.name", "Desktop Clock"},
      {"settings.title", "Desktop Clock Native settings"},
      {"settings.openFailed", "The settings window could not be opened.\n\n{0}"},
      {"language.english", "English"},
      {"language.persian", "فارسی"},

      {"page.general.title", "General"},
      {"page.general.description",
       "How the clock behaves day to day. Always-On-Top, position lock and click-through are also on "
       "the tray menu and the clock's right-click menu."},
      {"page.appearance.title", "Appearance"},
      {"page.appearance.description",
       "Background, typography and layout. Every change appears on the clock immediately; Cancel "
       "puts the previous look back."},
      {"page.datetime.title", "Date & Time"},
      {"page.datetime.description",
       "Both dates come from the Windows clock. Persian dates use the Solar Hijri (Jalali) calendar. "
       "Today is {0}."},
      {"page.displays.title", "Displays"},
      {"page.displays.description",
       "Which display the clock lives on, and where. The remembered display and position survive "
       "restarts, resolution changes and unplugging the screen."},
      {"page.behaviour.title", "Behaviour"},
      {"page.behaviour.description",
       "Hiding the clock while a chosen application is in front is handy for fullscreen video: the "
       "clock returns as soon as you switch back."},
      {"page.shortcuts.title", "Shortcuts"},
      {"page.shortcuts.description",
       "Global shortcuts work even while another application has focus. A combination Windows or "
       "another program already owns is reported rather than silently ignored."},
      {"page.startup.title", "Startup"},
      {"page.startup.description",
       "Start the clock automatically when you sign in. No administrator rights are needed: "
       "registration uses the per-user Windows startup key, which Task Manager's Startup tab also "
       "lists."},
      {"page.about.title", "Desktop Clock"},
      {"page.about.description",
       "A minimal, native clock for Windows 11, made to sit on a second monitor while video plays "
       "fullscreen."},
      {"page.error.description", "This page could not be built. The details are in the log file."},
      {"native.displays.identityNote",
       "If Windows renumbers a display (for example after a reboot or a cable change), the clock "
       "finds it again by its hardware identity. This edition keeps the display names and "
       "identities in monitors.json in its own data folder."},

      {"nav.group.clock", "Clock"},
      {"nav.group.window", "Window"},
      {"nav.group.system", "System"},

      {"nav.clock", "Clock"},
      {"nav.appearance", "Appearance"},
      {"nav.date", "Date"},
      {"nav.window", "Window"},
      {"nav.system", "System"},
      {"window.tab.displays", "Displays"},
      {"window.tab.behaviour", "Behaviour"},
      {"system.tab.startup", "Startup"},
      {"system.tab.shortcuts", "Shortcuts"},
      {"system.tab.backup", "Backup"},
      {"system.tab.language", "Language"},
      {"system.tab.about", "About"},
      {"preview.title", "Live preview"},
      {"preview.empty", "Nothing to show"},
      {"search.label", "Search settings"},
      {"search.placeholder", "Search (Ctrl+F)"},
      {"search.empty", "No settings match \"{0}\""},
      {"search.resultName", "{0} — {1}"},

      {"section.interface", "Interface"},
      {"section.clock", "Clock"},
      {"section.window", "Window"},
      {"section.position", "Position"},
      {"section.preset", "Preset"},
      {"section.background", "Background"},
      {"section.clockText", "Clock text"},
      {"section.persianText", "Persian date text"},
      {"section.gregorianText", "Gregorian date text"},
      {"section.layout", "Layout"},
      {"section.shadows", "Shadows"},
      {"section.time", "Time"},
      {"section.today", "Today"},
      {"section.persianDate", "Persian (Solar Hijri) date"},
      {"section.gregorianDate", "Gregorian date"},
      {"section.order", "Order"},
      {"section.monitor", "Monitor"},
      {"section.detectedDisplays", "Detected displays"},
      {"section.firstPlacement", "First placement"},
      {"section.actions", "Actions"},
      {"section.autoHide", "Automatic hiding"},
      {"section.globalShortcuts", "Global shortcuts"},
      {"section.windowsStartup", "Windows startup"},
      {"section.modeAndFiles", "Mode and files"},
      {"section.backupAndTransfer", "Backup and transfer"},
      {"section.version", "Version"},
      {"section.cost", "What it costs"},
      {"section.calendarAccuracy", "Calendar accuracy"},
      {"section.diagnostics", "Diagnostics"},
      {"section.error", "Error"},

      {"appearance.text", "Text"},
      {"appearance.text.section", "Section"},
      {"appearance.text.clock", "Clock"},
      {"appearance.text.persian", "Persian date"},
      {"appearance.text.gregorian", "Gregorian date"},
      {"appearance.advanced", "Layout and shadows (Advanced)"},
      {"appearance.preview.title", "Widget preview"},

      {"general.interfaceLanguage", "Interface language"},
      {"general.interfaceLanguage.hint",
       "The settings window, the tray menu and the clock's menu. The clock's digits and dates have "
       "their own settings on the Date & Time page."},
      {"section.settingsTheme", "Settings theme"},
      {"general.theme", "Theme"},
      {"general.theme.hint",
       "Applies to the settings window only. Follow Windows switches with the Windows app theme."},
      {"theme.dark", "Dark"},
      {"theme.light", "Light"},
      {"theme.system", "Follow Windows"},
      {"general.showClock", "Show the time"},
      {"clock.type", "Clock type"},
      {"clock.display", "Display"},
      {"clock.display.digital", "Digital"},
      {"clock.display.analog", "Analog"},
      {"clock.analog.title", "Analog face"},
      {"clock.analog.face", "Design"},
      {"clock.analog.face.minimal", "Minimal"},
      {"clock.analog.face.classic", "Classic"},
      {"clock.analog.face.luxury", "Luxury"},
      {"clock.analog.numbers", "Numerals"},
      {"clock.analog.numbers.none", "None"},
      {"clock.analog.numbers.four", "Four numbers"},
      {"clock.analog.numbers.twelve", "Twelve numbers"},
      {"clock.analog.size", "Size"},
      {"clock.analog.sizeOption", "{0} px"},
      {"clock.analog.secondHand", "Second hand"},
      {"clock.analog.secondHand.off", "Off"},
      {"clock.analog.secondHand.on", "On"},
      {"clock.analog.accent", "Accent colour"},
      {"clock.digits", "Digits"},
      {"accent.blue", "Blue"},
      {"accent.teal", "Teal"},
      {"accent.green", "Green"},
      {"accent.gold", "Gold"},
      {"accent.red", "Red"},
      {"accent.purple", "Purple"},
      {"general.alwaysOnTop", "Always on top"},
      {"general.alwaysOnTop.hint",
       "Keeps the clock above normal windows. A player rendering in exclusive fullscreen can still "
       "cover it."},
      {"general.raiseOverFullscreen", "Keep the clock above fullscreen video"},
      {"general.raiseOverFullscreen.hint",
       "Re-asserts the topmost position when another topmost window covers the clock, without "
       "taking focus. This is what keeps the clock visible over borderless-fullscreen video."},
      {"general.clickThrough", "Click-through"},
      {"general.clickThrough.hint",
       "The mouse passes through the clock to whatever is behind it. Use the tray icon or the "
       "shortcut to turn this off again."},
      {"general.lockPosition", "Lock position"},
      {"general.lockPosition.hint", "Prevents accidental dragging."},
      {"general.position.remembered",
       "Remembered at X = {0}, Y = {1} on {2}. Drag the clock to move it; the position is saved "
       "automatically."},
      {"general.position.automatic", "automatic"},
      {"general.position.lastDisplay", "the last display used"},
      {"general.showClockNow", "Show the clock now"},

      {"appearance.preset", "Apply a preset"},
      {"appearance.preset.hint",
       "Minimal has no card at all, Classic is a translucent card, Cinema is a large card-less clock "
       "for video."},
      {"appearance.preset.default", "Default settings"},
      {"appearance.preset.save", "Save as preset…"},
      {"appearance.preset.rename", "Rename…"},
      {"appearance.preset.delete", "Remove"},
      {"preset.customName", "Custom {0}"},
      {"background.mode", "Mode"},
      {"background.mode.hint", "Transparent paints nothing; the desktop shows through."},
      {"background.colour", "Colour"},
      {"background.opacity", "Opacity"},
      {"background.opacity.hint", "0 is fully transparent, 100 fully solid."},
      {"background.windowOpacity", "Window opacity"},
      {"background.windowOpacity.hint",
       "Never goes below 20% so the clock cannot vanish by accident."},
      {"background.fixedSize", "Fixed background size"},
      {"background.fixedSize.hint",
       "Sizes the card from the widest text the settings can produce, so it no longer changes size "
       "when the digits do. Off, the card follows the text of the moment."},
      {"typography.clockFont", "Clock font"},
      {"typography.clockSize", "Clock size"},
      {"typography.clockWeight", "Clock weight"},
      {"typography.clockColour", "Clock colour"},
      {"typography.clockAlignment", "Clock alignment"},
      {"typography.clockAlignment.hint",
       "Where the time sits inside the card. The card keeps its fixed width, so the digits stay "
       "put."},
      {"typography.persianFont", "Persian date font"},
      {"typography.persianSize", "Persian date size"},
      {"typography.persianWeight", "Persian date weight"},
      {"typography.persianColour", "Persian date colour"},
      {"typography.gregorianFont", "Gregorian date font"},
      {"typography.gregorianSize", "Gregorian date size"},
      {"typography.gregorianWeight", "Gregorian date weight"},
      {"typography.gregorianColour", "Gregorian date colour"},
      {"layout.padding", "Padding"},
      {"layout.padding.hint", "Space between the text and the card edge."},
      {"layout.lineSpacing", "Line spacing"},
      {"layout.lineSpacing.hint", "Vertical gap between the time and the dates."},
      {"layout.cornerRadius", "Corner radius"},
      {"layout.cornerRadius.hint", "0 gives a square card."},
      {"layout.showBorder", "Show border"},
      {"layout.borderColour", "Border colour"},
      {"layout.textStyle", "Text style"},
      {"layout.textStyle.hint", "Outline is the most legible over bright video."},
      {"shadows.paragraph",
       "The text shadow sits behind the letters and is drawn when the text style is Soft shadow. "
       "The card shadow sits behind the card itself; anything above 0 grows the window a little so "
       "the shadow has room outside it."},
      {"shadows.textOpacity", "Text shadow opacity"},
      {"shadows.textOpacity.hint", "Strength of the shadow behind the text."},
      {"shadows.card", "Card shadow"},
      {"shadows.card.hint", "Strength of the soft shadow behind the card. 0 leaves the card flat."},

      {"datetime.format", "Format"},
      {"datetime.format.hour24", "24-hour — 17:05"},
      {"datetime.format.hour12", "12-hour — 5:05 PM"},
      {"datetime.showSeconds", "Show seconds"},
      {"datetime.showSeconds.hint",
       "With seconds hidden the clock redraws once a minute instead of once a second."},
      {"datetime.colonBlink", "Blink the separators"},
      {"datetime.colonBlink.hint",
       "Blinks on the second, which forces a redraw every second even without seconds shown."},
      {"datetime.designator", "AM / PM marker"},
      {"datetime.designator.hint", "Only used in 12-hour mode."},
      {"datetime.clockDigits", "Clock digits"},
      {"persian.show", "Show the Persian date"},
      {"persian.format", "Format"},
      {"persian.language", "Language"},
      {"persian.language.hint",
       "The weekday and month names are always Persian; this chooses which digits the date uses."},
      {"gregorian.show", "Show the Gregorian date"},
      {"gregorian.format", "Format"},
      {"gregorian.language", "Language"},
      {"gregorian.language.hint",
       "The weekday and month names are always English; this chooses which digits the date uses."},
      {"datetime.order", "Line order"},

      {"displays.placeOn", "Place the clock on"},
      {"displays.placeOn.hint",
       "Automatic keeps the clock on whichever display you drag it to, even across restarts."},
      {"displays.choice.automatic", "Remember position (recommended)"},
      {"displays.choice.primary", "Primary display"},
      {"displays.monitor.primary", "Primary — "},
      {"displays.usedNow", "(used now)"},
      {"displays.detected", "{0}. {1} — {2}×{3} at {4}% scale"},
      {"displays.workArea", "{0},{1} → {2},{3}"},
      {"displays.workAreaLabel", "Work area:"},
      {"displays.firstPlacement.paragraph",
       "Used for a display the clock has not been positioned on yet. The clock appears near the "
       "upper-right corner of that display."},
      {"displays.marginRight", "Margin from the right edge"},
      {"displays.marginTop", "Margin from the top edge"},
      {"displays.keepOnScreen", "Keep the clock fully on screen"},
      {"displays.keepOnScreen.hint",
       "Stops the clock ending up outside the screen after a resolution change."},
      {"displays.moveDefault", "Move to the default corner"},
      {"displays.forgetSaved", "Forget the saved display"},
      {"displays.map.title", "Display map"},
      {"displays.map.hint",
       "Click a display to use it, or drag the clock marker to move the clock."},
      {"displays.map.none", "No displays detected."},
      {"displays.map.primary", "Primary"},
      {"displays.map.used", "Used now"},
      {"displays.map.marker", "Clock position"},

      {"behaviour.autoHide", "Hide the clock while these applications are in front"},
      {"behaviour.hiddenFor", "Hidden for these applications"},
      {"behaviour.hiddenFor.hint", "Process name without .exe: vlc, mpv, chrome, PotPlayerMini64."},
      {"behaviour.add", "Add"},
      {"behaviour.remove", "Remove"},
      {"behaviour.wait", "Wait before showing again"},
      {"behaviour.wait.hint",
       "Gives a fullscreen player time to settle after you switch away."},
      {"behaviour.running", "Running applications: {0}…"},

      {"shortcuts.showHide", "Show or hide the clock"},
      {"shortcuts.toggleClickThrough", "Turn click-through on or off"},
      {"shortcuts.openSettings", "Open settings"},
      {"shortcuts.hint",
       "Click a shortcut box and press the combination you want. Escape or Delete clears it."},
      {"shortcuts.warning.modifier",
       "That shortcut needs Ctrl, Alt, Shift or Win together with a key."},
      {"shortcuts.warning.key", "That key cannot be used in a shortcut; choose another key."},
      {"shortcuts.warning.own", "Another Desktop Clock shortcut already uses that combination."},
      {"shortcuts.warning.taken",
       "Windows or another application already uses that combination."},

      {"startup.runAtLogin", "Start Desktop Clock when I sign in"},
      {"startup.runAtLogin.hint", "Registers \"{0}\" for this Windows account only."},
      {"startup.registered",
       "Windows currently has Desktop Clock registered to start automatically."},
      {"startup.notRegistered", "Windows does not currently start Desktop Clock automatically."},
      {"startup.registrationFailed", "The Windows startup setting could not be changed. {0}"},
      {"startup.portable",
       "Startup registration is disabled in portable mode. Put a shortcut to DesktopClockNative.exe in "
       "your Startup folder instead."},
      {"startup.delay", "Delay after sign-in"},
      {"startup.delay.hint", "Lets Explorer finish loading so the clock appears without a flash."},
      {"startup.mode.portable",
       "Portable mode is active. Settings, log and presets are kept in {0}."},
      {"startup.mode.standard",
       "Standard mode. Settings, log and presets are kept in {0}. To switch to portable mode, "
       "create an empty file named portable.txt next to the executable."},
      {"startup.openFolder", "Open settings folder"},
      {"startup.transfer.paragraph",
       "Export writes a readable JSON file with every setting. Import reads one back, after "
       "checking it."},
      {"startup.export", "Export settings…"},
      {"startup.import", "Import settings…"},

      {"about.version", "Version {0}"},
      {"about.mode.portable", "Portable mode. "},
      {"about.mode.standard", "Standard mode. "},
      {"about.settingsAt", "Settings and log: {0}"},
      {"about.cost",
       "The clock renders into a single ARGB bitmap and repaints only when the drawn text actually "
       "changes: once a minute with seconds hidden, once a second with seconds shown, and not at "
       "all while the clock is hidden. There are no background threads, no network access and no "
       "telemetry."},
      {"about.calendar",
       "Persian dates use the Solar Hijri leap-year rule with its irregular 33-year cycles (the "
       "Borkowski / Jalaali algorithm). The supported range is 1799 to 2254, and the automated "
       "tests check it against reference dates on every build. It agrees with the browser's "
       "Persian calendar on every day of that range except two 22nd-23rd century years (see Known "
       "limitations, §4a)."},
      {"about.openLog", "Open log folder"},
      {"about.restore", "Restore all defaults"},
      {"about.restore.confirm",
       "Reset every setting to its default? Your saved appearance presets are kept."},
      {"about.restore.title", "Restore defaults"},

      {"footer.status", "Changes are previewed on the clock as you make them."},
      {"footer.previewing", "Previewing unsaved changes — Apply or OK to keep them."},
      {"footer.saved", "Saved at {0}."},
      {"footer.saveFailed", "Could not save the settings. The changes are in memory only."},
      {"footer.exported", "Exported to {0}"},
      {"footer.cancel", "Cancel"},
      {"footer.apply", "Apply"},
      {"footer.ok", "OK"},
      {"footer.undo", "Undo"},
      {"footer.redo", "Redo"},
      {"page.reset", "Reset page"},

      {"build.failed.title", "Desktop Clock settings"},
      {"build.failed.text",
       "The settings could not be laid out. The details are in the log file.\n\n{0}"},
      {"build.failed.close", "Close"},
      {"startup.failed.text",
       "Desktop Clock could not start.\n\n{0}\n\nDetails were written to:\n{1}"},

      {"dialog.color.title", "Colour"},
      {"dialog.color.saturation", "Saturation and brightness"},
      {"dialog.color.hue", "Hue"},
      {"dialog.color.alpha", "Alpha"},
      {"dialog.color.hex", "Hex (#AARRGGBB)"},
      {"dialog.color.invalid", "Enter a colour such as #FF4C9AFF."},
      {"dialog.color.recent", "Recent colours"},
      {"dialog.color.current", "Current"},
      {"dialog.color.new", "New"},
      {"dialog.export.title", "Export settings"},
      {"dialog.export.fileName", "desktopclock-settings.json"},
      {"dialog.export.filter", "JSON settings (*.json)|*.json|All files (*.*)|*.*"},
      {"dialog.export.failed.title", "Export failed"},
      {"dialog.export.failed", "The file could not be written.\n\n{0}"},
      {"dialog.import.title", "Import settings"},
      {"dialog.import.filter", "JSON settings (*.json)|*.json|All files (*.*)|*.*"},
      {"dialog.import.failed.title", "Import failed"},
      {"dialog.import.invalid", "That file is not a valid settings file.\n\n{0}"},
      {"dialog.import.done", "Settings imported."},
      {"dialog.import.repairs", "Settings imported with repairs:\n\n{0}"},
      {"dialog.import.summary", "Import"},

      {"dialog.unsaved.title", "Unsaved changes"},
      {"dialog.unsaved.message",
       "You have unsaved changes. Do you want to save them before closing?"},
      {"dialog.unsaved.save", "Save changes"},
      {"dialog.unsaved.discard", "Close without saving"},
      {"dialog.unsaved.cancel", "Back to settings"},

      {"dialog.preset.save.title", "Save preset"},
      {"dialog.preset.rename.title", "Rename preset"},
      {"dialog.preset.name", "Preset name"},
      {"dialog.preset.name.invalid",
       "Enter a name that is not empty, not already used and not a built-in name."},
      {"dialog.preset.delete.title", "Remove preset"},
      {"dialog.preset.delete.confirm", "Remove the preset \"{0}\"?"},

      {"tray.show", "Show clock"},
      {"tray.hide", "Hide clock"},
      {"tray.settings", "Settings…"},
      {"tray.openSettings", "Open settings…"},
      {"tray.about", "About Desktop Clock"},
      {"tray.tooltip", "Desktop Clock"},
      {"tray.tooltip.hotkey", "Desktop Clock — {0} to show or hide"},
      {"tray.lock", "Lock position"},
      {"tray.alwaysOnTop", "Always on top"},
      {"tray.clickThrough", "Click-through"},
      {"tray.exit", "Exit"},

      {"preset.minimal", "Minimal"},
      {"preset.classic", "Classic"},
      {"preset.cinema", "Cinema"},

      {"enum.alignment.left", "Left"},
      {"enum.alignment.center", "Centre"},
      {"enum.alignment.right", "Right"},

      {"enum.designator.none", "None"},
      {"enum.designator.latin", "AM / PM"},
      {"enum.designator.persian", "ق.ظ / ب.ظ"},

      {"enum.numerals.english", "English — 0123456789"},
      {"enum.numerals.persian", "Persian — ۰۱۲۳۴۵۶۷۸۹"},

      {"enum.background.transparent", "Transparent"},
      {"enum.background.solid", "Solid"},
      {"enum.background.semiTransparent", "Semi-transparent"},

      {"enum.textStyle.plain", "Plain"},
      {"enum.textStyle.outline", "Outline (best over bright video)"},
      {"enum.textStyle.shadow", "Soft shadow"},

      {"enum.monitorTarget.automatic", "Remember position (recommended)"},
      {"enum.monitorTarget.primary", "Always on the primary display"},
      {"enum.monitorTarget.specific", "Always on a specific display"},

      {"enum.order.timeFirst", "Time, then Persian, then Gregorian"},
      {"enum.order.persianFirst", "Persian, time, Gregorian"},
      {"enum.order.gregorianFirst", "Gregorian, time, Persian"},

      {"enum.persianFormat.weekdayDayMonthYear",
       "Weekday, day month year — پنجشنبه، ۲۶ آذر ۱۴۰۵"},
      {"enum.persianFormat.dayMonthYear", "Day month year — ۲۶ آذر ۱۴۰۵"},
      {"enum.persianFormat.dayMonth", "Day and month — ۲۶ آذر"},
      {"enum.persianFormat.numeric", "Numeric — ۱۴۰۵/۰۹/۲۶"},

      {"enum.gregorianFormat.weekdayMonthDayYear",
       "Weekday, month day, year — Thursday, December 17, 2026"},
      {"enum.gregorianFormat.monthDayYear", "Month day, year — December 17, 2026"},
      {"enum.gregorianFormat.dayMonthWeekday", "Weekday, month day — Thursday, December 17"},
      {"enum.gregorianFormat.dayMonth", "Month and day — December 17"},
      {"enum.gregorianFormat.numeric", "Numeric — 12/17/2026"},
      {"enum.gregorianFormat.iso", "ISO 8601 — 2026-12-17"},

      {"weight.light", "Light (300)"},
      {"weight.extraLight", "Extra-light (200)"},
      {"weight.thin", "Thin (100)"},
      {"weight.regular", "Regular (400)"},
      {"weight.medium", "Medium (500)"},
      {"weight.semiBold", "Semi-bold (600)"},
      {"weight.bold", "Bold (700)"},
      {"weight.extraBold", "Extra-bold (800)"},
      {"weight.black", "Black (900)"},
      {"weight.custom", "Custom ({0})"},
  };
  return table;
}

const Table& persian_table() {
  static const Table table = {
      {"app.name", "Desktop Clock"},
      {"settings.title", "تنظیمات Desktop Clock Native"},
      {"settings.openFailed", "پنجره‌ی تنظیمات باز نشد.\n\n{0}"},
      {"language.english", "English"},
      {"language.persian", "فارسی"},

      {"page.general.title", "عمومی"},
      {"page.general.description",
       "رفتار روزمره‌ی ساعت. «همیشه بالا»، قفل جایگاه و عبور ماوس در منوی سینی و منوی راست‌کلیک "
       "ساعت هم هست."},
      {"page.appearance.title", "ظاهر"},
      {"page.appearance.description",
       "پس‌زمینه، نوشتار و چیدمان. هر تغییر بی‌درنگ روی ساعت نمایش داده می‌شود؛ «لغو» ظاهر پیشین "
       "را برمی‌گرداند."},
      {"page.datetime.title", "تاریخ و ساعت"},
      {"page.datetime.description",
       "هر دو تاریخ از ساعت ویندوز می‌آیند. تاریخ فارسی از تقویم هجری خورشیدی (جلالی) است. امروز "
       "{0} است."},
      {"page.displays.title", "نمایشگرها"},
      {"page.displays.description",
       "ساعت روی کدام نمایشگر و کجا باشد. نمایشگر و جایگاه به‌یادمانده پس از راه‌اندازی دوباره، "
       "تغییر وضوح و جدا کردن نمایشگر می‌مانند."},
      {"page.behaviour.title", "رفتار"},
      {"page.behaviour.description",
       "پنهان‌کردن ساعت وقتی برنامه‌ی برگزیده‌ای پیش‌زمینه است برای ویدیوی تمام‌صفحه به کار می‌آید: "
       "ساعت به‌محض برگشتن دوباره ظاهر می‌شود."},
      {"page.shortcuts.title", "کلیدهای میانبر"},
      {"page.shortcuts.description",
       "کلیدهای میانبر عمومی حتی وقتی برنامه‌ی دیگری فعال است کار می‌کنند. ترکیبی که ویندوز یا "
       "برنامه‌ی دیگری دارد گزارش می‌شود، نه بی‌صدا نادیده."},
      {"page.startup.title", "راه‌اندازی"},
      {"page.startup.description",
       "ساعت را هنگام ورود به ویندوز خودکار اجرا کن. به دسترسی مدیر نیازی نیست: ثبت در کلید "
       "راه‌اندازی ویندوز برای همین کاربر است که زبانه‌ی Startup در Task Manager هم آن را نشان "
       "می‌دهد."},
      {"page.about.title", "Desktop Clock"},
      {"page.about.description",
       "یک ساعت کمینه و بومی برای ویندوز ۱۱، ساخته‌شده برای نشستن روی نمایشگر دوم وقتی ویدیو "
       "تمام‌صفحه پخش می‌شود."},
      {"page.error.description", "این صفحه ساخته نشد. جزییات در پرونده‌ی گزارش است."},
      {"native.displays.identityNote",
       "اگر ویندوز شماره‌ی نمایشگر را عوض کند (مثلاً پس از راه‌اندازی مجدد یا تغییر کابل)، ساعت آن "
       "را با شناسه‌ی سخت‌افزاری‌اش دوباره پیدا می‌کند. این نسخه نام و شناسه‌ی نمایشگرها را در فایل "
       "monitors.json در پوشه‌ی داده‌ی خودش نگه می‌دارد."},

      {"nav.group.clock", "ساعت"},
      {"nav.group.window", "پنجره"},
      {"nav.group.system", "سیستم"},

      {"nav.clock", "ساعت"},
      {"nav.appearance", "ظاهر"},
      {"nav.date", "تاریخ"},
      {"nav.window", "پنجره"},
      {"nav.system", "سیستم"},
      {"window.tab.displays", "نمایشگرها"},
      {"window.tab.behaviour", "رفتار"},
      {"system.tab.startup", "راه‌اندازی"},
      {"system.tab.shortcuts", "کلیدهای میانبر"},
      {"system.tab.backup", "پشتیبان‌گیری"},
      {"system.tab.language", "زبان"},
      {"system.tab.about", "درباره"},
      {"preview.title", "پیش‌نمایش زنده"},
      {"preview.empty", "چیزی برای نمایش نیست"},
      {"search.label", "جستجو در تنظیمات"},
      {"search.placeholder", "جستجو (Ctrl+F)"},
      {"search.empty", "هیچ تنظیمی با «{0}» پیدا نشد"},
      {"search.resultName", "{0} — {1}"},

      {"section.interface", "رابط"},
      {"section.clock", "ساعت"},
      {"section.window", "پنجره"},
      {"section.position", "جایگاه"},
      {"section.preset", "ظاهر آماده"},
      {"section.background", "پس‌زمینه"},
      {"section.clockText", "متن ساعت"},
      {"section.persianText", "متن تاریخ فارسی"},
      {"section.gregorianText", "متن تاریخ میلادی"},
      {"section.layout", "چیدمان"},
      {"section.shadows", "سایه‌ها"},
      {"section.time", "زمان"},
      {"section.today", "امروز"},
      {"section.persianDate", "تاریخ فارسی (هجری خورشیدی)"},
      {"section.gregorianDate", "تاریخ میلادی"},
      {"section.order", "ترتیب"},
      {"section.monitor", "نمایشگر"},
      {"section.detectedDisplays", "نمایشگرهای یافت‌شده"},
      {"section.firstPlacement", "جایگاه نخستین"},
      {"section.actions", "کنش‌ها"},
      {"section.autoHide", "پنهان‌شدن خودکار"},
      {"section.globalShortcuts", "کلیدهای میانبر عمومی"},
      {"section.windowsStartup", "راه‌اندازی با ویندوز"},
      {"section.modeAndFiles", "حالت و پرونده‌ها"},
      {"section.backupAndTransfer", "پشتیبان‌گیری و انتقال"},
      {"section.version", "نسخه"},
      {"section.cost", "هزینه‌اش چیست"},
      {"section.calendarAccuracy", "دقت تقویم"},
      {"section.diagnostics", "عیب‌یابی"},
      {"section.error", "خطا"},

      {"appearance.text", "متن"},
      {"appearance.text.section", "بخش"},
      {"appearance.text.clock", "ساعت"},
      {"appearance.text.persian", "تاریخ فارسی"},
      {"appearance.text.gregorian", "تاریخ میلادی"},
      {"appearance.advanced", "چیدمان و سایه‌ها (پیشرفته)"},
      {"appearance.preview.title", "پیش‌نمایش ویجت"},

      {"general.interfaceLanguage", "زبان رابط"},
      {"general.interfaceLanguage.hint",
       "پنجره‌ی تنظیمات، منوی سینی و منوی ساعت. رقم‌ها و تاریخ‌های ساعت تنظیم جداگانه‌ای در صفحه‌ی "
       "«تاریخ و ساعت» دارند."},
      {"section.settingsTheme", "تم تنظیمات"},
      {"general.theme", "تم"},
      {"general.theme.hint",
       "فقط روی پنجره‌ی تنظیمات اعمال می‌شود. «همگام با ویندوز» با تم برنامه‌های ویندوز عوض می‌شود."},
      {"theme.dark", "تاریک"},
      {"theme.light", "روشن"},
      {"theme.system", "همگام با ویندوز"},
      {"general.showClock", "نمایش زمان"},
      {"clock.type", "نوع ساعت"},
      {"clock.display", "نمایش"},
      {"clock.display.digital", "دیجیتال"},
      {"clock.display.analog", "عقربه‌ای"},
      {"clock.analog.title", "صفحهٔ عقربه‌ای"},
      {"clock.analog.face", "طرح"},
      {"clock.analog.face.minimal", "مینیمال"},
      {"clock.analog.face.classic", "کلاسیک"},
      {"clock.analog.face.luxury", "لوکس"},
      {"clock.analog.numbers", "اعداد"},
      {"clock.analog.numbers.none", "بدون عدد"},
      {"clock.analog.numbers.four", "چهار عدد"},
      {"clock.analog.numbers.twelve", "دوازده عدد"},
      {"clock.analog.size", "اندازه"},
      {"clock.analog.sizeOption", "{0} پیکسل"},
      {"clock.analog.secondHand", "عقربهٔ ثانیه"},
      {"clock.analog.secondHand.off", "خاموش"},
      {"clock.analog.secondHand.on", "روشن"},
      {"clock.analog.accent", "رنگ تأکیدی"},
      {"clock.digits", "رقم‌ها"},
      {"accent.blue", "آبی"},
      {"accent.teal", "فیروزه‌ای"},
      {"accent.green", "سبز"},
      {"accent.gold", "طلایی"},
      {"accent.red", "قرمز"},
      {"accent.purple", "بنفش"},
      {"general.alwaysOnTop", "همیشه بالا"},
      {"general.alwaysOnTop.hint",
       "ساعت را بالای پنجره‌های معمولی نگه می‌دارد. پخش‌کننده‌ای که تمام‌صفحه‌ی انحصاری دارد هنوز "
       "می‌تواند آن را بپوشاند."},
      {"general.raiseOverFullscreen", "نگه‌داشتن ساعت بالای ویدیوی تمام‌صفحه"},
      {"general.raiseOverFullscreen.hint",
       "جایگاه بالاترین پنجره را وقتی پنجره‌ی دیگری روی ساعت قرار می‌گیرد دوباره تثبیت می‌کند، "
       "بی‌گرفتن فوکوس. این همان چیزی است که ساعت را روی ویدیوی تمام‌صفحه‌ی بدون‌قاب نگه می‌دارد."},
      {"general.clickThrough", "عبور ماوس"},
      {"general.clickThrough.hint",
       "ماوس از روی ساعت به هرچه پشت آن است می‌رسد. برای خاموش‌کردن دوباره از نماد سینی یا کلید "
       "میانبر استفاده کن."},
      {"general.lockPosition", "قفل جایگاه"},
      {"general.lockPosition.hint", "جلوگیری از جابه‌جایی اتفاقی."},
      {"general.position.remembered",
       "به‌یادمانده در X = {0}، Y = {1} روی {2}. ساعت را بکش تا جابه‌جا شود؛ جایگاه خودکار ذخیره "
       "می‌شود."},
      {"general.position.automatic", "خودکار"},
      {"general.position.lastDisplay", "آخرین نمایشگر استفاده‌شده"},
      {"general.showClockNow", "اکنون ساعت را نشان بده"},

      {"appearance.preset", "اعمال ظاهر آماده"},
      {"appearance.preset.hint",
       "مینیمال هیچ کارتی ندارد، کلاسیک کارت نیمه‌شفاف است، سینما ساعتی بزرگ و بی‌کارت برای ویدیو "
       "است."},
      {"appearance.preset.default", "تنظیمات پیش‌فرض"},
      {"appearance.preset.save", "ذخیره به‌عنوان ظاهر آماده…"},
      {"appearance.preset.rename", "تغییر نام…"},
      {"appearance.preset.delete", "حذف"},
      {"preset.customName", "سفارشی {0}"},
      {"background.mode", "حالت"},
      {"background.mode.hint", "شفاف چیزی نمی‌کشد؛ میزکار از پشت آن دیده می‌شود."},
      {"background.colour", "رنگ"},
      {"background.opacity", "شفافیت"},
      {"background.opacity.hint", "۰ کاملا شفاف، ۱۰۰ کاملا توپر."},
      {"background.windowOpacity", "شفافیت پنجره"},
      {"background.windowOpacity.hint",
       "هرگز به کمتر از ۲۰٪ نمی‌رسد تا ساعت تصادفی ناپدید نشود."},
      {"background.fixedSize", "اندازه‌ی ثابت پس‌زمینه"},
      {"background.fixedSize.hint",
       "کارت را از پهن‌ترین متنی که تنظیمات می‌تواند بسازد اندازه می‌گیرد تا با عوض‌شدن رقم‌ها "
       "اندازه‌اش تغییر نکند. خاموش، کارت با متن همان لحظه تغییر می‌کند."},
      {"typography.clockFont", "فونت ساعت"},
      {"typography.clockSize", "اندازه‌ی ساعت"},
      {"typography.clockWeight", "ضخامت ساعت"},
      {"typography.clockColour", "رنگ ساعت"},
      {"typography.clockAlignment", "هم‌ترازی ساعت"},
      {"typography.clockAlignment.hint",
       "زمان کجای کارت قرار بگیرد. کارت پهنای ثابت خود را نگه می‌دارد تا رقم‌ها جابه‌جا نشوند."},
      {"typography.persianFont", "فونت تاریخ فارسی"},
      {"typography.persianSize", "اندازه‌ی تاریخ فارسی"},
      {"typography.persianWeight", "ضخامت تاریخ فارسی"},
      {"typography.persianColour", "رنگ تاریخ فارسی"},
      {"typography.gregorianFont", "فونت تاریخ میلادی"},
      {"typography.gregorianSize", "اندازه‌ی تاریخ میلادی"},
      {"typography.gregorianWeight", "ضخامت تاریخ میلادی"},
      {"typography.gregorianColour", "رنگ تاریخ میلادی"},
      {"layout.padding", "فاصله‌ی داخلی"},
      {"layout.padding.hint", "فاصله‌ی میان متن و لبه‌ی کارت."},
      {"layout.lineSpacing", "فاصله‌ی بین خطوط"},
      {"layout.lineSpacing.hint", "فاصله‌ی عمودی میان زمان و تاریخ‌ها."},
      {"layout.cornerRadius", "گردی گوشه‌ها"},
      {"layout.cornerRadius.hint", "۰ گوشه‌ها را تیز می‌کند."},
      {"layout.showBorder", "نمایش حاشیه"},
      {"layout.borderColour", "رنگ حاشیه"},
      {"layout.textStyle", "سبک متن"},
      {"layout.textStyle.hint", "خط دور روی ویدیوی روشن خواناترین است."},
      {"shadows.paragraph",
       "سایه‌ی متن پشت حروف است و وقتی سبک متن «سایه‌ی نرم» باشد کشیده می‌شود. سایه‌ی کارت پشت "
       "خود کارت است؛ هر مقداری بالای ۰ پنجره را کمی بزرگ‌تر می‌کند تا سایه بیرون آن جا داشته "
       "باشد."},
      {"shadows.textOpacity", "شفافیت سایه‌ی متن"},
      {"shadows.textOpacity.hint", "شدت سایه‌ی پشت متن."},
      {"shadows.card", "سایه‌ی کارت"},
      {"shadows.card.hint", "شدت سایه‌ی نرم پشت کارت. ۰ کارت را تخت نگه می‌دارد."},

      {"datetime.format", "قالب"},
      {"datetime.format.hour24", "۲۴ ساعته — 17:05"},
      {"datetime.format.hour12", "۱۲ ساعته — 5:05 PM"},
      {"datetime.showSeconds", "نمایش ثانیه‌ها"},
      {"datetime.showSeconds.hint",
       "با پنهان‌بودن ثانیه‌ها ساعت یک بار در دقیقه بازترسیم می‌شود، نه یک بار در ثانیه."},
      {"datetime.colonBlink", "چشمک‌زدن دونقطه‌ها"},
      {"datetime.colonBlink.hint",
       "در هر ثانیه چشمک می‌زند و حتی با پنهان‌بودن ثانیه‌ها بازترسیم هر ثانیه را اجبار می‌کند."},
      {"datetime.designator", "نشانه‌ی AM / PM"},
      {"datetime.designator.hint", "فقط در حالت ۱۲ ساعته به کار می‌رود."},
      {"datetime.clockDigits", "ارقام ساعت"},
      {"persian.show", "نمایش تاریخ فارسی"},
      {"persian.format", "قالب"},
      {"persian.language", "زبان"},
      {"persian.language.hint",
       "نام روز و ماه همیشه فارسی است؛ این برمی‌گزیند که تاریخ با کدام رقم‌ها نوشته شود."},
      {"gregorian.show", "نمایش تاریخ میلادی"},
      {"gregorian.format", "قالب"},
      {"gregorian.language", "زبان"},
      {"gregorian.language.hint",
       "نام روز و ماه همیشه انگلیسی است؛ این برمی‌گزیند که تاریخ با کدام رقم‌ها نوشته شود."},
      {"datetime.order", "ترتیب خطوط"},

      {"displays.placeOn", "قرار دادن ساعت روی"},
      {"displays.placeOn.hint",
       "خودکار ساعت را روی هر نمایشگری که بکشید نگه می‌دارد، حتی پس از راه‌اندازی دوباره."},
      {"displays.choice.automatic", "یادآوری جایگاه (پیشنهادی)"},
      {"displays.choice.primary", "نمایشگر اصلی"},
      {"displays.monitor.primary", "اصلی — "},
      {"displays.usedNow", "(اکنون استفاده‌شده)"},
      {"displays.detected", "{0}. {1} — {2}×{3} با مقیاس {4}٪"},
      {"displays.workArea", "{0},{1} → {2},{3}"},
      {"displays.workAreaLabel", "ناحیه‌ی کاری"},
      {"displays.firstPlacement.paragraph",
       "برای نمایشگری به کار می‌رود که ساعت هنوز روی آن جای نگرفته. ساعت نزدیک گوشه‌ی بالا-راست آن "
       "نمایشگر ظاهر می‌شود."},
      {"displays.marginRight", "فاصله از لبه‌ی راست"},
      {"displays.marginTop", "فاصله از لبه‌ی بالا"},
      {"displays.keepOnScreen", "نگه‌داشتن کامل ساعت روی صفحه"},
      {"displays.keepOnScreen.hint",
       "نمی‌گذارد ساعت پس از تغییر وضوح بیرون صفحه بیفتد."},
      {"displays.moveDefault", "رفتن به گوشه‌ی پیش‌فرض"},
      {"displays.forgetSaved", "فراموش‌کردن نمایشگر ذخیره‌شده"},
      {"displays.map.title", "نقشهٔ نمایشگرها"},
      {"displays.map.hint",
       "برای انتخاب، روی یک نمایشگر کلیک کنید یا نشانگر ساعت را برای جابه‌جایی ساعت بکشید."},
      {"displays.map.none", "نمایشگری شناسایی نشد."},
      {"displays.map.primary", "اصلی"},
      {"displays.map.used", "در حال استفاده"},
      {"displays.map.marker", "موقعیت ساعت"},

      {"behaviour.autoHide", "پنهان‌کردن ساعت وقتی این برنامه‌ها پیش‌زمینه‌اند"},
      {"behaviour.hiddenFor", "پنهان برای این برنامه‌ها"},
      {"behaviour.hiddenFor.hint", "نام پردازش بدون .exe: vlc، mpv، chrome، PotPlayerMini64."},
      {"behaviour.add", "افزودن"},
      {"behaviour.remove", "حذف"},
      {"behaviour.wait", "درنگ پیش از نمایش دوباره"},
      {"behaviour.wait.hint",
       "به پخش‌کننده‌ی تمام‌صفحه فرصت می‌دهد پس از رفتن به برنامه‌ی دیگر آرام بگیرد."},
      {"behaviour.running", "برنامه‌های در حال اجرا: {0}…"},

      {"shortcuts.showHide", "نمایش یا پنهان‌کردن ساعت"},
      {"shortcuts.toggleClickThrough", "روشن یا خاموش‌کردن عبور ماوس"},
      {"shortcuts.openSettings", "بازکردن تنظیمات"},
      {"shortcuts.hint",
       "روی کادر میانبر کلیک کن و ترکیب دلخواه را فشار بده. Escape یا Delete پاکش می‌کند."},
      {"shortcuts.warning.modifier",
       "این میانبر به Ctrl، Alt، Shift یا Win همراه با یک کلید نیاز دارد."},
      {"shortcuts.warning.key", "این کلید در میان‌بر قابل استفاده نیست؛ کلید دیگری انتخاب کن."},
      {"shortcuts.warning.own",
       "میان‌بر دیگری در Desktop Clock از این ترکیب استفاده می‌کند."},
      {"shortcuts.warning.taken", "ویندوز یا برنامه‌ی دیگری از این ترکیب استفاده می‌کند."},

      {"startup.runAtLogin", "اجرای Desktop Clock هنگام ورود"},
      {"startup.runAtLogin.hint", "\"{0}\" را فقط برای همین حساب ویندوز ثبت می‌کند."},
      {"startup.registered", "ویندوز اکنون Desktop Clock را برای اجرای خودکار ثبت کرده است."},
      {"startup.notRegistered", "ویندوز اکنون Desktop Clock را خودکار اجرا نمی‌کند."},
      {"startup.registrationFailed", "تنظیم اجرای خودکار ویندوز تغییر نکرد. {0}"},
      {"startup.portable",
       "ثبت راه‌اندازی در حالت همراه (portable) خاموش است. به‌جایش میانبر DesktopClockNative.exe را "
       "در پوشه‌ی Startup بگذار."},
      {"startup.delay", "درنگ پس از ورود"},
      {"startup.delay.hint",
       "می‌گذارد Explorer بارگذاری‌اش تمام کند تا ساعت بی‌جهش ظاهر شود."},
      {"startup.mode.portable",
       "حالت همراه فعال است. تنظیمات، گزارش و ظاهرهای آماده در {0} نگه داشته می‌شوند."},
      {"startup.mode.standard",
       "حالت استاندارد. تنظیمات، گزارش و ظاهرهای آماده در {0} نگه داشته می‌شوند. برای رفتن به "
       "حالت همراه، پرونده‌ی خالی portable.txt را کنار برنامه بساز."},
      {"startup.openFolder", "بازکردن پوشه‌ی تنظیمات"},
      {"startup.transfer.paragraph",
       "برون‌ریزی پرونده‌ی JSON خوانایی با همه‌ی تنظیمات می‌نویسد. درون‌ریزی یکی را پس از بررسی "
       "می‌خواند."},
      {"startup.export", "برون‌ریزی تنظیمات…"},
      {"startup.import", "درون‌ریزی تنظیمات…"},

      {"about.version", "نسخه {0}"},
      {"about.mode.portable", "حالت همراه. "},
      {"about.mode.standard", "حالت استاندارد. "},
      {"about.settingsAt", "تنظیمات و گزارش: {0}"},
      {"about.cost",
       "ساعت در یک تصویر بیت‌مپ ARGB بازترسیم می‌شود و فقط وقتی متن کشیده‌شده واقعا تغییر کند "
       "دوباره کشیده می‌شود: با پنهان‌بودن ثانیه‌ها یک بار در دقیقه، با نمایش ثانیه‌ها یک بار در "
       "ثانیه، و وقتی ساعت پنهان است هیچ. هیچ رشته‌ی پس‌زمینه‌ای، دسترسی شبکه‌ای و تلمتری نیست."},
      {"about.calendar",
       "تاریخ فارسی از قانون سال کبیسه‌ی هجری خورشیدی با چرخه‌های نامنظم ۳۳ ساله (الگوریتم Borkowski "
       "/ Jalaali) استفاده می‌کند. بازه‌ی پشتیبانی‌شده ۱۷۹۹ تا ۲۲۵۴ است و آزمون‌های خودکار هر بار "
       "ساخت آن را با تاریخ‌های مرجع می‌سنجند. با تقویم فارسی مرورگر در همه‌ی روزهای آن بازه جز دو "
       "سال سده‌ی ۲۲ و ۲۳ یکسان است (به محدودیت‌های شناخته‌شده، بند ۴الف، نگاه کنید)."},
      {"about.openLog", "بازکردن پوشه‌ی گزارش"},
      {"about.restore", "بازگرداندن همه‌ی پیش‌فرض‌ها"},
      {"about.restore.confirm",
       "همه‌ی تنظیمات به پیش‌فرض برگردند؟ ظاهرهای آماده‌ی ذخیره‌شده‌ات می‌مانند."},
      {"about.restore.title", "بازگرداندن پیش‌فرض‌ها"},

      {"footer.status", "تغییرات همان‌طور که می‌دهی روی ساعت پیش‌نمایش داده می‌شوند."},
      {"footer.previewing",
       "پیش‌نمایش تغییرات ذخیره‌نشده — برای نگه‌داشتن آن‌ها «اعمال» یا «تایید» را بزن."},
      {"footer.saved", "ذخیره‌شده در {0}."},
      {"footer.saveFailed", "تنظیمات ذخیره نشد. تغییرات فقط در حافظه مانده‌اند."},
      {"footer.exported", "برون‌ریزی به {0}"},
      {"footer.cancel", "لغو"},
      {"footer.apply", "اعمال"},
      {"footer.ok", "تایید"},
      {"footer.undo", "واگرد"},
      {"footer.redo", "ازنو"},
      {"page.reset", "بازنشانی صفحه"},

      {"build.failed.title", "تنظیمات Desktop Clock"},
      {"build.failed.text", "تنظیمات چیده نشد. جزییات در پرونده‌ی گزارش است.\n\n{0}"},
      {"build.failed.close", "بستن"},
      {"startup.failed.text", "Desktop Clock نتوانست اجرا شود.\n\n{0}\n\nجزییات در اینجا نوشته شد:\n{1}"},

      {"dialog.color.title", "رنگ"},
      {"dialog.color.saturation", "اشباع و روشنایی"},
      {"dialog.color.hue", "فام"},
      {"dialog.color.alpha", "آلفا"},
      {"dialog.color.hex", "هگز (#AARRGGBB)"},
      {"dialog.color.invalid", "رنگی مانند #FF4C9AFF وارد کن."},
      {"dialog.color.recent", "رنگ‌های اخیر"},
      {"dialog.color.current", "کنونی"},
      {"dialog.color.new", "جدید"},
      {"dialog.export.title", "برون‌ریزی تنظیمات"},
      {"dialog.export.fileName", "desktopclock-settings.json"},
      {"dialog.export.filter", "JSON settings (*.json)|*.json|All files (*.*)|*.*"},
      {"dialog.export.failed.title", "برون‌ریزی ناموفق"},
      {"dialog.export.failed", "پرونده نوشته نشد.\n\n{0}"},
      {"dialog.import.title", "درون‌ریزی تنظیمات"},
      {"dialog.import.filter", "JSON settings (*.json)|*.json|All files (*.*)|*.*"},
      {"dialog.import.failed.title", "درون‌ریزی ناموفق"},
      {"dialog.import.invalid", "این پرونده‌ی تنظیمات معتبر نیست.\n\n{0}"},
      {"dialog.import.done", "تنظیمات درون‌ریزی شد."},
      {"dialog.import.repairs", "تنظیمات با ترمیم درون‌ریزی شد:\n\n{0}"},
      {"dialog.import.summary", "درون‌ریزی"},

      {"dialog.unsaved.title", "تغییرات ذخیره‌نشده"},
      {"dialog.unsaved.message",
       "تغییرات ذخیره نشده‌اند. آیا می‌خواهید پیش از خروج آن‌ها را ذخیره کنید؟"},
      {"dialog.unsaved.save", "ذخیره‌ی تغییرات"},
      {"dialog.unsaved.discard", "خروج بدون ذخیره"},
      {"dialog.unsaved.cancel", "بازگشت به تنظیمات"},

      {"dialog.preset.save.title", "ذخیره‌ی ظاهر آماده"},
      {"dialog.preset.rename.title", "تغییر نام ظاهر آماده"},
      {"dialog.preset.name", "نام ظاهر آماده"},
      {"dialog.preset.name.invalid",
       "نامی وارد کنید که خالی، تکراری یا نام ظاهر آماده‌ی داخلی نباشد."},
      {"dialog.preset.delete.title", "حذف ظاهر آماده"},
      {"dialog.preset.delete.confirm", "ظاهر آماده‌ی «{0}» حذف شود؟"},

      {"tray.show", "نمایش ساعت"},
      {"tray.hide", "پنهان‌کردن ساعت"},
      {"tray.settings", "تنظیمات…"},
      {"tray.openSettings", "بازکردن تنظیمات…"},
      {"tray.about", "درباره‌ی Desktop Clock"},
      {"tray.tooltip", "Desktop Clock"},
      {"tray.tooltip.hotkey", "Desktop Clock — {0} برای نمایش یا پنهان‌کردن"},
      {"tray.lock", "قفل جایگاه"},
      {"tray.alwaysOnTop", "همیشه بالا"},
      {"tray.clickThrough", "عبور ماوس"},
      {"tray.exit", "خروج"},

      {"preset.minimal", "مینیمال"},
      {"preset.classic", "کلاسیک"},
      {"preset.cinema", "سینما"},

      {"enum.alignment.left", "چپ"},
      {"enum.alignment.center", "وسط"},
      {"enum.alignment.right", "راست"},

      {"enum.designator.none", "بدون نشانه"},
      {"enum.designator.latin", "AM / PM"},
      {"enum.designator.persian", "ق.ظ / ب.ظ"},

      {"enum.numerals.english", "English — 0123456789"},
      {"enum.numerals.persian", "Persian — ۰۱۲۳۴۵۶۷۸۹"},

      {"enum.background.transparent", "شفاف"},
      {"enum.background.solid", "توپر"},
      {"enum.background.semiTransparent", "نیمه‌شفاف"},

      {"enum.textStyle.plain", "ساده"},
      {"enum.textStyle.outline", "خط دور (بهترین روی ویدیوی روشن)"},
      {"enum.textStyle.shadow", "سایه‌ی نرم"},

      {"enum.monitorTarget.automatic", "یادآوری جایگاه (پیشنهادی)"},
      {"enum.monitorTarget.primary", "همیشه روی نمایشگر اصلی"},
      {"enum.monitorTarget.specific", "همیشه روی نمایشگری مشخص"},

      {"enum.order.timeFirst", "زمان، سپس فارسی، سپس میلادی"},
      {"enum.order.persianFirst", "فارسی، زمان، میلادی"},
      {"enum.order.gregorianFirst", "میلادی، زمان، فارسی"},

      {"enum.persianFormat.weekdayDayMonthYear", "روز هفته، روز ماه سال — پنجشنبه، ۲۶ آذر ۱۴۰۵"},
      {"enum.persianFormat.dayMonthYear", "روز ماه سال — ۲۶ آذر ۱۴۰۵"},
      {"enum.persianFormat.dayMonth", "روز و ماه — ۲۶ آذر"},
      {"enum.persianFormat.numeric", "عددی — ۱۴۰۵/۰۹/۲۶"},

      {"enum.gregorianFormat.weekdayMonthDayYear",
       "روز هفته، ماه روز، سال — Thursday, December 17, 2026"},
      {"enum.gregorianFormat.monthDayYear", "ماه روز، سال — December 17, 2026"},
      {"enum.gregorianFormat.dayMonthWeekday", "روز هفته، ماه روز — Thursday, December 17"},
      {"enum.gregorianFormat.dayMonth", "ماه و روز — December 17"},
      {"enum.gregorianFormat.numeric", "عددی — 12/17/2026"},
      {"enum.gregorianFormat.iso", "ISO 8601 — 2026-12-17"},

      {"weight.light", "نازک (300)"},
      {"weight.extraLight", "فوق‌سبک (200)"},
      {"weight.thin", "باریک (100)"},
      {"weight.regular", "معمولی (400)"},
      {"weight.medium", "متوسط (500)"},
      {"weight.semiBold", "نیمه‌ضخیم (600)"},
      {"weight.bold", "ضخیم (700)"},
      {"weight.extraBold", "فوق‌ضخیم (800)"},
      {"weight.black", "سیاه (900)"},
      {"weight.custom", "سفارشی ({0})"},
  };
  return table;
}

const Table& table_for(Language language) {
  return language == Language::Persian ? persian_table() : english_table();
}

}  // namespace

std::string_view get_string(Language language, std::string_view key) {
  const Table& table = table_for(language);
  const auto found = table.find(key);
  if (found != table.end()) {
    return found->second;
  }
  const Table& english = english_table();
  const auto fallback = english.find(key);
  if (fallback != english.end()) {
    return fallback->second;
  }
  return key;
}

std::string format_string(Language language, std::string_view key,
                          const std::vector<std::string>& arguments) {
  const std::string_view pattern = get_string(language, key);
  std::string result;
  result.reserve(pattern.size() + 16);
  for (std::size_t i = 0; i < pattern.size(); ++i) {
    const char c = pattern[i];
    if (c == '{' && i + 2 < pattern.size() && pattern[i + 1] >= '0' && pattern[i + 1] <= '9' &&
        pattern[i + 2] == '}') {
      const std::size_t index = static_cast<std::size_t>(pattern[i + 1] - '0');
      if (index < arguments.size()) {
        result += arguments[index];
      } else {
        result.append(pattern.substr(i, 3));
      }
      i += 2;
      continue;
    }
    result.push_back(c);
  }
  return result;
}

bool has_key(Language language, std::string_view key) {
  const Table& table = table_for(language);
  return table.find(key) != table.end();
}

std::vector<std::string_view> keys_for(Language language) {
  const Table& table = table_for(language);
  std::vector<std::string_view> keys;
  keys.reserve(table.size());
  for (const auto& entry : table) {
    keys.push_back(entry.first);
  }
  std::sort(keys.begin(), keys.end());
  return keys;
}

}  // namespace desktop_clock::core::localization
