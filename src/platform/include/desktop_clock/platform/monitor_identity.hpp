#pragma once

#include <filesystem>
#include <string>
#include <vector>

#include "desktop_clock/core/settings/monitor_identity.hpp"
#include "desktop_clock/platform/monitor_service.hpp"

namespace desktop_clock::platform {

// Builds identity entries from live displays. A monitor without a hardware key
// falls back to friendly name plus resolution.
std::vector<core::settings::MonitorIdentityEntry> monitor_identity_entries(
    const std::vector<MonitorInfo>& monitors);

// Native-only monitor identity resolver backed by monitors.json in the data
// directory. It remembers which hardware display each Windows device name
// belongs to, so the saved target is found again after Windows renumbers the
// displays. settings.json is never touched by the identity store.
class MonitorIdentityResolver {
 public:
  explicit MonitorIdentityResolver(std::filesystem::path data_directory);

  void load();

  // Records the current displays and returns the current device name for a
  // saved one, or empty when nothing matches.
  std::string resolve(const std::string& saved_device_name,
                      const std::vector<MonitorInfo>& monitors);

  std::filesystem::path store_path() const { return store_.path(); }

 private:
  core::settings::MonitorIdentityStore store_;
  std::vector<core::settings::MonitorIdentityEntry> remembered_;
  bool loaded_ = false;
};

}  // namespace desktop_clock::platform
