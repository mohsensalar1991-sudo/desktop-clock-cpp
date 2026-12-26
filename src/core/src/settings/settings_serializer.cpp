#include "desktop_clock/core/settings/settings_serializer.hpp"

#include <cctype>
#include <cmath>
#include <stdexcept>
#include <string>

#include "internal/json.hpp"

namespace desktop_clock::core::settings {
namespace {

using detail::JsonParseOptions;
using detail::JsonValue;
using detail::JsonWriter;

// ---------------------------------------------------------------------------
// Writing
// ---------------------------------------------------------------------------

void write_preset(JsonWriter& writer, const AppearancePreset& preset) {
  writer.begin_object();
  writer.key("name");
  writer.string_value(preset.name);
  writer.key("isBuiltIn");
  writer.bool_value(preset.is_built_in);
  writer.key("backgroundMode");
  writer.string_value(enum_to_string(preset.background_mode));
  writer.key("backgroundColor");
  writer.string_value(preset.background_color);
  writer.key("backgroundOpacity");
  writer.int_value(preset.background_opacity);
  writer.key("cornerRadius");
  writer.int_value(preset.corner_radius);
  writer.key("showBorder");
  writer.bool_value(preset.show_border);
  writer.key("borderColor");
  writer.string_value(preset.border_color);
  writer.key("borderThickness");
  writer.int_value(preset.border_thickness);
  writer.key("padding");
  writer.int_value(preset.padding);
  writer.key("lineGap");
  writer.double_value(preset.line_gap);
  writer.key("textStyle");
  writer.string_value(enum_to_string(preset.text_style));
  writer.key("shadowOpacity");
  writer.int_value(preset.shadow_opacity);
  writer.key("cardShadow");
  writer.int_value(preset.card_shadow);
  writer.key("clockAlignment");
  writer.string_value(enum_to_string(preset.clock_alignment));
  writer.key("clockColor");
  writer.string_value(preset.clock_color);
  writer.key("persianDateColor");
  writer.string_value(preset.persian_date_color);
  writer.key("gregorianDateColor");
  writer.string_value(preset.gregorian_date_color);
  writer.key("clockFontFamily");
  writer.string_value(preset.clock_font_family);
  writer.key("dateFontFamily");
  writer.string_value(preset.date_font_family);
  if (preset.persian_font_family.has_value()) {
    writer.key("persianFontFamily");
    writer.string_value(*preset.persian_font_family);
  }
  if (preset.gregorian_font_family.has_value()) {
    writer.key("gregorianFontFamily");
    writer.string_value(*preset.gregorian_font_family);
  }
  writer.key("clockFontSize");
  writer.double_value(preset.clock_font_size);
  writer.key("persianFontSize");
  writer.double_value(preset.persian_font_size);
  writer.key("gregorianFontSize");
  writer.double_value(preset.gregorian_font_size);
  writer.key("fontWeights");
  writer.begin_object();
  writer.key("clock");
  writer.int_value(preset.font_weights.clock);
  writer.key("persian");
  writer.int_value(preset.font_weights.persian);
  writer.key("gregorian");
  writer.int_value(preset.font_weights.gregorian);
  writer.end_object();
  writer.end_object();
}

void write_hotkey(JsonWriter& writer, const HotkeySettings& hotkey) {
  writer.begin_object();
  writer.key("enabled");
  writer.bool_value(hotkey.enabled);
  writer.key("modifiers");
  writer.int_value(hotkey.modifiers);
  writer.key("virtualKey");
  writer.int_value(hotkey.virtual_key);
  if (hotkey.display.has_value()) {
    writer.key("display");
    writer.string_value(*hotkey.display);
  }
  writer.key("isEmpty");
  writer.bool_value(hotkey.is_empty());
  writer.end_object();
}

// ---------------------------------------------------------------------------
// Reading helpers
// ---------------------------------------------------------------------------

struct StrictMismatch {};

struct TolerantReadError {};

std::string join_path(std::string_view path, std::string_view name) {
  if (path.empty()) {
    return std::string(name);
  }
  return std::string(path) + "." + std::string(name);
}

bool is_bool(const JsonValue& value) {
  return value.kind == JsonValue::Kind::Boolean;
}

bool is_valid_iso_timestamp(std::string_view text) {
  // YYYY-MM-DD or YYYY-MM-DDTHH:MM[:SS[.fff...]][Z|±HH:MM]
  if (text.size() < 10) {
    return false;
  }
  auto digits = [&text](std::size_t pos, std::size_t count) {
    if (pos + count > text.size()) {
      return false;
    }
    for (std::size_t i = 0; i < count; ++i) {
      const char c = text[pos + i];
      if (c < '0' || c > '9') {
        return false;
      }
    }
    return true;
  };
  if (!digits(0, 4) || text[4] != '-' || !digits(5, 2) || text[7] != '-' || !digits(8, 2)) {
    return false;
  }
  if (text.size() == 10) {
    return true;
  }
  if (text[10] != 'T' && text[10] != 't' && text[10] != ' ') {
    return false;
  }
  if (!digits(11, 2) || text[13] != ':' || !digits(14, 2)) {
    return false;
  }
  std::size_t pos = 16;
  if (pos < text.size() && text[pos] == ':') {
    if (!digits(pos + 1, 2)) {
      return false;
    }
    pos += 3;
    if (pos < text.size() && text[pos] == '.') {
      ++pos;
      if (pos >= text.size() || !std::isdigit(static_cast<unsigned char>(text[pos]))) {
        return false;
      }
      while (pos < text.size() && std::isdigit(static_cast<unsigned char>(text[pos]))) {
        ++pos;
      }
    }
  }
  if (pos == text.size()) {
    return true;
  }
  if (text[pos] == 'Z' || text[pos] == 'z') {
    return pos + 1 == text.size();
  }
  if ((text[pos] == '+' || text[pos] == '-') && pos + 6 == text.size() && digits(pos + 1, 2) &&
      text[pos + 3] == ':' && digits(pos + 4, 2)) {
    return true;
  }
  return false;
}

// --- Strict reader (normal System.Text.Json behaviour) ---------------------

bool strict_bool(const JsonValue& value) {
  if (!is_bool(value)) {
    throw StrictMismatch{};
  }
  return value.boolean;
}

int strict_int(const JsonValue& value) {
  const auto parsed = value.as_int32();
  if (!parsed.has_value()) {
    throw StrictMismatch{};
  }
  return *parsed;
}

double strict_double(const JsonValue& value) {
  const auto parsed = value.as_double();
  if (!parsed.has_value()) {
    throw StrictMismatch{};
  }
  return *parsed;
}

std::string strict_string(const JsonValue& value) {
  if (value.kind == JsonValue::Kind::String) {
    return value.string;
  }
  if (value.kind == JsonValue::Kind::Null) {
    return {};
  }
  throw StrictMismatch{};
}

std::optional<std::string> strict_nullable_string(const JsonValue& value) {
  if (value.kind == JsonValue::Kind::Null) {
    return std::nullopt;
  }
  if (value.kind == JsonValue::Kind::String) {
    return value.string;
  }
  throw StrictMismatch{};
}

std::optional<int> strict_nullable_int(const JsonValue& value) {
  if (value.kind == JsonValue::Kind::Null) {
    return std::nullopt;
  }
  const auto parsed = value.as_int32();
  if (!parsed.has_value()) {
    throw StrictMismatch{};
  }
  return parsed;
}

std::optional<std::string> strict_nullable_timestamp(const JsonValue& value) {
  if (value.kind == JsonValue::Kind::Null) {
    return std::nullopt;
  }
  if (value.kind == JsonValue::Kind::String && is_valid_iso_timestamp(value.string)) {
    return value.string;
  }
  throw StrictMismatch{};
}

template <typename E>
E strict_enum(const JsonValue& value) {
  if (value.kind == JsonValue::Kind::String) {
    const auto parsed = parse_enum<E>(value.string);
    if (!parsed.has_value()) {
      throw StrictMismatch{};
    }
    return *parsed;
  }
  if (value.kind == JsonValue::Kind::Number) {
    const auto number = value.as_int32();
    if (!number.has_value()) {
      throw StrictMismatch{};
    }
    return static_cast<E>(*number);
  }
  throw StrictMismatch{};
}

template <typename T, typename ReadFn>
T strict_property(const JsonValue& parent, const char* name, T fallback, ReadFn read) {
  const JsonValue* value = parent.find(name);
  if (value == nullptr) {
    return fallback;
  }
  return read(*value);
}

HotkeySettings strict_hotkey(const JsonValue& value) {
  HotkeySettings hotkey;
  if (value.kind != JsonValue::Kind::Object) {
    throw StrictMismatch{};
  }
  hotkey.enabled = strict_property(value, "enabled", hotkey.enabled, strict_bool);
  hotkey.modifiers = strict_property(value, "modifiers", hotkey.modifiers, strict_int);
  hotkey.virtual_key =
      strict_property(value, "virtualKey", hotkey.virtual_key, strict_int);
  hotkey.display =
      strict_property(value, "display", hotkey.display, strict_nullable_string);
  return hotkey;
}

AppearancePreset strict_preset(const JsonValue& value) {
  if (value.kind != JsonValue::Kind::Object) {
    throw StrictMismatch{};
  }
  AppearancePreset preset;
  preset.name = strict_property(value, "name", preset.name, strict_string);
  preset.is_built_in = strict_property(value, "isBuiltIn", preset.is_built_in, strict_bool);
  preset.background_mode = strict_property(value, "backgroundMode", preset.background_mode,
                                           strict_enum<BackgroundMode>);
  preset.background_color =
      strict_property(value, "backgroundColor", preset.background_color, strict_string);
  preset.background_opacity =
      strict_property(value, "backgroundOpacity", preset.background_opacity, strict_int);
  preset.corner_radius =
      strict_property(value, "cornerRadius", preset.corner_radius, strict_int);
  preset.show_border = strict_property(value, "showBorder", preset.show_border, strict_bool);
  preset.border_color =
      strict_property(value, "borderColor", preset.border_color, strict_string);
  preset.border_thickness =
      strict_property(value, "borderThickness", preset.border_thickness, strict_int);
  preset.padding = strict_property(value, "padding", preset.padding, strict_int);
  preset.line_gap = strict_property(value, "lineGap", preset.line_gap, strict_double);
  preset.text_style =
      strict_property(value, "textStyle", preset.text_style, strict_enum<TextStyle>);
  preset.shadow_opacity =
      strict_property(value, "shadowOpacity", preset.shadow_opacity, strict_int);
  preset.card_shadow = strict_property(value, "cardShadow", preset.card_shadow, strict_int);
  preset.clock_alignment = strict_property(value, "clockAlignment", preset.clock_alignment,
                                           strict_enum<TextAlignment>);
  preset.clock_color = strict_property(value, "clockColor", preset.clock_color, strict_string);
  preset.persian_date_color = strict_property(value, "persianDateColor",
                                              preset.persian_date_color, strict_string);
  preset.gregorian_date_color = strict_property(value, "gregorianDateColor",
                                                preset.gregorian_date_color, strict_string);
  preset.clock_font_family =
      strict_property(value, "clockFontFamily", preset.clock_font_family, strict_string);
  preset.date_font_family =
      strict_property(value, "dateFontFamily", preset.date_font_family, strict_string);
  preset.persian_font_family = strict_property(value, "persianFontFamily",
                                                preset.persian_font_family,
                                                strict_nullable_string);
  preset.gregorian_font_family = strict_property(value, "gregorianFontFamily",
                                                  preset.gregorian_font_family,
                                                  strict_nullable_string);
  preset.clock_font_size =
      strict_property(value, "clockFontSize", preset.clock_font_size, strict_double);
  preset.persian_font_size =
      strict_property(value, "persianFontSize", preset.persian_font_size, strict_double);
  preset.gregorian_font_size =
      strict_property(value, "gregorianFontSize", preset.gregorian_font_size, strict_double);
  if (const JsonValue* weights = value.find("fontWeights")) {
    if (weights->kind == JsonValue::Kind::Null) {
      // validator replaces null with fresh defaults
    } else if (weights->kind == JsonValue::Kind::Object) {
      preset.font_weights.clock =
          strict_property(*weights, "clock", preset.font_weights.clock, strict_int);
      preset.font_weights.persian =
          strict_property(*weights, "persian", preset.font_weights.persian, strict_int);
      preset.font_weights.gregorian =
          strict_property(*weights, "gregorian", preset.font_weights.gregorian, strict_int);
    } else {
      throw StrictMismatch{};
    }
  }
  return preset;
}

AppSettings strict_read(const JsonValue& root, std::vector<std::string>& notes) {
  if (root.kind != JsonValue::Kind::Object) {
    throw std::runtime_error("The configuration root must be a JSON object.");
  }
  AppSettings settings;

  settings.schema_version =
      strict_property(root, "schemaVersion", settings.schema_version, strict_int);
  settings.active_preset =
      strict_property(root, "activePreset", settings.active_preset, strict_nullable_string);
  settings.last_saved_utc = strict_property(root, "lastSavedUtc", settings.last_saved_utc,
                                             strict_nullable_timestamp);

  if (const JsonValue* value = root.find("clock")) {
    if (value->kind == JsonValue::Kind::Object) {
      auto& clock = settings.clock;
      clock.show_clock = strict_property(*value, "showClock", clock.show_clock, strict_bool);
      clock.use_24_hour =
          strict_property(*value, "use24Hour", clock.use_24_hour, strict_bool);
      clock.show_seconds =
          strict_property(*value, "showSeconds", clock.show_seconds, strict_bool);
      clock.colon_blink =
          strict_property(*value, "colonBlink", clock.colon_blink, strict_bool);
      clock.designator = strict_property(*value, "designator", clock.designator,
                                         strict_enum<TimeDesignatorMode>);
      clock.numerals = strict_property(*value, "numerals", clock.numerals,
                                       strict_enum<formatting::NumeralSystem>);
      clock.font_family =
          strict_property(*value, "fontFamily", clock.font_family, strict_string);
      clock.font_size = strict_property(*value, "fontSize", clock.font_size, strict_double);
      clock.font_weight =
          strict_property(*value, "fontWeight", clock.font_weight, strict_int);
      clock.color = strict_property(*value, "color", clock.color, strict_string);
      clock.alignment =
          strict_property(*value, "alignment", clock.alignment, strict_enum<TextAlignment>);
      clock.italic = strict_property(*value, "italic", clock.italic, strict_bool);
      clock.strikeout = strict_property(*value, "strikeout", clock.strikeout, strict_bool);
    } else if (!value->is_null()) {
      throw StrictMismatch{};
    }
  }

  if (const JsonValue* value = root.find("dates")) {
    if (value->kind == JsonValue::Kind::Object) {
      if (const JsonValue* persian = value->find("persian")) {
        if (persian->kind == JsonValue::Kind::Object) {
          auto& date = settings.dates.persian;
          date.visible = strict_property(*persian, "visible", date.visible, strict_bool);
          date.format = strict_property(*persian, "format", date.format,
                                        strict_enum<PersianDateFormat>);
          date.numerals = strict_property(*persian, "numerals", date.numerals,
                                          strict_enum<formatting::NumeralSystem>);
          date.font_family =
              strict_property(*persian, "fontFamily", date.font_family, strict_string);
          date.font_size = strict_property(*persian, "fontSize", date.font_size, strict_double);
          date.font_weight =
              strict_property(*persian, "fontWeight", date.font_weight, strict_int);
          date.color = strict_property(*persian, "color", date.color, strict_string);
        } else if (!persian->is_null()) {
          throw StrictMismatch{};
        }
      }
      if (const JsonValue* gregorian = value->find("gregorian")) {
        if (gregorian->kind == JsonValue::Kind::Object) {
          auto& date = settings.dates.gregorian;
          date.visible = strict_property(*gregorian, "visible", date.visible, strict_bool);
          date.format = strict_property(*gregorian, "format", date.format,
                                        strict_enum<GregorianDateFormat>);
          date.numerals = strict_property(*gregorian, "numerals", date.numerals,
                                          strict_enum<formatting::NumeralSystem>);
          date.font_family =
              strict_property(*gregorian, "fontFamily", date.font_family, strict_string);
          date.font_size =
              strict_property(*gregorian, "fontSize", date.font_size, strict_double);
          date.font_weight =
              strict_property(*gregorian, "fontWeight", date.font_weight, strict_int);
          date.color = strict_property(*gregorian, "color", date.color, strict_string);
        } else if (!gregorian->is_null()) {
          throw StrictMismatch{};
        }
      }
      settings.dates.order =
          strict_property(*value, "order", settings.dates.order, strict_enum<StackOrder>);
    } else if (!value->is_null()) {
      throw StrictMismatch{};
    }
  }

  if (const JsonValue* value = root.find("appearance")) {
    if (value->kind == JsonValue::Kind::Object) {
      auto& appearance = settings.appearance;
      appearance.background_mode =
          strict_property(*value, "backgroundMode", appearance.background_mode,
                          strict_enum<BackgroundMode>);
      appearance.background_color = strict_property(*value, "backgroundColor",
                                                    appearance.background_color, strict_string);
      appearance.background_opacity = strict_property(*value, "backgroundOpacity",
                                                      appearance.background_opacity, strict_int);
      appearance.window_opacity =
          strict_property(*value, "windowOpacity", appearance.window_opacity, strict_int);
      appearance.corner_radius =
          strict_property(*value, "cornerRadius", appearance.corner_radius, strict_int);
      appearance.show_border =
          strict_property(*value, "showBorder", appearance.show_border, strict_bool);
      appearance.border_color =
          strict_property(*value, "borderColor", appearance.border_color, strict_string);
      appearance.border_thickness = strict_property(*value, "borderThickness",
                                                    appearance.border_thickness, strict_int);
      appearance.padding = strict_property(*value, "padding", appearance.padding, strict_int);
      appearance.line_gap =
          strict_property(*value, "lineGap", appearance.line_gap, strict_double);
      appearance.text_style = strict_property(*value, "textStyle", appearance.text_style,
                                              strict_enum<TextStyle>);
      appearance.shadow_opacity =
          strict_property(*value, "shadowOpacity", appearance.shadow_opacity, strict_int);
      appearance.card_shadow =
          strict_property(*value, "cardShadow", appearance.card_shadow, strict_int);
      appearance.min_width =
          strict_property(*value, "minWidth", appearance.min_width, strict_int);
      appearance.min_height =
          strict_property(*value, "minHeight", appearance.min_height, strict_int);
      appearance.fixed_size =
          strict_property(*value, "fixedSize", appearance.fixed_size, strict_bool);
    } else if (!value->is_null()) {
      throw StrictMismatch{};
    }
  }

  if (const JsonValue* value = root.find("window")) {
    if (value->kind == JsonValue::Kind::Object) {
      auto& window = settings.window;
      window.always_on_top =
          strict_property(*value, "alwaysOnTop", window.always_on_top, strict_bool);
      window.click_through =
          strict_property(*value, "clickThrough", window.click_through, strict_bool);
      window.position_locked =
          strict_property(*value, "positionLocked", window.position_locked, strict_bool);
      window.visible = strict_property(*value, "visible", window.visible, strict_bool);
      window.hide_from_task_switcher = strict_property(
          *value, "hideFromTaskSwitcher", window.hide_from_task_switcher, strict_bool);
      window.auto_hide_enabled =
          strict_property(*value, "autoHideEnabled", window.auto_hide_enabled, strict_bool);
      window.auto_hide_delay_seconds = strict_property(
          *value, "autoHideDelaySeconds", window.auto_hide_delay_seconds, strict_int);
      if (const JsonValue* processes = value->find("hiddenForProcesses")) {
        if (processes->kind == JsonValue::Kind::Array) {
          std::vector<std::string> items;
          for (const JsonValue& item : processes->array) {
            if (item.kind == JsonValue::Kind::String) {
              items.push_back(item.string);
            } else if (item.kind == JsonValue::Kind::Null) {
              items.emplace_back();
            } else {
              throw StrictMismatch{};
            }
          }
          window.hidden_for_processes = std::move(items);
        } else if (!processes->is_null()) {
          throw StrictMismatch{};
        }
      }
    } else if (!value->is_null()) {
      throw StrictMismatch{};
    }
  }

  if (const JsonValue* value = root.find("monitor")) {
    if (value->kind == JsonValue::Kind::Object) {
      auto& monitor = settings.monitor;
      monitor.target =
          strict_property(*value, "target", monitor.target, strict_enum<MonitorTarget>);
      monitor.target_device_name = strict_property(*value, "targetDeviceName",
                                                   monitor.target_device_name,
                                                   strict_nullable_string);
      monitor.target_friendly_name = strict_property(*value, "targetFriendlyName",
                                                     monitor.target_friendly_name,
                                                     strict_nullable_string);
      monitor.x = strict_property(*value, "x", monitor.x, strict_nullable_int);
      monitor.y = strict_property(*value, "y", monitor.y, strict_nullable_int);
      monitor.default_margin_right = strict_property(*value, "defaultMarginRight",
                                                     monitor.default_margin_right, strict_int);
      monitor.default_margin_top = strict_property(*value, "defaultMarginTop",
                                                   monitor.default_margin_top, strict_int);
      monitor.keep_on_screen =
          strict_property(*value, "keepOnScreen", monitor.keep_on_screen, strict_bool);
    } else if (!value->is_null()) {
      throw StrictMismatch{};
    }
  }

  if (const JsonValue* value = root.find("hotkeys")) {
    if (value->kind == JsonValue::Kind::Object) {
      auto read_binding = [&](const char* key, HotkeySettings& target,
                              const char* note_text) {
        if (const JsonValue* binding = value->find(key)) {
          if (binding->is_null()) {
            target = HotkeySettings{};
            notes.push_back(note_text);
          } else {
            target = strict_hotkey(*binding);
          }
        }
      };
      read_binding("showHide", settings.hotkeys.show_hide,
                   "The show / hide hotkey was missing; a cleared one was used.");
      read_binding("toggleClickThrough", settings.hotkeys.toggle_click_through,
                   "The click-through hotkey was missing; a cleared one was used.");
      read_binding("openSettings", settings.hotkeys.open_settings,
                   "The settings hotkey was missing; a cleared one was used.");
    } else if (!value->is_null()) {
      throw StrictMismatch{};
    }
  }

  if (const JsonValue* value = root.find("startup")) {
    if (value->kind == JsonValue::Kind::Object) {
      auto& startup = settings.startup;
      startup.run_at_windows_startup = strict_property(
          *value, "runAtWindowsStartup", startup.run_at_windows_startup, strict_bool);
      startup.startup_delay_seconds = strict_property(
          *value, "startupDelaySeconds", startup.startup_delay_seconds, strict_int);
      startup.raise_over_fullscreen =
          strict_property(*value, "raiseOverFullscreen", startup.raise_over_fullscreen,
                          strict_bool);
    } else if (!value->is_null()) {
      throw StrictMismatch{};
    }
  }

  if (const JsonValue* value = root.find("presets")) {
    if (value->kind == JsonValue::Kind::Array) {
      for (const JsonValue& item : value->array) {
        if (item.is_null()) {
          notes.push_back("A null preset entry was ignored.");
        } else {
          settings.presets.push_back(strict_preset(item));
        }
      }
    } else if (!value->is_null()) {
      throw StrictMismatch{};
    }
  }

  return settings;
}

// --- Tolerant reader --------------------------------------------------------

bool tolerant_bool(const JsonValue& value) {
  if (value.kind == JsonValue::Kind::Boolean) {
    return value.boolean;
  }
  throw TolerantReadError{};
}

int tolerant_int(const JsonValue& value) {
  const auto parsed = value.as_int32();
  if (!parsed.has_value()) {
    throw TolerantReadError{};
  }
  return *parsed;
}

std::optional<int> tolerant_nullable_int(const JsonValue& value) {
  if (value.kind == JsonValue::Kind::Null) {
    return std::nullopt;
  }
  return tolerant_int(value);
}

double tolerant_double(const JsonValue& value) {
  const auto parsed = value.as_double();
  if (!parsed.has_value()) {
    throw TolerantReadError{};
  }
  return *parsed;
}

std::string tolerant_string(const JsonValue& value) {
  if (value.kind == JsonValue::Kind::String) {
    return value.string;
  }
  throw TolerantReadError{};
}

std::optional<std::string> tolerant_nullable_string(const JsonValue& value) {
  if (value.kind == JsonValue::Kind::Null) {
    return std::nullopt;
  }
  if (value.kind == JsonValue::Kind::String) {
    return value.string;
  }
  throw TolerantReadError{};
}

std::optional<std::string> tolerant_nullable_timestamp(const JsonValue& value) {
  if (value.kind == JsonValue::Kind::Null) {
    return std::nullopt;
  }
  if (value.kind == JsonValue::Kind::String && is_valid_iso_timestamp(value.string)) {
    return value.string;
  }
  throw TolerantReadError{};
}

template <typename E>
E tolerant_enum(const JsonValue& value) {
  if (value.kind == JsonValue::Kind::String) {
    const auto parsed = parse_enum<E>(value.string);
    if (parsed.has_value()) {
      return *parsed;
    }
    throw TolerantReadError{};
  }
  if (value.kind == JsonValue::Kind::Number) {
    const auto number = value.as_int32();
    if (number.has_value()) {
      const E result = static_cast<E>(*number);
      if (is_defined_enum(result)) {
        return result;
      }
    }
  }
  throw TolerantReadError{};
}

template <typename T, typename ReadFn>
T tolerant_read_value(const JsonValue& parent, const char* name, std::string_view path,
                      T fallback, ReadFn read, std::vector<std::string>& notes) {
  const JsonValue* value = parent.find(name);
  if (value == nullptr) {
    return fallback;
  }
  try {
    return read(*value);
  } catch (const TolerantReadError&) {
    notes.push_back("The value of " + join_path(path, name) +
                    " could not be read and was ignored.");
    return fallback;
  }
}

template <typename Callback>
void tolerant_read_object(const JsonValue& parent, const char* name, std::string_view path,
                          Callback read, std::vector<std::string>& notes) {
  const JsonValue* value = parent.find(name);
  if (value == nullptr) {
    return;
  }
  const std::string full_path = join_path(path, name);
  if (!value->is_object()) {
    notes.push_back("The value of " + full_path + " is not an object and was ignored.");
    return;
  }
  read(*value, full_path);
}

void tolerant_read_string_list(const JsonValue& parent, const char* name,
                               std::string_view path, std::vector<std::string>& target,
                               std::vector<std::string>& notes) {
  const JsonValue* value = parent.find(name);
  if (value == nullptr) {
    return;
  }
  const std::string full_path = join_path(path, name);
  if (!value->is_array()) {
    notes.push_back("The value of " + full_path + " is not an array and was ignored.");
    return;
  }
  std::vector<std::string> items;
  int index = 0;
  for (const JsonValue& item : value->array) {
    if (item.is_string()) {
      items.push_back(item.string);
    } else {
      notes.push_back("The value of " + full_path + "[" + std::to_string(index) +
                      "] is not a string and was ignored.");
    }
    ++index;
  }
  target = std::move(items);
}

HotkeySettings tolerant_hotkey_binding(const JsonValue& parent, const char* name,
                                       std::string_view path, const HotkeySettings& fallback,
                                       std::vector<std::string>& notes) {
  const JsonValue* element = parent.find(name);
  if (element == nullptr) {
    return fallback;
  }
  const std::string full_path = join_path(path, name);
  if (element->is_null()) {
    notes.push_back("The value of " + full_path + " is null; the shortcut was cleared.");
    return HotkeySettings{};
  }
  if (!element->is_object()) {
    notes.push_back("The value of " + full_path + " is not an object and was ignored.");
    return fallback;
  }
  HotkeySettings hotkey;
  hotkey.enabled = tolerant_read_value(*element, "enabled", full_path, hotkey.enabled,
                                       tolerant_bool, notes);
  hotkey.modifiers = tolerant_read_value(*element, "modifiers", full_path, hotkey.modifiers,
                                         tolerant_int, notes);
  hotkey.virtual_key = tolerant_read_value(*element, "virtualKey", full_path,
                                           hotkey.virtual_key, tolerant_int, notes);
  hotkey.display = tolerant_read_value(*element, "display", full_path, hotkey.display,
                                       tolerant_nullable_string, notes);
  return hotkey;
}

AppearancePreset tolerant_preset(const JsonValue& element, const std::string& path,
                                 std::vector<std::string>& notes) {
  AppearancePreset preset;
  preset.name = tolerant_read_value(element, "name", path, preset.name, tolerant_string, notes);
  preset.is_built_in = tolerant_read_value(element, "isBuiltIn", path, preset.is_built_in,
                                           tolerant_bool, notes);
  preset.background_mode = tolerant_read_value(element, "backgroundMode", path,
                                               preset.background_mode,
                                               tolerant_enum<BackgroundMode>, notes);
  preset.background_color = tolerant_read_value(element, "backgroundColor", path,
                                                preset.background_color, tolerant_string, notes);
  preset.background_opacity = tolerant_read_value(element, "backgroundOpacity", path,
                                                  preset.background_opacity, tolerant_int, notes);
  preset.corner_radius = tolerant_read_value(element, "cornerRadius", path,
                                             preset.corner_radius, tolerant_int, notes);
  preset.show_border = tolerant_read_value(element, "showBorder", path, preset.show_border,
                                           tolerant_bool, notes);
  preset.border_color = tolerant_read_value(element, "borderColor", path, preset.border_color,
                                            tolerant_string, notes);
  preset.border_thickness = tolerant_read_value(element, "borderThickness", path,
                                                preset.border_thickness, tolerant_int, notes);
  preset.padding =
      tolerant_read_value(element, "padding", path, preset.padding, tolerant_int, notes);
  preset.line_gap =
      tolerant_read_value(element, "lineGap", path, preset.line_gap, tolerant_double, notes);
  preset.text_style = tolerant_read_value(element, "textStyle", path, preset.text_style,
                                          tolerant_enum<TextStyle>, notes);
  preset.shadow_opacity = tolerant_read_value(element, "shadowOpacity", path,
                                              preset.shadow_opacity, tolerant_int, notes);
  preset.card_shadow = tolerant_read_value(element, "cardShadow", path, preset.card_shadow,
                                           tolerant_int, notes);
  preset.clock_alignment = tolerant_read_value(element, "clockAlignment", path,
                                               preset.clock_alignment,
                                               tolerant_enum<TextAlignment>, notes);
  preset.clock_color = tolerant_read_value(element, "clockColor", path, preset.clock_color,
                                           tolerant_string, notes);
  preset.persian_date_color = tolerant_read_value(element, "persianDateColor", path,
                                                  preset.persian_date_color, tolerant_string,
                                                  notes);
  preset.gregorian_date_color = tolerant_read_value(element, "gregorianDateColor", path,
                                                    preset.gregorian_date_color, tolerant_string,
                                                    notes);
  preset.clock_font_family = tolerant_read_value(element, "clockFontFamily", path,
                                                 preset.clock_font_family, tolerant_string, notes);
  preset.date_font_family = tolerant_read_value(element, "dateFontFamily", path,
                                                preset.date_font_family, tolerant_string, notes);
  preset.persian_font_family = tolerant_read_value(element, "persianFontFamily", path,
                                                   preset.persian_font_family,
                                                   tolerant_nullable_string, notes);
  preset.gregorian_font_family = tolerant_read_value(element, "gregorianFontFamily", path,
                                                     preset.gregorian_font_family,
                                                     tolerant_nullable_string, notes);
  preset.clock_font_size = tolerant_read_value(element, "clockFontSize", path,
                                               preset.clock_font_size, tolerant_double, notes);
  preset.persian_font_size = tolerant_read_value(element, "persianFontSize", path,
                                                 preset.persian_font_size, tolerant_double, notes);
  preset.gregorian_font_size = tolerant_read_value(element, "gregorianFontSize", path,
                                                   preset.gregorian_font_size, tolerant_double,
                                                   notes);
  tolerant_read_object(
      element, "fontWeights", path,
      [&](const JsonValue& weights, const std::string& weight_path) {
        preset.font_weights.clock = tolerant_read_value(
            weights, "clock", weight_path, preset.font_weights.clock, tolerant_int, notes);
        preset.font_weights.persian = tolerant_read_value(
            weights, "persian", weight_path, preset.font_weights.persian, tolerant_int, notes);
        preset.font_weights.gregorian = tolerant_read_value(
            weights, "gregorian", weight_path, preset.font_weights.gregorian, tolerant_int,
            notes);
      },
      notes);
  return preset;
}

AppSettings tolerant_read(const JsonValue& root, std::vector<std::string>& notes) {
  AppSettings settings;

  settings.schema_version = tolerant_read_value(root, "schemaVersion", "", settings.schema_version,
                                                tolerant_int, notes);
  settings.active_preset = tolerant_read_value(root, "activePreset", "", settings.active_preset,
                                               tolerant_nullable_string, notes);
  settings.last_saved_utc = tolerant_read_value(root, "lastSavedUtc", "",
                                                settings.last_saved_utc,
                                                tolerant_nullable_timestamp, notes);

  tolerant_read_object(
      root, "clock", "",
      [&](const JsonValue& element, const std::string& path) {
        auto& clock = settings.clock;
        clock.show_clock =
            tolerant_read_value(element, "showClock", path, clock.show_clock, tolerant_bool, notes);
        clock.use_24_hour =
            tolerant_read_value(element, "use24Hour", path, clock.use_24_hour, tolerant_bool, notes);
        clock.show_seconds = tolerant_read_value(element, "showSeconds", path, clock.show_seconds,
                                                 tolerant_bool, notes);
        clock.colon_blink = tolerant_read_value(element, "colonBlink", path, clock.colon_blink,
                                                tolerant_bool, notes);
        clock.designator = tolerant_read_value(element, "designator", path, clock.designator,
                                               tolerant_enum<TimeDesignatorMode>, notes);
        clock.numerals = tolerant_read_value(element, "numerals", path, clock.numerals,
                                             tolerant_enum<formatting::NumeralSystem>, notes);
        clock.font_family = tolerant_read_value(element, "fontFamily", path, clock.font_family,
                                                tolerant_string, notes);
        clock.font_size = tolerant_read_value(element, "fontSize", path, clock.font_size,
                                              tolerant_double, notes);
        clock.font_weight = tolerant_read_value(element, "fontWeight", path, clock.font_weight,
                                                tolerant_int, notes);
        clock.color =
            tolerant_read_value(element, "color", path, clock.color, tolerant_string, notes);
        clock.alignment = tolerant_read_value(element, "alignment", path, clock.alignment,
                                              tolerant_enum<TextAlignment>, notes);
        clock.italic =
            tolerant_read_value(element, "italic", path, clock.italic, tolerant_bool, notes);
        clock.strikeout =
            tolerant_read_value(element, "strikeout", path, clock.strikeout, tolerant_bool, notes);
      },
      notes);

  tolerant_read_object(
      root, "dates", "",
      [&](const JsonValue& element, const std::string& path) {
        tolerant_read_object(
            element, "persian", path,
            [&](const JsonValue& persian, const std::string& persian_path) {
              auto& date = settings.dates.persian;
              date.visible = tolerant_read_value(persian, "visible", persian_path, date.visible,
                                                 tolerant_bool, notes);
              date.format = tolerant_read_value(persian, "format", persian_path, date.format,
                                                tolerant_enum<PersianDateFormat>, notes);
              date.numerals = tolerant_read_value(persian, "numerals", persian_path,
                                                  date.numerals,
                                                  tolerant_enum<formatting::NumeralSystem>, notes);
              date.font_family = tolerant_read_value(persian, "fontFamily", persian_path,
                                                     date.font_family, tolerant_string, notes);
              date.font_size = tolerant_read_value(persian, "fontSize", persian_path,
                                                   date.font_size, tolerant_double, notes);
              date.font_weight = tolerant_read_value(persian, "fontWeight", persian_path,
                                                     date.font_weight, tolerant_int, notes);
              date.color = tolerant_read_value(persian, "color", persian_path, date.color,
                                               tolerant_string, notes);
            },
            notes);
        tolerant_read_object(
            element, "gregorian", path,
            [&](const JsonValue& gregorian, const std::string& gregorian_path) {
              auto& date = settings.dates.gregorian;
              date.visible = tolerant_read_value(gregorian, "visible", gregorian_path,
                                                 date.visible, tolerant_bool, notes);
              date.format = tolerant_read_value(gregorian, "format", gregorian_path, date.format,
                                                tolerant_enum<GregorianDateFormat>, notes);
              date.numerals = tolerant_read_value(
                  gregorian, "numerals", gregorian_path, date.numerals,
                  tolerant_enum<formatting::NumeralSystem>, notes);
              date.font_family = tolerant_read_value(gregorian, "fontFamily", gregorian_path,
                                                     date.font_family, tolerant_string, notes);
              date.font_size = tolerant_read_value(gregorian, "fontSize", gregorian_path,
                                                   date.font_size, tolerant_double, notes);
              date.font_weight = tolerant_read_value(gregorian, "fontWeight", gregorian_path,
                                                     date.font_weight, tolerant_int, notes);
              date.color = tolerant_read_value(gregorian, "color", gregorian_path, date.color,
                                               tolerant_string, notes);
            },
            notes);
        settings.dates.order = tolerant_read_value(element, "order", path, settings.dates.order,
                                                   tolerant_enum<StackOrder>, notes);
      },
      notes);

  tolerant_read_object(
      root, "appearance", "",
      [&](const JsonValue& element, const std::string& path) {
        auto& appearance = settings.appearance;
        appearance.background_mode =
            tolerant_read_value(element, "backgroundMode", path, appearance.background_mode,
                                tolerant_enum<BackgroundMode>, notes);
        appearance.background_color =
            tolerant_read_value(element, "backgroundColor", path, appearance.background_color,
                                tolerant_string, notes);
        appearance.background_opacity =
            tolerant_read_value(element, "backgroundOpacity", path,
                                appearance.background_opacity, tolerant_int, notes);
        appearance.window_opacity = tolerant_read_value(
            element, "windowOpacity", path, appearance.window_opacity, tolerant_int, notes);
        appearance.corner_radius = tolerant_read_value(element, "cornerRadius", path,
                                                       appearance.corner_radius, tolerant_int,
                                                       notes);
        appearance.show_border = tolerant_read_value(element, "showBorder", path,
                                                     appearance.show_border, tolerant_bool, notes);
        appearance.border_color = tolerant_read_value(element, "borderColor", path,
                                                      appearance.border_color, tolerant_string,
                                                      notes);
        appearance.border_thickness = tolerant_read_value(
            element, "borderThickness", path, appearance.border_thickness, tolerant_int, notes);
        appearance.padding = tolerant_read_value(element, "padding", path, appearance.padding,
                                                 tolerant_int, notes);
        appearance.line_gap = tolerant_read_value(element, "lineGap", path, appearance.line_gap,
                                                  tolerant_double, notes);
        appearance.text_style = tolerant_read_value(element, "textStyle", path,
                                                    appearance.text_style,
                                                    tolerant_enum<TextStyle>, notes);
        appearance.shadow_opacity = tolerant_read_value(element, "shadowOpacity", path,
                                                        appearance.shadow_opacity, tolerant_int,
                                                        notes);
        appearance.card_shadow = tolerant_read_value(element, "cardShadow", path,
                                                     appearance.card_shadow, tolerant_int, notes);
        appearance.min_width = tolerant_read_value(element, "minWidth", path, appearance.min_width,
                                                   tolerant_int, notes);
        appearance.min_height = tolerant_read_value(element, "minHeight", path,
                                                    appearance.min_height, tolerant_int, notes);
        appearance.fixed_size = tolerant_read_value(element, "fixedSize", path,
                                                    appearance.fixed_size, tolerant_bool, notes);
      },
      notes);

  tolerant_read_object(
      root, "window", "",
      [&](const JsonValue& element, const std::string& path) {
        auto& window = settings.window;
        window.always_on_top = tolerant_read_value(element, "alwaysOnTop", path,
                                                   window.always_on_top, tolerant_bool, notes);
        window.click_through = tolerant_read_value(element, "clickThrough", path,
                                                   window.click_through, tolerant_bool, notes);
        window.position_locked = tolerant_read_value(element, "positionLocked", path,
                                                     window.position_locked, tolerant_bool, notes);
        window.visible = tolerant_read_value(element, "visible", path, window.visible,
                                             tolerant_bool, notes);
        window.hide_from_task_switcher = tolerant_read_value(
            element, "hideFromTaskSwitcher", path, window.hide_from_task_switcher,
            tolerant_bool, notes);
        window.auto_hide_enabled = tolerant_read_value(element, "autoHideEnabled", path,
                                                       window.auto_hide_enabled, tolerant_bool,
                                                       notes);
        window.auto_hide_delay_seconds = tolerant_read_value(
            element, "autoHideDelaySeconds", path, window.auto_hide_delay_seconds, tolerant_int,
            notes);
        tolerant_read_string_list(element, "hiddenForProcesses", path,
                                  window.hidden_for_processes, notes);
      },
      notes);

  tolerant_read_object(
      root, "monitor", "",
      [&](const JsonValue& element, const std::string& path) {
        auto& monitor = settings.monitor;
        monitor.target = tolerant_read_value(element, "target", path, monitor.target,
                                             tolerant_enum<MonitorTarget>, notes);
        monitor.target_device_name = tolerant_read_value(
            element, "targetDeviceName", path, monitor.target_device_name,
            tolerant_nullable_string, notes);
        monitor.target_friendly_name = tolerant_read_value(
            element, "targetFriendlyName", path, monitor.target_friendly_name,
            tolerant_nullable_string, notes);
        monitor.x = tolerant_read_value(element, "x", path, monitor.x, tolerant_nullable_int,
                                        notes);
        monitor.y = tolerant_read_value(element, "y", path, monitor.y, tolerant_nullable_int,
                                        notes);
        monitor.default_margin_right = tolerant_read_value(
            element, "defaultMarginRight", path, monitor.default_margin_right, tolerant_int,
            notes);
        monitor.default_margin_top = tolerant_read_value(
            element, "defaultMarginTop", path, monitor.default_margin_top, tolerant_int, notes);
        monitor.keep_on_screen = tolerant_read_value(element, "keepOnScreen", path,
                                                     monitor.keep_on_screen, tolerant_bool, notes);
      },
      notes);

  tolerant_read_object(
      root, "hotkeys", "",
      [&](const JsonValue& element, const std::string& path) {
        settings.hotkeys.show_hide = tolerant_hotkey_binding(
            element, "showHide", path, settings.hotkeys.show_hide, notes);
        settings.hotkeys.toggle_click_through = tolerant_hotkey_binding(
            element, "toggleClickThrough", path, settings.hotkeys.toggle_click_through, notes);
        settings.hotkeys.open_settings = tolerant_hotkey_binding(
            element, "openSettings", path, settings.hotkeys.open_settings, notes);
      },
      notes);

  tolerant_read_object(
      root, "startup", "",
      [&](const JsonValue& element, const std::string& path) {
        auto& startup = settings.startup;
        startup.run_at_windows_startup = tolerant_read_value(
            element, "runAtWindowsStartup", path, startup.run_at_windows_startup,
            tolerant_bool, notes);
        startup.startup_delay_seconds = tolerant_read_value(
            element, "startupDelaySeconds", path, startup.startup_delay_seconds, tolerant_int,
            notes);
        startup.raise_over_fullscreen = tolerant_read_value(
            element, "raiseOverFullscreen", path, startup.raise_over_fullscreen, tolerant_bool,
            notes);
      },
      notes);

  if (const JsonValue* presets = root.find("presets")) {
    if (!presets->is_array()) {
      notes.push_back("The value of presets is not an array and was ignored.");
    } else {
      int index = 0;
      for (const JsonValue& item : presets->array) {
        const std::string item_path = "presets[" + std::to_string(index++) + "]";
        if (!item.is_object()) {
          notes.push_back("The value of " + item_path + " is not an object and was ignored.");
          continue;
        }
        settings.presets.push_back(tolerant_preset(item, item_path, notes));
      }
    }
  }

  return settings;
}

}  // namespace

std::string serialize_settings(const AppSettings& settings) {
  JsonWriter writer;
  writer.begin_object();
  writer.key("schemaVersion");
  writer.int_value(settings.schema_version);
  if (settings.active_preset.has_value()) {
    writer.key("activePreset");
    writer.string_value(*settings.active_preset);
  }
  if (settings.last_saved_utc.has_value()) {
    writer.key("lastSavedUtc");
    writer.string_value(*settings.last_saved_utc);
  }

  writer.key("clock");
  writer.begin_object();
  writer.key("showClock");
  writer.bool_value(settings.clock.show_clock);
  writer.key("use24Hour");
  writer.bool_value(settings.clock.use_24_hour);
  writer.key("showSeconds");
  writer.bool_value(settings.clock.show_seconds);
  writer.key("colonBlink");
  writer.bool_value(settings.clock.colon_blink);
  writer.key("designator");
  writer.string_value(enum_to_string(settings.clock.designator));
  writer.key("numerals");
  writer.string_value(enum_to_string(settings.clock.numerals));
  writer.key("fontFamily");
  writer.string_value(settings.clock.font_family);
  writer.key("fontSize");
  writer.double_value(settings.clock.font_size);
  writer.key("fontWeight");
  writer.int_value(settings.clock.font_weight);
  writer.key("color");
  writer.string_value(settings.clock.color);
  writer.key("alignment");
  writer.string_value(enum_to_string(settings.clock.alignment));
  writer.key("italic");
  writer.bool_value(settings.clock.italic);
  writer.key("strikeout");
  writer.bool_value(settings.clock.strikeout);
  writer.end_object();

  writer.key("dates");
  writer.begin_object();
  writer.key("persian");
  writer.begin_object();
  writer.key("visible");
  writer.bool_value(settings.dates.persian.visible);
  writer.key("format");
  writer.string_value(enum_to_string(settings.dates.persian.format));
  writer.key("numerals");
  writer.string_value(enum_to_string(settings.dates.persian.numerals));
  writer.key("fontFamily");
  writer.string_value(settings.dates.persian.font_family);
  writer.key("fontSize");
  writer.double_value(settings.dates.persian.font_size);
  writer.key("fontWeight");
  writer.int_value(settings.dates.persian.font_weight);
  writer.key("color");
  writer.string_value(settings.dates.persian.color);
  writer.end_object();
  writer.key("gregorian");
  writer.begin_object();
  writer.key("visible");
  writer.bool_value(settings.dates.gregorian.visible);
  writer.key("format");
  writer.string_value(enum_to_string(settings.dates.gregorian.format));
  writer.key("numerals");
  writer.string_value(enum_to_string(settings.dates.gregorian.numerals));
  writer.key("fontFamily");
  writer.string_value(settings.dates.gregorian.font_family);
  writer.key("fontSize");
  writer.double_value(settings.dates.gregorian.font_size);
  writer.key("fontWeight");
  writer.int_value(settings.dates.gregorian.font_weight);
  writer.key("color");
  writer.string_value(settings.dates.gregorian.color);
  writer.end_object();
  writer.key("order");
  writer.string_value(enum_to_string(settings.dates.order));
  writer.end_object();

  writer.key("appearance");
  writer.begin_object();
  writer.key("backgroundMode");
  writer.string_value(enum_to_string(settings.appearance.background_mode));
  writer.key("backgroundColor");
  writer.string_value(settings.appearance.background_color);
  writer.key("backgroundOpacity");
  writer.int_value(settings.appearance.background_opacity);
  writer.key("windowOpacity");
  writer.int_value(settings.appearance.window_opacity);
  writer.key("cornerRadius");
  writer.int_value(settings.appearance.corner_radius);
  writer.key("showBorder");
  writer.bool_value(settings.appearance.show_border);
  writer.key("borderColor");
  writer.string_value(settings.appearance.border_color);
  writer.key("borderThickness");
  writer.int_value(settings.appearance.border_thickness);
  writer.key("padding");
  writer.int_value(settings.appearance.padding);
  writer.key("lineGap");
  writer.double_value(settings.appearance.line_gap);
  writer.key("textStyle");
  writer.string_value(enum_to_string(settings.appearance.text_style));
  writer.key("shadowOpacity");
  writer.int_value(settings.appearance.shadow_opacity);
  writer.key("cardShadow");
  writer.int_value(settings.appearance.card_shadow);
  writer.key("minWidth");
  writer.int_value(settings.appearance.min_width);
  writer.key("minHeight");
  writer.int_value(settings.appearance.min_height);
  writer.key("fixedSize");
  writer.bool_value(settings.appearance.fixed_size);
  writer.end_object();

  writer.key("window");
  writer.begin_object();
  writer.key("alwaysOnTop");
  writer.bool_value(settings.window.always_on_top);
  writer.key("clickThrough");
  writer.bool_value(settings.window.click_through);
  writer.key("positionLocked");
  writer.bool_value(settings.window.position_locked);
  writer.key("visible");
  writer.bool_value(settings.window.visible);
  writer.key("hideFromTaskSwitcher");
  writer.bool_value(settings.window.hide_from_task_switcher);
  writer.key("autoHideEnabled");
  writer.bool_value(settings.window.auto_hide_enabled);
  writer.key("hiddenForProcesses");
  writer.begin_array();
  for (const std::string& process : settings.window.hidden_for_processes) {
    writer.string_value(process);
  }
  writer.end_array();
  writer.key("autoHideDelaySeconds");
  writer.int_value(settings.window.auto_hide_delay_seconds);
  writer.end_object();

  writer.key("monitor");
  writer.begin_object();
  writer.key("target");
  writer.string_value(enum_to_string(settings.monitor.target));
  if (settings.monitor.target_device_name.has_value()) {
    writer.key("targetDeviceName");
    writer.string_value(*settings.monitor.target_device_name);
  }
  if (settings.monitor.target_friendly_name.has_value()) {
    writer.key("targetFriendlyName");
    writer.string_value(*settings.monitor.target_friendly_name);
  }
  if (settings.monitor.x.has_value()) {
    writer.key("x");
    writer.int_value(*settings.monitor.x);
  }
  if (settings.monitor.y.has_value()) {
    writer.key("y");
    writer.int_value(*settings.monitor.y);
  }
  writer.key("defaultMarginRight");
  writer.int_value(settings.monitor.default_margin_right);
  writer.key("defaultMarginTop");
  writer.int_value(settings.monitor.default_margin_top);
  writer.key("keepOnScreen");
  writer.bool_value(settings.monitor.keep_on_screen);
  writer.end_object();

  writer.key("hotkeys");
  writer.begin_object();
  writer.key("showHide");
  write_hotkey(writer, settings.hotkeys.show_hide);
  writer.key("toggleClickThrough");
  write_hotkey(writer, settings.hotkeys.toggle_click_through);
  writer.key("openSettings");
  write_hotkey(writer, settings.hotkeys.open_settings);
  writer.end_object();

  writer.key("startup");
  writer.begin_object();
  writer.key("runAtWindowsStartup");
  writer.bool_value(settings.startup.run_at_windows_startup);
  writer.key("startupDelaySeconds");
  writer.int_value(settings.startup.startup_delay_seconds);
  writer.key("raiseOverFullscreen");
  writer.bool_value(settings.startup.raise_over_fullscreen);
  writer.end_object();

  writer.key("presets");
  writer.begin_array();
  for (const AppearancePreset& preset : settings.presets) {
    write_preset(writer, preset);
  }
  writer.end_array();

  writer.end_object();
  return writer.take();
}

std::optional<AppSettings> try_deserialize_settings(std::string_view json, std::string* error,
                                                    std::vector<std::string>* notes_out) {
  JsonParseOptions options;
  options.allow_comments = true;
  options.allow_trailing_commas = true;
  std::string parse_error;
  const auto parsed = detail::parse_json(json, options, &parse_error);
  if (!parsed.has_value()) {
    if (error != nullptr) {
      *error = parse_error;
    }
    if (notes_out != nullptr) {
      notes_out->clear();
    }
    return std::nullopt;
  }
  if (!parsed->is_object()) {
    if (error != nullptr) {
      *error = "The configuration root must be a JSON object.";
    }
    if (notes_out != nullptr) {
      notes_out->clear();
    }
    return std::nullopt;
  }

  if (error != nullptr) {
    error->clear();
  }

  std::vector<std::string> strict_notes;
  try {
    AppSettings settings = strict_read(*parsed, strict_notes);
    if (notes_out != nullptr) {
      *notes_out = std::move(strict_notes);
    }
    return settings;
  } catch (const StrictMismatch&) {
    std::vector<std::string> tolerant_notes;
    AppSettings settings = tolerant_read(*parsed, tolerant_notes);
    if (notes_out != nullptr) {
      *notes_out = std::move(tolerant_notes);
    }
    return settings;
  }
}

AppSettings deserialize_settings(std::string_view json) {
  std::string error;
  std::vector<std::string> notes;
  auto parsed = try_deserialize_settings(json, &error, &notes);
  if (!parsed.has_value()) {
    throw std::runtime_error(error);
  }
  return *parsed;
}

}  // namespace desktop_clock::core::settings
