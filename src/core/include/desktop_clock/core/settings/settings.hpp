#pragma once

#include <optional>
#include <string>
#include <vector>

#include "desktop_clock/core/formatting/numeral_converter.hpp"
#include "desktop_clock/core/settings/appearance_preset.hpp"
#include "desktop_clock/core/settings/enums.hpp"

namespace desktop_clock::core::settings {

struct ClockSettings {
  bool show_clock = true;
  bool use_24_hour = true;
  bool show_seconds = true;
  bool colon_blink = false;
  TimeDesignatorMode designator = TimeDesignatorMode::None;
  formatting::NumeralSystem numerals = formatting::NumeralSystem::Latin;
  std::string font_family = "Segoe UI Variable Display";
  double font_size = 64.0;
  int font_weight = 700;
  std::string color = "#FFFFFFFF";
  TextAlignment alignment = TextAlignment::Center;
  bool italic = false;
  bool strikeout = false;
};

struct PersianDateSettings {
  bool visible = true;
  PersianDateFormat format = PersianDateFormat::WeekdayDayMonthYear;
  formatting::NumeralSystem numerals = formatting::NumeralSystem::Persian;
  std::string font_family = "Segoe UI";
  double font_size = 20.0;
  int font_weight = 600;
  std::string color = "#FFE8E8E8";
};

struct GregorianDateSettings {
  bool visible = true;
  GregorianDateFormat format = GregorianDateFormat::WeekdayMonthDayYear;
  formatting::NumeralSystem numerals = formatting::NumeralSystem::Latin;
  std::string font_family = "Segoe UI";
  double font_size = 18.0;
  int font_weight = 400;
  std::string color = "#FFB4B4B4";
};

struct DateSettings {
  PersianDateSettings persian;
  GregorianDateSettings gregorian;
  StackOrder order = StackOrder::TimeFirst;
};

struct AppearanceSettings {
  BackgroundMode background_mode = BackgroundMode::SemiTransparent;
  std::string background_color = "#FF101114";
  int background_opacity = 70;
  int window_opacity = 100;
  int corner_radius = 18;
  bool show_border = false;
  std::string border_color = "#33FFFFFF";
  int border_thickness = 1;
  int padding = 24;
  double line_gap = 6.0;
  TextStyle text_style = TextStyle::Shadow;
  int shadow_opacity = 55;
  int card_shadow = 0;
  int min_width = 0;
  int min_height = 0;
  bool fixed_size = true;
};

struct WindowSettings {
  bool always_on_top = true;
  bool click_through = false;
  bool position_locked = false;
  bool visible = true;
  bool hide_from_task_switcher = true;
  bool auto_hide_enabled = false;
  std::vector<std::string> hidden_for_processes;
  int auto_hide_delay_seconds = 1;
};

struct MonitorSettings {
  MonitorTarget target = MonitorTarget::Automatic;
  std::optional<std::string> target_device_name;
  std::optional<std::string> target_friendly_name;
  std::optional<int> x;
  std::optional<int> y;
  int default_margin_right = 48;
  int default_margin_top = 48;
  bool keep_on_screen = true;
};

struct HotkeySettings {
  bool enabled = false;
  int modifiers = 0;
  int virtual_key = 0;
  std::optional<std::string> display;

  bool is_empty() const noexcept { return virtual_key == 0; }
};

struct HotkeyBindings {
  HotkeySettings show_hide = {true, 6, 0x48, std::string("Ctrl+Alt+H")};
  HotkeySettings toggle_click_through;
  HotkeySettings open_settings;
};

struct StartupSettings {
  bool run_at_windows_startup = false;
  int startup_delay_seconds = 3;
  bool raise_over_fullscreen = true;
};

struct AppSettings {
  static constexpr int kCurrentSchemaVersion = 2;

  int schema_version = kCurrentSchemaVersion;
  std::optional<std::string> active_preset;
  std::optional<std::string> last_saved_utc;

  ClockSettings clock;
  DateSettings dates;
  AppearanceSettings appearance;
  WindowSettings window;
  MonitorSettings monitor;
  HotkeyBindings hotkeys;
  StartupSettings startup;
  std::vector<AppearancePreset> presets;
};

struct NamedHotkey {
  const char* name;
  const HotkeySettings* hotkey;
};

inline std::vector<NamedHotkey> all_hotkeys(const AppSettings& settings) {
  return {
      {"Show / hide clock", &settings.hotkeys.show_hide},
      {"Toggle click-through", &settings.hotkeys.toggle_click_through},
      {"Open settings", &settings.hotkeys.open_settings},
  };
}

}  // namespace desktop_clock::core::settings
