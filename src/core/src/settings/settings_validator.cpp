#include "desktop_clock/core/settings/settings_validator.hpp"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <string>
#include <unordered_map>
#include <unordered_set>

#include "desktop_clock/core/settings/color_util.hpp"
#include "desktop_clock/core/settings/default_settings.hpp"
#include "internal/text_utils.hpp"

namespace desktop_clock::core::settings {
namespace {

std::string format_number(double value) {
  if (std::isnan(value)) {
    return "NaN";
  }
  if (std::isinf(value)) {
    return value < 0 ? "-Infinity" : "Infinity";
  }
  // Plain digits for integral values in the ranges settings use (no "1e+05").
  if (std::trunc(value) == value && std::abs(value) < 1e15) {
    if (value == 0.0) {
      return "0";
    }
    return std::to_string(static_cast<long long>(value));
  }
  char buffer[64] = {};
  const auto result = std::to_chars(std::begin(buffer), std::end(buffer), value);
  if (result.ec != std::errc()) {
    return std::to_string(value);
  }
  return std::string(buffer, result.ptr);
}

template <typename E>
void normalize_enum(E& value, E fallback, std::vector<std::string>& notes,
                    const std::string& label) {
  if (!is_defined_enum(value)) {
    notes.push_back(label + " " + enum_to_string(value) + " is not recognised; using " +
                    enum_to_string(fallback) + ".");
    value = fallback;
  }
}

std::string normalize_color(const std::string& value, const std::string& fallback,
                            std::vector<std::string>& notes, const std::string& label) {
  const auto parsed = try_parse_color(value);
  if (parsed.has_value()) {
    return color_to_hex(*parsed);
  }
  notes.push_back(label + " \"" + value + "\" is not a valid colour; using " + fallback +
                  ".");
  return fallback;
}

std::string normalize_font_name(const std::string& value, const std::string& fallback,
                                std::vector<std::string>& notes,
                                const std::string& label) {
  const std::string_view trimmed = detail::trim_ascii(value);
  if (!trimmed.empty() && trimmed.size() <= 128) {
    return std::string(trimmed);
  }
  notes.push_back(label + " was empty; using " + fallback + ".");
  return fallback;
}

int clamp_weight(int weight, std::vector<std::string>& notes, const std::string& label) {
  const int clamped = std::clamp(weight, 1, 999);
  if (clamped != weight) {
    notes.push_back(label + " " + std::to_string(weight) + " out of range; using " +
                    std::to_string(clamped) + ".");
  }
  return clamped;
}

double clamp_size(double size, double fallback, std::vector<std::string>& notes,
                  const std::string& label) {
  if (!std::isfinite(size) || size < kMinFontSize || size > kMaxFontSize) {
    notes.push_back(label + " " + format_number(size) + " out of range; using " +
                    format_number(fallback) + ".");
    return fallback;
  }
  return size;
}

int clamp_int(int value, int min, int max, int /*fallback*/, std::vector<std::string>& notes,
              const std::string& label, bool only_if_out_of_range = false) {
  if (value < min || value > max) {
    const int clamped = std::clamp(value, min, max);
    notes.push_back(label + " " + std::to_string(value) + " out of range; " +
                    (only_if_out_of_range ? "clamped to " : "using ") +
                    std::to_string(clamped) + ".");
    return clamped;
  }
  return value;
}

double clamp_double(double value, double min, double max, double fallback,
                    std::vector<std::string>& notes, const std::string& label,
                    bool only_if_out_of_range = false) {
  if (!std::isfinite(value) || value < min || value > max) {
    const double clamped = std::isfinite(value) ? std::clamp(value, min, max) : fallback;
    notes.push_back(label + " " + format_number(value) + " out of range; " +
                    (only_if_out_of_range ? "clamped to " : "using ") +
                    format_number(clamped) + ".");
    return clamped;
  }
  return value;
}

void normalize_hotkey(HotkeySettings& hotkey, std::vector<std::string>& notes,
                      const std::string& label) {
  hotkey.modifiers &= 0x0F;
  if (hotkey.virtual_key < 0 || hotkey.virtual_key > 0xFF) {
    notes.push_back(label + " has an invalid key code; it has been cleared.");
    hotkey.virtual_key = 0;
    hotkey.modifiers = 0;
  }
  if (hotkey.virtual_key == 0) {
    hotkey.enabled = false;
    hotkey.display.reset();
  }
}

void normalize_preset(AppearancePreset& preset, std::vector<std::string>& notes) {
  const std::string label = "Preset \"" + preset.name + "\"";
  preset.name = std::string(detail::trim_ascii(preset.name));

  preset.background_color =
      normalize_color(preset.background_color, "#FF16181D", notes, label + " background");
  preset.border_color =
      normalize_color(preset.border_color, "#33FFFFFF", notes, label + " border");
  preset.clock_color =
      normalize_color(preset.clock_color, "#FFFFFFFF", notes, label + " clock colour");
  preset.persian_date_color =
      normalize_color(preset.persian_date_color, "#FFE9E9E9", notes, label + " Persian colour");
  preset.gregorian_date_color = normalize_color(preset.gregorian_date_color, "#FFB8BCC6", notes,
                                                label + " Gregorian colour");
  preset.background_opacity =
      clamp_int(preset.background_opacity, kMinBackgroundOpacity, kMaxBackgroundOpacity, 72,
                notes, label + " opacity");
  preset.corner_radius =
      clamp_int(preset.corner_radius, kMinCornerRadius, kMaxCornerRadius, 18, notes,
                label + " corner radius", true);
  preset.border_thickness =
      clamp_int(preset.border_thickness, kMinBorderThickness, kMaxBorderThickness, 1, notes,
                label + " border thickness", true);
  preset.padding = clamp_int(preset.padding, kMinPadding, kMaxPadding, 24, notes,
                             label + " padding", true);
  preset.line_gap = clamp_double(preset.line_gap, kMinLineGap, kMaxLineGap, 6, notes,
                                 label + " line gap", true);
  preset.shadow_opacity =
      clamp_int(preset.shadow_opacity, kMinShadowOpacity, kMaxShadowOpacity, 55, notes,
                label + " shadow opacity", true);
  preset.card_shadow = clamp_int(preset.card_shadow, kMinCardShadow, kMaxCardShadow, 0, notes,
                                 label + " card shadow", true);
  normalize_enum(preset.background_mode, BackgroundMode::SemiTransparent, notes,
                 label + " background mode");
  normalize_enum(preset.text_style, TextStyle::Shadow, notes, label + " text style");
  normalize_enum(preset.clock_alignment, TextAlignment::Center, notes,
                 label + " clock alignment");
  preset.clock_font_family = normalize_font_name(preset.clock_font_family,
                                                 "Segoe UI Variable Display", notes,
                                                 label + " clock font");
  preset.date_font_family =
      normalize_font_name(preset.date_font_family, "Segoe UI", notes, label + " date font");
  const std::string persian_date_font =
      (preset.persian_font_family.has_value() &&
       !detail::is_blank_ascii(*preset.persian_font_family))
          ? *preset.persian_font_family
          : preset.date_font_family;
  const std::string gregorian_date_font =
      (preset.gregorian_font_family.has_value() &&
       !detail::is_blank_ascii(*preset.gregorian_font_family))
          ? *preset.gregorian_font_family
          : preset.date_font_family;
  preset.persian_font_family = normalize_font_name(persian_date_font, "Segoe UI", notes,
                                                   label + " Persian date font");
  preset.gregorian_font_family = normalize_font_name(gregorian_date_font, "Segoe UI", notes,
                                                     label + " Gregorian date font");
  preset.clock_font_size =
      clamp_size(preset.clock_font_size, 66, notes, label + " clock size");
  preset.persian_font_size =
      clamp_size(preset.persian_font_size, 20, notes, label + " Persian size");
  preset.gregorian_font_size =
      clamp_size(preset.gregorian_font_size, 18, notes, label + " Gregorian size");
  preset.font_weights.clock = clamp_weight(preset.font_weights.clock, notes,
                                           label + " clock font weight");
  preset.font_weights.persian = clamp_weight(preset.font_weights.persian, notes,
                                             label + " Persian font weight");
  preset.font_weights.gregorian = clamp_weight(preset.font_weights.gregorian, notes,
                                               label + " Gregorian font weight");
}

std::vector<AppearancePreset> normalize_presets(const std::vector<AppearancePreset>& supplied,
                                                std::vector<std::string>& notes) {
  const std::vector<AppearancePreset> built_ins = create_built_in_presets();
  std::vector<AppearancePreset> result;
  std::vector<bool> consumed(supplied.size(), false);

  for (const AppearancePreset& built_in : built_ins) {
    int match_index = -1;
    for (std::size_t i = 0; i < supplied.size(); ++i) {
      if (detail::equals_ignore_ascii_case(supplied[i].name, built_in.name)) {
        match_index = static_cast<int>(i);
        break;
      }
    }
    if (match_index < 0) {
      result.push_back(built_in);
      continue;
    }
    consumed[static_cast<std::size_t>(match_index)] = true;
    AppearancePreset match = supplied[static_cast<std::size_t>(match_index)];
    match.is_built_in = true;
    normalize_preset(match, notes);
    result.push_back(match);
  }

  std::vector<std::string> seen_names;
  for (const AppearancePreset& preset : result) {
    seen_names.push_back(preset.name);
  }

  for (std::size_t i = 0; i < supplied.size(); ++i) {
    if (consumed[i] || detail::is_blank_ascii(supplied[i].name)) {
      continue;
    }
    AppearancePreset preset = supplied[i];
    const std::string name(detail::trim_ascii(preset.name));
    bool duplicate = false;
    for (const std::string& seen : seen_names) {
      if (detail::equals_ignore_ascii_case(seen, name)) {
        duplicate = true;
        break;
      }
    }
    if (duplicate) {
      notes.push_back("Duplicate preset \"" + name + "\" ignored.");
      continue;
    }
    seen_names.push_back(name);
    preset.name = name;
    preset.is_built_in = false;
    normalize_preset(preset, notes);
    result.push_back(preset);
  }

  return result;
}

}  // namespace

std::vector<std::string> normalize_settings(AppSettings& settings) {
  std::vector<std::string> notes;

  if (settings.schema_version <= 0 ||
      settings.schema_version > AppSettings::kCurrentSchemaVersion) {
    notes.push_back("Schema version " + std::to_string(settings.schema_version) +
                    " is not recognised; using version " +
                    std::to_string(AppSettings::kCurrentSchemaVersion) + ".");
    settings.schema_version = AppSettings::kCurrentSchemaVersion;
  }

  auto& clock = settings.clock;
  clock.font_family =
      normalize_font_name(clock.font_family, "Segoe UI Variable Display", notes, "Clock font");
  clock.font_size = clamp_size(clock.font_size, 64, notes, "Clock font size");
  clock.font_weight = clamp_weight(clock.font_weight, notes, "Clock font weight");
  clock.color = normalize_color(clock.color, "#FFFFFFFF", notes, "Clock colour");
  normalize_enum(clock.alignment, TextAlignment::Center, notes, "Clock alignment");
  normalize_enum(clock.designator, TimeDesignatorMode::None, notes, "Clock designator");
  normalize_enum(clock.numerals, formatting::NumeralSystem::Latin, notes, "Clock numerals");

  auto& persian = settings.dates.persian;
  persian.font_family =
      normalize_font_name(persian.font_family, "Segoe UI", notes, "Persian date font");
  persian.font_size = clamp_size(persian.font_size, 20, notes, "Persian date font size");
  persian.font_weight = clamp_weight(persian.font_weight, notes, "Persian date font weight");
  persian.color = normalize_color(persian.color, "#FFE9E9E9", notes, "Persian date colour");
  normalize_enum(persian.format, PersianDateFormat::WeekdayDayMonthYear, notes,
                 "Persian date format");
  normalize_enum(persian.numerals, formatting::NumeralSystem::Persian, notes,
                 "Persian date numerals");

  auto& gregorian = settings.dates.gregorian;
  gregorian.font_family =
      normalize_font_name(gregorian.font_family, "Segoe UI", notes, "Gregorian date font");
  gregorian.font_size = clamp_size(gregorian.font_size, 18, notes, "Gregorian date font size");
  gregorian.font_weight =
      clamp_weight(gregorian.font_weight, notes, "Gregorian date font weight");
  gregorian.color =
      normalize_color(gregorian.color, "#FFB8BCC6", notes, "Gregorian date colour");
  normalize_enum(gregorian.format, GregorianDateFormat::WeekdayMonthDayYear, notes,
                 "Gregorian date format");
  normalize_enum(gregorian.numerals, formatting::NumeralSystem::Latin, notes,
                 "Gregorian date numerals");
  normalize_enum(settings.dates.order, StackOrder::TimeFirst, notes, "Line order");

  auto& appearance = settings.appearance;
  appearance.background_color =
      normalize_color(appearance.background_color, "#FF16181D", notes, "Background colour");
  appearance.background_opacity =
      clamp_int(appearance.background_opacity, kMinBackgroundOpacity, kMaxBackgroundOpacity, 72,
                notes, "Background opacity", true);
  appearance.window_opacity =
      clamp_int(appearance.window_opacity, kMinWindowOpacity, kMaxWindowOpacity, 100, notes,
                "Window opacity", true);
  appearance.corner_radius =
      clamp_int(appearance.corner_radius, kMinCornerRadius, kMaxCornerRadius, 18, notes,
                "Corner radius", true);
  appearance.border_color =
      normalize_color(appearance.border_color, "#33FFFFFF", notes, "Border colour");
  appearance.border_thickness =
      clamp_int(appearance.border_thickness, kMinBorderThickness, kMaxBorderThickness, 1, notes,
                "Border thickness", true);
  appearance.padding =
      clamp_int(appearance.padding, kMinPadding, kMaxPadding, 24, notes, "Padding", true);
  appearance.line_gap =
      clamp_double(appearance.line_gap, kMinLineGap, kMaxLineGap, 6, notes, "Line gap", true);
  appearance.shadow_opacity =
      clamp_int(appearance.shadow_opacity, kMinShadowOpacity, kMaxShadowOpacity, 55, notes,
                "Shadow opacity", true);
  appearance.card_shadow =
      clamp_int(appearance.card_shadow, kMinCardShadow, kMaxCardShadow, 0, notes,
                "Card shadow", true);
  appearance.min_width =
      clamp_int(appearance.min_width, 0, 4000, 0, notes, "Minimum width", true);
  appearance.min_height =
      clamp_int(appearance.min_height, 0, 4000, 0, notes, "Minimum height", true);
  normalize_enum(appearance.background_mode, BackgroundMode::SemiTransparent, notes,
                 "Background mode");
  normalize_enum(appearance.text_style, TextStyle::Shadow, notes, "Text style");
  if (appearance.background_mode == BackgroundMode::Transparent && appearance.show_border &&
      appearance.border_thickness == 0) {
    appearance.show_border = false;
  }

  auto& window = settings.window;
  window.auto_hide_delay_seconds =
      clamp_int(window.auto_hide_delay_seconds, kMinAutoHideDelaySeconds,
                kMaxAutoHideDelaySeconds, 1, notes, "Auto-hide delay", true);
  {
    std::vector<std::string> cleaned;
    std::unordered_set<std::string> seen;
    for (const std::string& name : window.hidden_for_processes) {
      if (detail::is_blank_ascii(name)) {
        continue;
      }
      std::string lower = detail::ascii_lower(detail::trim_ascii(name));
      if (seen.insert(lower).second) {
        cleaned.push_back(lower);
        if (cleaned.size() == 64) {
          break;
        }
      }
    }
    window.hidden_for_processes = std::move(cleaned);
  }

  auto& monitor = settings.monitor;
  normalize_enum(monitor.target, MonitorTarget::Automatic, notes, "Monitor target");
  monitor.default_margin_right =
      clamp_int(monitor.default_margin_right, kMinMargin, kMaxMargin, 48, notes, "Right margin",
                true);
  monitor.default_margin_top =
      clamp_int(monitor.default_margin_top, kMinMargin, kMaxMargin, 48, notes, "Top margin",
                true);
  if (monitor.target == MonitorTarget::Specific &&
      (!monitor.target_device_name.has_value() ||
       detail::is_blank_ascii(*monitor.target_device_name))) {
    notes.push_back(
        "A specific monitor was selected but none was remembered; falling back to automatic "
        "placement.");
    monitor.target = MonitorTarget::Automatic;
  }

  normalize_hotkey(settings.hotkeys.show_hide, notes, "Show / hide hotkey");
  normalize_hotkey(settings.hotkeys.toggle_click_through, notes, "Click-through hotkey");
  normalize_hotkey(settings.hotkeys.open_settings, notes, "Settings hotkey");

  auto& startup = settings.startup;
  startup.startup_delay_seconds =
      clamp_int(startup.startup_delay_seconds, kMinStartupDelaySeconds,
                kMaxStartupDelaySeconds, 3, notes, "Startup delay", true);

  settings.presets = normalize_presets(settings.presets, notes);
  return notes;
}

std::vector<std::string> find_hotkey_conflicts(const AppSettings& settings) {
  std::vector<std::string> conflicts;
  std::unordered_map<int, std::string> seen;

  for (const NamedHotkey& entry : all_hotkeys(settings)) {
    const HotkeySettings& hotkey = *entry.hotkey;
    if (!hotkey.enabled || hotkey.is_empty()) {
      continue;
    }
    const int key = (hotkey.modifiers << 8) | (hotkey.virtual_key & 0xFF);
    const auto found = seen.find(key);
    if (found != seen.end()) {
      conflicts.push_back(std::string(entry.name) + " uses the same key combination as " +
                          found->second + ".");
    } else {
      seen.emplace(key, entry.name);
    }
  }
  return conflicts;
}

}  // namespace desktop_clock::core::settings
