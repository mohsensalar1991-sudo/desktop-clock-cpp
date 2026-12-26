#include "desktop_clock/core/settings/settings_store.hpp"

#include <chrono>
#include <cstdio>
#include <ctime>
#include <fstream>
#include <sstream>
#include <stdexcept>
#include <system_error>

#include "desktop_clock/core/settings/default_settings.hpp"
#include "desktop_clock/core/settings/settings_serializer.hpp"
#include "desktop_clock/core/settings/settings_validator.hpp"

namespace desktop_clock::core::settings {
namespace {

std::string local_timestamp_for_quarantine() {
  const std::time_t now = std::time(nullptr);
  std::tm parts{};
#ifdef _WIN32
  localtime_s(&parts, &now);
#else
  localtime_r(&now, &parts);
#endif
  char buffer[32] = {};
  std::strftime(buffer, sizeof(buffer), "%Y%m%d-%H%M%S", &parts);
  return buffer;
}

std::string current_utc_timestamp() {
  const std::time_t now = std::time(nullptr);
  std::tm parts{};
#ifdef _WIN32
  gmtime_s(&parts, &now);
#else
  gmtime_r(&now, &parts);
#endif
  char buffer[40] = {};
  std::strftime(buffer, sizeof(buffer), "%Y-%m-%dT%H:%M:%S+00:00", &parts);
  return buffer;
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
    // Windows's std::filesystem::rename does not replace an existing file.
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

void migrate_settings(AppSettings& settings, std::vector<std::string>& notes) {
  if (settings.schema_version <= 0) {
    settings.schema_version = 1;
    notes.push_back("Configuration had no schema version; assumed version 1.");
  }
  if (settings.schema_version < 2) {
    settings.appearance.fixed_size = true;
    notes.push_back("Configuration upgraded to schema 2: fixed background size is now enabled.");
    settings.schema_version = 2;
  }
  if (settings.schema_version > AppSettings::kCurrentSchemaVersion) {
    notes.push_back("Configuration was written by a newer version (schema " +
                    std::to_string(settings.schema_version) +
                    "); unknown values were ignored.");
    settings.schema_version = AppSettings::kCurrentSchemaVersion;
  }
}

SettingsStore::SettingsStore(std::filesystem::path data_directory)
    : data_directory_(std::move(data_directory)) {}

std::filesystem::path SettingsStore::settings_path() const {
  return data_directory_ / kSettingsFileName;
}

SettingsLoadResult SettingsStore::load() const {
  const std::filesystem::path path = settings_path();
  SettingsLoadResult result;
  result.path = path;

  std::error_code ec;
  std::filesystem::create_directories(data_directory_, ec);

  if (!std::filesystem::exists(path, ec)) {
    result.settings = create_default_settings();
    save(result.settings);
    return result;
  }

  std::string json;
  if (!read_text_file(path, json)) {
    result.settings = create_default_settings();
    result.notes.push_back("The configuration file could not be read.");
    result.recovered_from_error = true;
    return result;
  }

  std::string error;
  std::vector<std::string> read_notes;
  auto loaded = try_deserialize_settings(json, &error, &read_notes);
  if (!loaded.has_value()) {
    const std::filesystem::path backup = quarantine_broken_file(path);
    result.notes.push_back("settings.json was invalid and has been preserved as " +
                           backup.filename().string() +
                           ". Default settings are in effect.");
    result.settings = create_default_settings();
    save(result.settings);
    result.recovered_from_error = true;
    return result;
  }

  result.notes = std::move(read_notes);
  migrate_settings(*loaded, result.notes);
  const std::vector<std::string> normalize_notes = normalize_settings(*loaded);
  result.notes.insert(result.notes.end(), normalize_notes.begin(), normalize_notes.end());
  const std::vector<std::string> conflicts = find_hotkey_conflicts(*loaded);
  result.notes.insert(result.notes.end(), conflicts.begin(), conflicts.end());
  result.settings = std::move(*loaded);
  return result;
}

bool SettingsStore::save(AppSettings& settings) const {
  try {
    std::error_code ec;
    std::filesystem::create_directories(data_directory_, ec);
    if (ec) {
      return false;
    }
    settings.last_saved_utc = current_utc_timestamp();
    const std::string json = serialize_settings(settings);
    return atomic_write_file(settings_path(), json);
  } catch (const std::exception&) {
    return false;
  }
}

bool SettingsStore::export_to(const AppSettings& settings,
                              const std::filesystem::path& destination,
                              std::string* error) const {
  try {
    const std::string json = serialize_settings(settings);
    std::error_code ec;
    const std::filesystem::path parent = destination.parent_path();
    if (!parent.empty()) {
      std::filesystem::create_directories(parent, ec);
      if (ec) {
        if (error != nullptr) {
          *error = "The destination folder could not be created.";
        }
        return false;
      }
    }
    if (!write_text_file(destination, json)) {
      if (error != nullptr) {
        *error = "The file could not be written.";
      }
      return false;
    }
    if (error != nullptr) {
      error->clear();
    }
    return true;
  } catch (const std::exception&) {
    if (error != nullptr) {
      *error = "The file could not be written.";
    }
    return false;
  }
}

std::optional<AppSettings> SettingsStore::import_from_file(const std::filesystem::path& source,
                                                           std::string* error,
                                                           std::vector<std::string>* notes) const {
  std::vector<std::string> collected;
  std::string contents;
  if (!read_text_file(source, contents)) {
    if (error != nullptr) {
      *error = "Could not read the file.";
    }
    if (notes != nullptr) {
      *notes = collected;
    }
    return std::nullopt;
  }

  std::string parse_error;
  std::vector<std::string> read_notes;
  auto imported = try_deserialize_settings(contents, &parse_error, &read_notes);
  if (!imported.has_value()) {
    if (error != nullptr) {
      *error = parse_error;
    }
    if (notes != nullptr) {
      *notes = collected;
    }
    return std::nullopt;
  }
  if (error != nullptr) {
    error->clear();
  }
  collected.insert(collected.end(), read_notes.begin(), read_notes.end());
  migrate_settings(*imported, collected);
  const std::vector<std::string> normalize_notes = normalize_settings(*imported);
  collected.insert(collected.end(), normalize_notes.begin(), normalize_notes.end());
  if (notes != nullptr) {
    *notes = collected;
  }
  return imported;
}

std::filesystem::path SettingsStore::quarantine_broken_file(
    const std::filesystem::path& path) const {
  const std::filesystem::path backup =
      data_directory_ /
      ("settings.invalid-" + local_timestamp_for_quarantine() + ".json");
  std::error_code ec;
  std::filesystem::copy_file(path, backup, std::filesystem::copy_options::overwrite_existing, ec);
  return backup;
}

}  // namespace desktop_clock::core::settings
