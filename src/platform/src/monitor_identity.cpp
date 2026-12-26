#include "desktop_clock/platform/monitor_identity.hpp"

#include <utility>

namespace desktop_clock::platform {

std::vector<core::settings::MonitorIdentityEntry> monitor_identity_entries(
    const std::vector<MonitorInfo>& monitors) {
  std::vector<core::settings::MonitorIdentityEntry> entries;
  entries.reserve(monitors.size());
  for (const MonitorInfo& monitor : monitors) {
    if (monitor.device_name.empty()) {
      continue;
    }
    core::settings::MonitorIdentityEntry entry;
    entry.device_name = monitor.device_name;
    entry.friendly_name = monitor.friendly_name;
    entry.width = rect_width(monitor.bounds);
    entry.height = rect_height(monitor.bounds);
    entry.stable_id =
        monitor.stable_id.empty()
            ? core::settings::monitor_fallback_stable_key(monitor.friendly_name, entry.width,
                                                          entry.height)
            : monitor.stable_id;
    entries.push_back(std::move(entry));
  }
  return entries;
}

MonitorIdentityResolver::MonitorIdentityResolver(std::filesystem::path data_directory)
    : store_(std::move(data_directory)) {}

void MonitorIdentityResolver::load() {
  remembered_ = store_.load();
  loaded_ = true;
}

std::string MonitorIdentityResolver::resolve(const std::string& saved_device_name,
                                             const std::vector<MonitorInfo>& monitors) {
  if (!loaded_) {
    load();
  }
  const std::vector<core::settings::MonitorIdentityEntry> current =
      monitor_identity_entries(monitors);
  const std::vector<core::settings::MonitorIdentityEntry> merged =
      core::settings::MonitorIdentityStore::merge(remembered_, current);
  if (merged != remembered_) {
    store_.save(merged);
    remembered_ = merged;
  }
  return core::settings::MonitorIdentityStore::resolve_device_name(saved_device_name, current,
                                                                   remembered_);
}

}  // namespace desktop_clock::platform
