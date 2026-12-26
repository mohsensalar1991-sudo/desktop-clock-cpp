#pragma once

#include <filesystem>
#include <optional>
#include <string>
#include <vector>

#include "desktop_clock/core/localization/language.hpp"

namespace desktop_clock::core::settings {

// The settings window theme, stored in settings.ui.json.
enum class SettingsTheme {
  Dark = 0,
  Light = 1,
  System = 2,
};

struct UiState {
  // Client size in 96-DPI units, or nullopt for the default.
  std::optional<int> window_width;
  std::optional<int> window_height;
  bool window_maximized = false;
  std::optional<localization::Language> ui_language;
  // Colour picker history, newest first, normalized #AARRGGBB.
  std::vector<std::string> recent_colors;
  // Settings window theme; dark is the default.
  SettingsTheme theme = SettingsTheme::Dark;
};

class UiStateStore {
 public:
  static constexpr const char* kFileName = "settings.ui.json";
  static constexpr int kMinSize = 200;
  static constexpr int kMaxSize = 10000;

  explicit UiStateStore(std::filesystem::path data_directory);

  std::filesystem::path path() const;

  // Reads stored state; anything missing or invalid is ignored per field.
  UiState load() const;

  // Writes the state atomically; returns false and keeps the old file on failure.
  bool save(const UiState& state) const;

 private:
  std::filesystem::path data_directory_;
};

}  // namespace desktop_clock::core::settings
