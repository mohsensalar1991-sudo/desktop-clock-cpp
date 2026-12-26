#include "desktop_clock/ui/settings_search.hpp"

#include <algorithm>
#include <cstdint>

#include "desktop_clock/ui/utf8.hpp"

namespace desktop_clock::ui {

const std::vector<SettingSearchEntry>& settings_search_index() {
  static const std::vector<SettingSearchEntry> index = {
      // Clock tab (General page).
      {SettingsPage::General, "clock.display", "clock.display", "",
       "clock type digital analog mode face switch نوع ساعت دیجیتال عقربه‌ای حالت"},
      {SettingsPage::General, "clock.analog.face", "clock.analog.face", "",
       "analog face design minimal classic luxury style طرح صفحه عقربه‌ای مینیمال کلاسیک لوکس"},
      {SettingsPage::General, "clock.analog.numbers", "clock.analog.numbers", "",
       "numerals numbers digits none four twelve اعداد ارقام عدد چهار دوازده"},
      {SettingsPage::General, "clock.analog.size", "clock.analog.size", "",
       "size diameter pixels اندازه قطر پیکسل"},
      {SettingsPage::General, "clock.analog.secondHand", "clock.analog.secondHand", "",
       "second hand seconds sweep عقربه ثانیه ثانیه‌شمار"},
      {SettingsPage::General, "clock.analog.accent", "clock.analog.accent", "",
       "accent colour color tint رنگ تأکیدی لهجه"},
      {SettingsPage::General, "clock.digits", "clock.digits", "",
       "digits numerals numbers persian latin ارقام رقم فارسی لاتین"},
      {SettingsPage::General, "general.showClock", "general.showClock", "",
       "show clock time visibility hide display نمایش ساعت زمان پنهان"},
      {SettingsPage::General, "general.alwaysOnTop", "general.alwaysOnTop",
       "general.alwaysOnTop.hint", "topmost always on top pin همیشه بالا رو"},
      {SettingsPage::General, "general.raiseOverFullscreen", "general.raiseOverFullscreen",
       "general.raiseOverFullscreen.hint",
       "fullscreen video topmost تمام‌صفحه تمام صفحه ویدیو"},
      {SettingsPage::General, "general.clickThrough", "general.clickThrough",
       "general.clickThrough.hint",
       "click through mouse pass transparent overlay عبور کلیک ماوس"},
      {SettingsPage::General, "general.lockPosition", "general.lockPosition",
       "general.lockPosition.hint", "lock position drag قفل موقعیت جابه‌جایی"},
      {SettingsPage::General, "general.showClockNow", "general.showClockNow", "",
       "show clock reveal bring نمایش ساعت"},
      {SettingsPage::General, "general.theme", "general.theme", "general.theme.hint",
       "settings theme dark light system follow windows appearance تم تنظیمات تاریک روشن همگام ویندوز"},

      // Appearance tab.
      {SettingsPage::Appearance, "appearance.preview", "appearance.preview.title", "",
       "widget preview render image picture clock appearance ویجت پیش‌نمایش تصویر رندر"},
      {SettingsPage::Appearance, "appearance.preset", "appearance.preset",
       "appearance.preset.hint", "preset theme look classic minimal cinema پیش‌تنظیم قالب ظاهر"},
      {SettingsPage::Appearance, "appearance.preset.default", "appearance.preset.default", "",
       "default reset appearance settings پیش‌فرض بازنشانی ظاهر"},
      {SettingsPage::Appearance, "appearance.preset.save", "appearance.preset.save", "",
       "save create new preset ذخیره ساخت"},
      {SettingsPage::Appearance, "appearance.preset.rename", "appearance.preset.rename", "",
       "rename preset تغییر نام"},
      {SettingsPage::Appearance, "appearance.preset.delete", "appearance.preset.delete", "",
       "remove delete preset حذف"},
      {SettingsPage::Appearance, "appearance.text.section", "appearance.text.section", "",
       "text clock persian gregorian section font متن ساعت تاریخ بخش"},
      {SettingsPage::Appearance, "appearance.persian.font", "typography.persianFont", "",
       "font typeface persian date قلم فونت تاریخ شمسی"},
      {SettingsPage::Appearance, "appearance.persian.size", "typography.persianSize", "",
       "size persian date font اندازه تاریخ شمسی"},
      {SettingsPage::Appearance, "appearance.persian.weight", "typography.persianWeight", "",
       "weight bold persian date font وزن تاریخ شمسی"},
      {SettingsPage::Appearance, "appearance.persian.colour", "typography.persianColour", "",
       "colour color persian date font رنگ تاریخ شمسی"},
      {SettingsPage::Appearance, "appearance.gregorian.font", "typography.gregorianFont", "",
       "font typeface gregorian date قلم فونت تاریخ میلادی"},
      {SettingsPage::Appearance, "appearance.gregorian.size", "typography.gregorianSize", "",
       "size gregorian date font اندازه تاریخ میلادی"},
      {SettingsPage::Appearance, "appearance.gregorian.weight", "typography.gregorianWeight",
       "", "weight bold gregorian date font وزن تاریخ میلادی"},
      {SettingsPage::Appearance, "appearance.gregorian.colour", "typography.gregorianColour",
       "", "colour color gregorian date font رنگ تاریخ میلادی"},
      {SettingsPage::Appearance, "appearance.clock.font", "typography.clockFont", "",
       "clock time font typeface قلم فونت ساعت زمان"},
      {SettingsPage::Appearance, "appearance.clock.size", "typography.clockSize", "",
       "clock time size font اندازه ساعت"},
      {SettingsPage::Appearance, "appearance.clock.weight", "typography.clockWeight", "",
       "clock time weight bold font وزن ساعت"},
      {SettingsPage::Appearance, "appearance.clock.colour", "typography.clockColour", "",
       "clock time colour color font رنگ ساعت"},
      {SettingsPage::Appearance, "appearance.clock.alignment", "typography.clockAlignment",
       "typography.clockAlignment.hint", "clock alignment align left center right ساعت تراز چیدمان"},
      {SettingsPage::Appearance, "appearance.background.mode", "background.mode",
       "background.mode.hint", "background mode transparent translucent solid card پس‌زمینه حالت شفاف"},
      {SettingsPage::Appearance, "appearance.background.colour", "background.colour", "",
       "background colour color tint card پس‌زمینه رنگ"},
      {SettingsPage::Appearance, "appearance.background.opacity", "background.opacity",
       "background.opacity.hint", "opacity transparency alpha fade background شفافیت آلفا پس‌زمینه"},
      {SettingsPage::Appearance, "appearance.background.windowOpacity", "background.windowOpacity",
       "background.windowOpacity.hint", "window opacity transparency alpha شفافیت پنجره"},
      {SettingsPage::Appearance, "appearance.background.fixedSize", "background.fixedSize",
       "background.fixedSize.hint", "fixed size background card resize اندازه ثابت پس‌زمینه"},
      {SettingsPage::Appearance, "appearance.advanced", "appearance.advanced", "",
       "advanced layout shadows پیشرفته چیدمان سایه"},
      {SettingsPage::Appearance, "appearance.layout.padding", "layout.padding",
       "layout.padding.hint", "padding margin space حاشیه فاصله"},
      {SettingsPage::Appearance, "appearance.layout.lineSpacing", "layout.lineSpacing",
       "layout.lineSpacing.hint", "line spacing gap فاصله خطوط"},
      {SettingsPage::Appearance, "appearance.layout.cornerRadius", "layout.cornerRadius",
       "layout.cornerRadius.hint", "corner radius rounded گوشه گردی"},
      {SettingsPage::Appearance, "appearance.layout.showBorder", "layout.showBorder", "",
       "border outline frame حاشیه کادر"},
      {SettingsPage::Appearance, "appearance.layout.border.colour", "layout.borderColour", "",
       "border colour color outline رنگ حاشیه"},
      {SettingsPage::Appearance, "appearance.layout.textStyle", "layout.textStyle",
       "layout.textStyle.hint", "text style outline shadow سایه متن سبک"},
      {SettingsPage::Appearance, "appearance.shadows.textOpacity", "shadows.textOpacity",
       "shadows.textOpacity.hint", "text shadow opacity سایه متن"},
      {SettingsPage::Appearance, "appearance.shadows.card", "shadows.card", "shadows.card.hint",
       "card shadow elevation سایه کارت"},

      // Date tab.
      {SettingsPage::DateTime, "datetime.format", "datetime.format", "",
       "time format 12 24 hour قالب ساعت ۱۲ ۲۴"},
      {SettingsPage::DateTime, "datetime.showSeconds", "datetime.showSeconds",
       "datetime.showSeconds.hint", "seconds show seconds display ثانیه نمایش"},
      {SettingsPage::DateTime, "datetime.colonBlink", "datetime.colonBlink",
       "datetime.colonBlink.hint", "colon blink separators دو نقطه چشمک"},
      {SettingsPage::DateTime, "datetime.designator", "datetime.designator",
       "datetime.designator.hint", "am pm marker designator صبح عصر"},
      {SettingsPage::DateTime, "datetime.digits", "datetime.clockDigits", "",
       "clock digits numerals persian latin ارقام ساعت رقم"},
      {SettingsPage::DateTime, "datetime.persian.show", "persian.show", "",
       "persian date jalali shamsi solar hijri تاریخ شمسی جلالی"},
      {SettingsPage::DateTime, "datetime.persian.format", "persian.format", "",
       "persian date format تاریخ شمسی قالب"},
      {SettingsPage::DateTime, "datetime.persian.language", "persian.language",
       "persian.language.hint", "persian date language digits تاریخ شمسی زبان ارقام"},
      {SettingsPage::DateTime, "datetime.gregorian.show", "gregorian.show", "",
       "gregorian date میلادی تاریخ"},
      {SettingsPage::DateTime, "datetime.gregorian.format", "gregorian.format", "",
       "gregorian date format تاریخ میلادی قالب"},
      {SettingsPage::DateTime, "datetime.gregorian.language", "gregorian.language",
       "gregorian.language.hint", "gregorian date language digits تاریخ میلادی زبان ارقام"},
      {SettingsPage::DateTime, "datetime.order", "datetime.order", "",
       "line order arrangement ترتیب خطوط"},

      // Window tab - Displays sub-tab.
      {SettingsPage::Displays, "displays.map.marker", "displays.map.title", "displays.map.hint",
       "monitor map displays arrangement layout physical screen نقشه نمایشگر چیدمان آرایش صفحه"},
      {SettingsPage::Displays, "displays.placeOn", "displays.placeOn", "displays.placeOn.hint",
       "monitor display screen placement place clock نمایشگر مانیتور صفحه محل"},
      {SettingsPage::Displays, "displays.marginRight", "displays.marginRight", "",
       "margin right edge distance فاصله حاشیه راست"},
      {SettingsPage::Displays, "displays.marginTop", "displays.marginTop", "",
       "margin top edge distance فاصله حاشیه بالا"},
      {SettingsPage::Displays, "displays.keepOnScreen", "displays.keepOnScreen",
       "displays.keepOnScreen.hint", "keep clock on screen inside visible داخل صفحه"},
      {SettingsPage::Displays, "displays.moveDefault", "displays.moveDefault", "",
       "move default corner reset position انتقال گوشه پیش‌فرض"},
      {SettingsPage::Displays, "displays.forgetSaved", "displays.forgetSaved", "",
       "forget saved display clear فراموش نمایشگر ذخیره"},

      // Window tab - Behaviour sub-tab.
      {SettingsPage::Behaviour, "behaviour.autoHide", "behaviour.autoHide", "",
       "auto hide hiding applications programs خودکار پنهان برنامه"},
      {SettingsPage::Behaviour, "behaviour.entry", "behaviour.hiddenFor",
       "behaviour.hiddenFor.hint", "process application program name add entry نام برنامه افزودن"},
      {SettingsPage::Behaviour, "behaviour.add", "behaviour.add", "",
       "add process application program افزودن برنامه"},
      {SettingsPage::Behaviour, "behaviour.remove", "behaviour.remove", "",
       "remove delete process application حذف برنامه"},
      {SettingsPage::Behaviour, "behaviour.list", "behaviour.hiddenFor", "",
       "hidden applications list process فهرست برنامه"},
      {SettingsPage::Behaviour, "behaviour.wait", "behaviour.wait", "behaviour.wait.hint",
       "wait delay return show again تأخیر بازگشت"},

      // System tab - Shortcuts sub-tab.
      {SettingsPage::Shortcuts, "shortcuts.showHide", "shortcuts.showHide", "",
       "shortcut hotkey key show hide clock میانبر کلید نمایش پنهان"},
      {SettingsPage::Shortcuts, "shortcuts.toggleClickThrough", "shortcuts.toggleClickThrough", "",
       "shortcut hotkey click through میانبر کلید عبور کلیک"},
      {SettingsPage::Shortcuts, "shortcuts.openSettings", "shortcuts.openSettings", "",
       "shortcut hotkey open settings میانبر کلید تنظیمات"},

      // System tab - Startup sub-tab.
      {SettingsPage::Startup, "startup.runAtLogin", "startup.runAtLogin",
       "startup.runAtLogin.hint",
       "startup sign in login windows run automatic راه‌اندازی ورود ویندوز خودکار"},
      {SettingsPage::Startup, "startup.delay", "startup.delay", "startup.delay.hint",
       "startup delay sign in راه‌اندازی تأخیر"},
      {SettingsPage::Startup, "startup.openFolder", "startup.openFolder", "",
       "settings folder directory open پوشه تنظیمات باز"},

      // System tab - Backup sub-tab.
      {SettingsPage::Backup, "startup.export", "startup.export", "",
       "export backup save json settings خروجی پشتیبان ذخیره"},
      {SettingsPage::Backup, "startup.import", "startup.import", "",
       "import load restore json settings ورودی بازگردانی"},

      // System tab - Language sub-tab.
      {SettingsPage::Language, "general.language", "general.interfaceLanguage",
       "general.interfaceLanguage.hint", "language interface english persian زبان رابط انگلیسی فارسی"},

      // System tab - About sub-tab.
      {SettingsPage::About, "about.openLog", "about.openLog", "",
       "log file diagnostics folder open لاگ گزارش پوشه"},
      {SettingsPage::About, "about.restore", "about.restore", "",
       "restore all defaults reset بازگردانی پیش‌فرض"},
  };
  return index;
}

std::string normalize_search_text(std::string_view text) {
  std::string out;
  bool pending_space = false;
  std::size_t i = 0;
  while (i < text.size()) {
    std::size_t length = 1;
    std::uint32_t cp = utf8_decode(text, i, length);
    i += length;
    if (cp == 0x200C || cp == 0x200D) {
      cp = ' ';
    } else if (cp == 0x064A) {
      cp = 0x06CC;  // Arabic yeh -> Persian yeh.
    } else if (cp == 0x0643) {
      cp = 0x06A9;  // Arabic kaf -> Persian kaf.
    } else if (cp >= 0x06F0 && cp <= 0x06F9) {
      cp = cp - 0x06F0 + static_cast<std::uint32_t>('0');
    } else if (cp >= 0x0660 && cp <= 0x0669) {
      cp = cp - 0x0660 + static_cast<std::uint32_t>('0');
    } else if (cp >= 'A' && cp <= 'Z') {
      cp = cp - static_cast<std::uint32_t>('A') + static_cast<std::uint32_t>('a');
    }
    if (cp == ' ' || cp == '\t' || cp == '\n' || cp == '\r' || cp == 0x00A0) {
      pending_space = !out.empty();
      continue;
    }
    if (pending_space) {
      out.push_back(' ');
      pending_space = false;
    }
    out.append(utf8_codepoint(cp));
  }
  return out;
}

std::vector<std::string> search_query_tokens(std::string_view query) {
  const std::string normalized = normalize_search_text(query);
  std::vector<std::string> tokens;
  std::size_t start = 0;
  while (start < normalized.size()) {
    const std::size_t space = normalized.find(' ', start);
    const std::size_t end = space == std::string::npos ? normalized.size() : space;
    if (end > start) {
      tokens.push_back(normalized.substr(start, end - start));
    }
    if (space == std::string::npos) {
      break;
    }
    start = space + 1;
  }
  return tokens;
}

bool search_tokens_match(std::string_view normalized_haystack,
                         const std::vector<std::string>& tokens) {
  if (tokens.empty()) {
    return false;
  }
  for (const std::string& token : tokens) {
    if (normalized_haystack.find(token) == std::string_view::npos) {
      return false;
    }
  }
  return true;
}

const char* search_page_name_key(SettingsPage page) {
  switch (page) {
    case SettingsPage::General:
      return "nav.clock";
    case SettingsPage::Appearance:
      return "nav.appearance";
    case SettingsPage::DateTime:
      return "nav.date";
    case SettingsPage::Displays:
      return "window.tab.displays";
    case SettingsPage::Behaviour:
      return "window.tab.behaviour";
    case SettingsPage::Shortcuts:
      return "system.tab.shortcuts";
    case SettingsPage::Startup:
      return "system.tab.startup";
    case SettingsPage::Backup:
      return "system.tab.backup";
    case SettingsPage::Language:
      return "system.tab.language";
    case SettingsPage::About:
      return "system.tab.about";
    default:
      return "nav.clock";
  }
}

}  // namespace desktop_clock::ui
