#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace desktop_clock::core::settings {

struct MonitorIdentityEntry {
  std::string device_name;
  std::string stable_id;
  std::string friendly_name;
  int width = 0;
  int height = 0;

  bool operator==(const MonitorIdentityEntry&) const = default;
};

// Builds a stable hardware key from a raw EDID base block (128+ bytes):
// "edid:<manufacturer>:<product>:<serial>". The serial comes from the numeric
// EDID field, the 0xFF serial descriptor when the numeric field is zero, or a
// short hash of the block when neither exists. Returns empty for data that is
// not a valid EDID base block.
std::string monitor_stable_key_from_edid(const std::uint8_t* data, std::size_t size);

// Fallback key when no EDID is available: friendly name plus resolution.
std::string monitor_fallback_stable_key(const std::string& friendly_name, int width, int height);

// The monitors.json store next to the settings remembers device_name <->
// stable-id aliases so a display the user chose is found again after Windows
// renumbers it. settings.json is not touched by this store.
class MonitorIdentityStore {
 public:
  static constexpr const char* kFileName = "monitors.json";
  static constexpr std::size_t kMaxEntries = 64;

  explicit MonitorIdentityStore(std::filesystem::path data_directory);

  std::filesystem::path path() const;

  // Reads remembered entries; a missing, oversized or malformed file yields an
  // empty list.
  std::vector<MonitorIdentityEntry> load() const;

  // Writes the entries atomically; returns false on failure.
  bool save(const std::vector<MonitorIdentityEntry>& entries) const;

  // Keeps every current mapping plus old device-name aliases that share a
  // stable id (and remembered entries of disconnected displays), current
  // entries first and the result capped at kMaxEntries.
  static std::vector<MonitorIdentityEntry> merge(
      const std::vector<MonitorIdentityEntry>& remembered,
      const std::vector<MonitorIdentityEntry>& current);

  // Current device name for a saved target: an exact current match first, then
  // a remembered alias with the same stable id among the current displays.
  // Returns empty when nothing matches.
  static std::string resolve_device_name(
      const std::string& saved_device_name,
      const std::vector<MonitorIdentityEntry>& current,
      const std::vector<MonitorIdentityEntry>& remembered);

 private:
  std::filesystem::path data_directory_;
};

}  // namespace desktop_clock::core::settings
