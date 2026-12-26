#include "desktop_clock/core/settings/analog_settings.hpp"

#include <algorithm>
#include <cmath>
#include <exception>
#include <fstream>
#include <optional>
#include <sstream>
#include <string>
#include <system_error>

#include "desktop_clock/core/settings/color_util.hpp"
#include "internal/json.hpp"

namespace desktop_clock::core::settings {
namespace {

bool read_text_file(const std::filesystem::path& path, std::string& contents) {
  std::ifstream input(path, std::ios::binary);
  if (!input) {
    return false;
  }
  std::ostringstream buffer;
  buffer << input.rdbuf();
  if (!input.good() && !input.eof()) {
    return false;
  }
  contents = buffer.str();
  return true;
}

bool write_text_file(const std::filesystem::path& path, std::string_view contents) {
  std::ofstream output(path, std::ios::binary | std::ios::trunc);
  if (!output) {
    return false;
  }
  output.write(contents.data(), static_cast<std::streamsize>(contents.size()));
  output.flush();
  return output.good();
}

bool atomic_write_file(const std::filesystem::path& path, std::string_view contents) {
  std::error_code ec;
  const std::filesystem::path parent = path.parent_path();
  if (!parent.empty()) {
    std::filesystem::create_directories(parent, ec);
    if (ec) {
      return false;
    }
  }

  std::filesystem::path temporary = path;
  temporary += ".tmp";
  if (!write_text_file(temporary, contents)) {
    std::filesystem::remove(temporary, ec);
    return false;
  }

  std::filesystem::rename(temporary, path, ec);
  if (ec) {
    std::error_code remove_ec;
    std::filesystem::remove(path, remove_ec);
    ec.clear();
    std::filesystem::rename(temporary, path, ec);
    if (ec) {
      std::filesystem::remove(temporary, remove_ec);
      return false;
    }
  }
  return true;
}

}  // namespace

const std::vector<AnalogAccentChoice>& analog_accent_colors() {
  static const std::vector<AnalogAccentChoice> colors = {
      {"accent.blue", "#FF5B9BFF"},   {"accent.teal", "#FF2EC4B6"},
      {"accent.green", "#FF4CAF50"},  {"accent.gold", "#FFE6D3A3"},
      {"accent.red", "#FFC62828"},    {"accent.purple", "#FF9C7BFF"},
  };
  return colors;
}

std::string normalize_analog_accent(const std::string& color) {
  const std::optional<std::uint32_t> parsed = try_parse_color(color);
  if (!parsed.has_value()) {
    return std::string(kDefaultAnalogAccent);
  }
  return color_to_hex(*parsed);
}

AnalogFacePalette analog_face_palette(const AnalogClockSettings& settings) {
  AnalogFacePalette palette;
  palette.accent_argb = parse_color_or(settings.accent_color, 0xFF5B9BFFu);
  switch (settings.face) {
    case AnalogFaceDesign::Classic:
      palette.face_argb = 0xFFFFFFFFu;
      palette.ring_argb = 0x4015171Au;
      palette.tick_argb = 0xFF15171Au;
      palette.hand_argb = 0xFF15171Au;
      palette.numeral_argb = 0xFF15171Au;
      break;
    case AnalogFaceDesign::Luxury:
      palette.face_argb = 0xFF121A2Bu;
      palette.ring_argb = 0x40E6D3A3u;
      palette.tick_argb = 0xFFE6D3A3u;
      palette.hand_argb = 0xFFE6D3A3u;
      palette.numeral_argb = 0xFFE6D3A3u;
      break;
    case AnalogFaceDesign::Minimal:
    default:
      palette.face_argb = 0xFF1C1F24u;
      palette.ring_argb = 0x40F2F4F8u;
      palette.tick_argb = 0xFFF2F4F8u;
      palette.hand_argb = 0xFFF2F4F8u;
      palette.numeral_argb = 0xFFF2F4F8u;
      break;
  }
  return palette;
}

AnalogHandAngles analog_hand_angles(const core::DateTime& now) {
  AnalogHandAngles angles;
  const int hour = now.hour % 12;
  angles.hour_degrees = (static_cast<double>(hour) + static_cast<double>(now.minute) / 60.0) * 30.0;
  angles.minute_degrees = static_cast<double>(now.minute) * 6.0;
  angles.second_degrees = static_cast<double>(now.second) * 6.0;
  return angles;
}

std::vector<int> analog_numeral_hours(AnalogNumberMode mode) {
  std::vector<int> hours;
  switch (mode) {
    case AnalogNumberMode::None:
      break;
    case AnalogNumberMode::Four:
      hours = {12, 3, 6, 9};
      break;
    case AnalogNumberMode::Twelve:
    default:
      for (int hour = 1; hour <= 12; ++hour) {
        hours.push_back(hour);
      }
      break;
  }
  return hours;
}

std::string analog_numeral_text(int hour, formatting::NumeralSystem numerals) {
  return formatting::digits(hour, 0, numerals);
}

AnalogSettingsStore::AnalogSettingsStore(std::filesystem::path data_directory)
    : data_directory_(std::move(data_directory)) {}

std::filesystem::path AnalogSettingsStore::path() const {
  return data_directory_ / kFileName;
}

AnalogClockSettings AnalogSettingsStore::load() const {
  AnalogClockSettings settings;
  const std::filesystem::path file_path = path();
  std::error_code ec;
  if (!std::filesystem::exists(file_path, ec)) {
    return settings;
  }

  std::string contents;
  if (!read_text_file(file_path, contents)) {
    return settings;
  }

  detail::JsonParseOptions options;
  options.allow_comments = false;
  options.allow_trailing_commas = false;
  std::string error;
  const auto parsed = detail::parse_json(contents, options, &error);
  if (!parsed.has_value() || !parsed->is_object()) {
    return settings;
  }
  const detail::JsonValue& root = *parsed;

  if (const detail::JsonValue* display = root.find("display")) {
    if (display->is_string()) {
      if (const auto value = parse_enum<ClockDisplayMode>(display->string);
          value.has_value() && is_defined_enum(*value)) {
        settings.display = *value;
      }
    } else if (display->is_number()) {
      if (const auto raw = display->as_int32(); raw.has_value()) {
        const auto value = static_cast<ClockDisplayMode>(*raw);
        if (is_defined_enum(value)) {
          settings.display = value;
        }
      }
    }
  }
  if (const detail::JsonValue* face = root.find("face")) {
    if (face->is_string()) {
      if (const auto value = parse_enum<AnalogFaceDesign>(face->string);
          value.has_value() && is_defined_enum(*value)) {
        settings.face = *value;
      }
    } else if (face->is_number()) {
      if (const auto raw = face->as_int32(); raw.has_value()) {
        const auto value = static_cast<AnalogFaceDesign>(*raw);
        if (is_defined_enum(value)) {
          settings.face = value;
        }
      }
    }
  }
  if (const detail::JsonValue* numbers = root.find("numbers")) {
    if (numbers->is_string()) {
      if (const auto value = parse_enum<AnalogNumberMode>(numbers->string);
          value.has_value() && is_defined_enum(*value)) {
        settings.numbers = *value;
      }
    } else if (numbers->is_number()) {
      if (const auto raw = numbers->as_int32(); raw.has_value()) {
        const auto value = static_cast<AnalogNumberMode>(*raw);
        if (is_defined_enum(value)) {
          settings.numbers = value;
        }
      }
    }
  }
  if (const detail::JsonValue* size = root.find("sizePx")) {
    if (size->is_number()) {
      if (const auto value = size->as_int32(); value.has_value()) {
        settings.size_px = std::clamp(*value, kMinAnalogSize, kMaxAnalogSize);
      }
    }
  }
  if (const detail::JsonValue* accent = root.find("accentColor")) {
    if (accent->is_string()) {
      settings.accent_color = normalize_analog_accent(accent->string);
    }
  }
  if (const detail::JsonValue* second = root.find("showSecondHand")) {
    if (second->is_boolean()) {
      settings.show_second_hand = second->boolean;
    }
  }
  return settings;
}

bool AnalogSettingsStore::save(const AnalogClockSettings& settings) const {
  try {
    const int size = std::clamp(settings.size_px, kMinAnalogSize, kMaxAnalogSize);
    const std::string accent = normalize_analog_accent(settings.accent_color);
    detail::JsonWriter writer;
    writer.begin_object();
    writer.key("schemaVersion");
    writer.int_value(1);
    writer.key("display");
    writer.string_value(enum_to_string(settings.display));
    writer.key("face");
    writer.string_value(enum_to_string(settings.face));
    writer.key("numbers");
    writer.string_value(enum_to_string(settings.numbers));
    writer.key("sizePx");
    writer.int_value(size);
    writer.key("accentColor");
    writer.string_value(accent);
    writer.key("showSecondHand");
    writer.bool_value(settings.show_second_hand);
    writer.end_object();
    return atomic_write_file(path(), writer.take());
  } catch (const std::exception&) {
    return false;
  }
}

}  // namespace desktop_clock::core::settings
