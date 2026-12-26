#include "desktop_clock/core/settings/ui_state_store.hpp"

#include <algorithm>
#include <fstream>
#include <sstream>
#include <string>
#include <system_error>
#include <vector>

#include "desktop_clock/core/settings/color_util.hpp"
#include "internal/json.hpp"
#include "internal/text_utils.hpp"

namespace desktop_clock::core::settings {
namespace {

constexpr std::size_t kMaxRecentColors = 8;

std::vector<std::string> normalize_recent_colors(const std::vector<std::string>& input) {
  std::vector<std::string> result;
  for (const std::string& text : input) {
    if (result.size() >= kMaxRecentColors) {
      break;
    }
    const std::optional<std::uint32_t> parsed = try_parse_color(text);
    if (!parsed.has_value()) {
      continue;
    }
    const std::string hex = color_to_hex(*parsed);
    if (std::find(result.begin(), result.end(), hex) == result.end()) {
      result.push_back(hex);
    }
  }
  return result;
}

const char* language_code(localization::Language language) {
  return language == localization::Language::Persian ? "fa" : "en";
}

std::optional<localization::Language> parse_language(std::string_view text) {
  const std::string_view value = detail::trim_ascii(text);
  if (detail::equals_ignore_ascii_case(value, "en") ||
      detail::equals_ignore_ascii_case(value, "English")) {
    return localization::Language::English;
  }
  if (detail::equals_ignore_ascii_case(value, "fa") ||
      detail::equals_ignore_ascii_case(value, "Persian")) {
    return localization::Language::Persian;
  }
  return std::nullopt;
}

const char* theme_code(SettingsTheme theme) {
  switch (theme) {
    case SettingsTheme::Light:
      return "light";
    case SettingsTheme::System:
      return "system";
    case SettingsTheme::Dark:
    default:
      return "dark";
  }
}

std::optional<SettingsTheme> parse_theme(std::string_view text) {
  const std::string_view value = detail::trim_ascii(text);
  if (detail::equals_ignore_ascii_case(value, "dark")) {
    return SettingsTheme::Dark;
  }
  if (detail::equals_ignore_ascii_case(value, "light")) {
    return SettingsTheme::Light;
  }
  if (detail::equals_ignore_ascii_case(value, "system")) {
    return SettingsTheme::System;
  }
  return std::nullopt;
}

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

UiStateStore::UiStateStore(std::filesystem::path data_directory)
    : data_directory_(std::move(data_directory)) {}

std::filesystem::path UiStateStore::path() const {
  return data_directory_ / kFileName;
}

UiState UiStateStore::load() const {
  UiState state;
  const std::filesystem::path file_path = path();
  std::error_code ec;
  if (!std::filesystem::exists(file_path, ec)) {
    return state;
  }

  std::string contents;
  if (!read_text_file(file_path, contents)) {
    return state;
  }

  detail::JsonParseOptions options;
  options.allow_comments = false;
  options.allow_trailing_commas = false;
  std::string error;
  const auto parsed = detail::parse_json(contents, options, &error);
  if (!parsed.has_value() || !parsed->is_object()) {
    return state;
  }
  const detail::JsonValue& root = *parsed;

  if (const detail::JsonValue* width = root.find("windowWidth")) {
    if (width->is_number()) {
      const auto value = width->as_int32();
      if (value.has_value() && *value >= kMinSize && *value <= kMaxSize) {
        state.window_width = *value;
      }
    }
  }
  if (const detail::JsonValue* height = root.find("windowHeight")) {
    if (height->is_number()) {
      const auto value = height->as_int32();
      if (value.has_value() && *value >= kMinSize && *value <= kMaxSize) {
        state.window_height = *value;
      }
    }
  }
  if (const detail::JsonValue* language = root.find("language")) {
    if (language->is_string()) {
      const auto parsed_language = parse_language(language->string);
      if (parsed_language.has_value()) {
        state.ui_language = *parsed_language;
      }
    }
  }
  if (const detail::JsonValue* maximized = root.find("maximized")) {
    if (maximized->is_boolean()) {
      state.window_maximized = maximized->boolean;
    }
  }
  if (const detail::JsonValue* recent = root.find("recentColors")) {
    if (recent->is_array()) {
      std::vector<std::string> items;
      for (const detail::JsonValue& item : recent->array) {
        if (item.is_string()) {
          items.push_back(item.string);
        }
      }
      state.recent_colors = normalize_recent_colors(items);
    }
  }
  if (const detail::JsonValue* theme = root.find("theme")) {
    if (theme->is_string()) {
      const auto parsed_theme = parse_theme(theme->string);
      if (parsed_theme.has_value()) {
        state.theme = *parsed_theme;
      }
    }
  }
  return state;
}

bool UiStateStore::save(const UiState& state) const {
  try {
    detail::JsonWriter writer;
    writer.begin_object();
    writer.key("version");
    writer.int_value(1);
    if (state.ui_language.has_value()) {
      writer.key("language");
      writer.string_value(language_code(*state.ui_language));
    }
    if (state.window_width.has_value()) {
      writer.key("windowWidth");
      writer.int_value(std::clamp(*state.window_width, kMinSize, kMaxSize));
    }
    if (state.window_height.has_value()) {
      writer.key("windowHeight");
      writer.int_value(std::clamp(*state.window_height, kMinSize, kMaxSize));
    }
    writer.key("maximized");
    writer.bool_value(state.window_maximized);
    const std::vector<std::string> recent = normalize_recent_colors(state.recent_colors);
    if (!recent.empty()) {
      writer.key("recentColors");
      writer.begin_array();
      for (const std::string& hex : recent) {
        writer.string_value(hex);
      }
      writer.end_array();
    }
    if (state.theme != SettingsTheme::Dark) {
      writer.key("theme");
      writer.string_value(theme_code(state.theme));
    }
    writer.end_object();

    return atomic_write_file(path(), writer.take());
  } catch (const std::exception&) {
    return false;
  }
}

}  // namespace desktop_clock::core::settings
