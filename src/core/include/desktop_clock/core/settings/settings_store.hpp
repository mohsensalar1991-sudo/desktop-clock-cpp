#pragma once

#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "desktop_clock/core/settings/settings.hpp"

namespace desktop_clock::core::settings {

inline constexpr std::string_view kSettingsFileName = "settings.json";

struct SettingsLoadResult {
  AppSettings settings;
  std::filesystem::path path;
  std::vector<std::string> notes;
  bool recovered_from_error = false;
};

// Upgrades older schema versions in place (schema 1 -> 2, future -> 2).
void migrate_settings(AppSettings& settings, std::vector<std::string>& notes);

class SettingsStore {
 public:
  explicit SettingsStore(std::filesystem::path data_directory);

  const std::filesystem::path& data_directory() const noexcept { return data_directory_; }
  std::filesystem::path settings_path() const;

  // Loads settings, falling back to defaults with a backup when broken.
  SettingsLoadResult load() const;

  // Writes settings atomically (temp file + rename); updates LastSavedUtc.
  bool save(AppSettings& settings) const;

  // Copies settings to a user-chosen file (Export). On failure returns false
  // and, when given, fills error with a short reason.
  bool export_to(const AppSettings& settings, const std::filesystem::path& destination,
                 std::string* error = nullptr) const;

  // Reads an exported file; returns nullopt and an error message when invalid.
  std::optional<AppSettings> import_from_file(const std::filesystem::path& source,
                                              std::string* error,
                                              std::vector<std::string>* notes = nullptr) const;

 private:
  std::filesystem::path quarantine_broken_file(const std::filesystem::path& path) const;

  std::filesystem::path data_directory_;
};

}  // namespace desktop_clock::core::settings
