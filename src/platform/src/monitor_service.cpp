#include "desktop_clock/platform/monitor_service.hpp"

#include <shellscalingapi.h>
#include <winreg.h>

#include <algorithm>
#include <cstring>
#include <mutex>
#include <string_view>
#include <unordered_map>

#include "desktop_clock/core/settings/monitor_identity.hpp"

namespace desktop_clock::platform {
namespace {

constexpr int kMdtEffectiveDpi = 0;
constexpr DWORD kMonitorInfoPrimary = 0x00000001;

std::string wide_to_utf8(const wchar_t* text) {
  if (text == nullptr || text[0] == L'\0') {
    return {};
  }
  const int length = WideCharToMultiByte(CP_UTF8, 0, text, -1, nullptr, 0, nullptr, nullptr);
  if (length <= 1) {
    return {};
  }
  std::string result(static_cast<std::size_t>(length - 1), '\0');
  WideCharToMultiByte(CP_UTF8, 0, text, -1, result.data(), length - 1, nullptr, nullptr);
  return result;
}

std::string trim_copy(std::string text) {
  auto space = [](char c) {
    return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\f' || c == '\v';
  };
  std::size_t start = 0;
  std::size_t end = text.size();
  while (start < end && space(text[start])) {
    ++start;
  }
  while (end > start && space(text[end - 1])) {
    --end;
  }
  return text.substr(start, end - start);
}

bool equals_ignore_ascii_case(std::string_view left, std::string_view right) {
  if (left.size() != right.size()) {
    return false;
  }
  auto lower = [](char c) {
    return (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c;
  };
  for (std::size_t i = 0; i < left.size(); ++i) {
    if (lower(left[i]) != lower(right[i])) {
      return false;
    }
  }
  return true;
}

std::string friendly_name_for(const std::wstring& device_name) {
  DISPLAY_DEVICEW device{};
  device.cb = sizeof(device);
  if (EnumDisplayDevicesW(device_name.c_str(), 0, &device, EDD_GET_DEVICE_INTERFACE_NAME) ==
      FALSE) {
    return wide_to_utf8(device_name.c_str());
  }
  DISPLAY_DEVICEW monitor{};
  monitor.cb = sizeof(monitor);
  if (EnumDisplayDevicesW(device_name.c_str(), 0, &monitor, 0) != FALSE &&
      monitor.DeviceString[0] != L'\0') {
    const std::string name = trim_copy(wide_to_utf8(monitor.DeviceString));
    if (!name.empty()) {
      return name;
    }
  }
  const std::string fallback = trim_copy(wide_to_utf8(device.DeviceString));
  return fallback.empty() ? wide_to_utf8(device_name.c_str()) : fallback;
}

std::uint32_t monitor_dpi(HMONITOR monitor) {
  UINT dpi_x = 0;
  UINT dpi_y = 0;
  if (SUCCEEDED(GetDpiForMonitor(monitor, static_cast<MONITOR_DPI_TYPE>(kMdtEffectiveDpi), &dpi_x,
                                 &dpi_y)) &&
      dpi_x > 0) {
    return static_cast<std::uint32_t>(dpi_x);
  }
  return 96;
}

// Reads the display's EDID from the device's registry key and turns it into a
// stable hardware key. The interface path from EnumDisplayDevicesW looks like
// "\\?\DISPLAY#DELA09B#5&1234&0&UID4352#{e6f07b5f-...}"; the registry subkey
// is the same path without the prefix and interface GUID, with '\' separators.
std::string read_edid_stable_id(const std::wstring& device_name) {
  DISPLAY_DEVICEW device{};
  device.cb = sizeof(device);
  if (EnumDisplayDevicesW(device_name.c_str(), 0, &device, EDD_GET_DEVICE_INTERFACE_NAME) ==
      FALSE) {
    return {};
  }
  std::wstring path = device.DeviceID;
  if (path.rfind(L"\\\\?\\", 0) == 0) {
    path.erase(0, 4);
  }
  const std::size_t interface_guid = path.find(L"#{");
  if (interface_guid != std::wstring::npos) {
    path.resize(interface_guid);
  }
  while (!path.empty() && path.back() == L'#') {
    path.pop_back();
  }
  for (wchar_t& character : path) {
    if (character == L'#') {
      character = L'\\';
    }
  }
  if (path.empty()) {
    return {};
  }
  const std::wstring key_path =
      L"SYSTEM\\CurrentControlSet\\Enum\\" + path + L"\\Device Parameters";
  HKEY key = nullptr;
  if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, key_path.c_str(), 0, KEY_READ, &key) != ERROR_SUCCESS) {
    return {};
  }
  std::string result;
  DWORD type = 0;
  DWORD bytes = 0;
  if (RegQueryValueExW(key, L"EDID", nullptr, &type, nullptr, &bytes) == ERROR_SUCCESS &&
      type == REG_BINARY && bytes >= 128 && bytes <= 4096) {
    std::vector<std::uint8_t> data(bytes);
    if (RegQueryValueExW(key, L"EDID", nullptr, &type, data.data(), &bytes) == ERROR_SUCCESS) {
      result = core::settings::monitor_stable_key_from_edid(data.data(), bytes);
    }
  }
  RegCloseKey(key);
  return result;
}

// EDID does not change while a device stays attached, so each device's key is
// looked up once per process.
std::string stable_id_for_device(const std::wstring& device_name) {
  static std::mutex mutex;
  static std::unordered_map<std::wstring, std::string> cache;
  std::lock_guard<std::mutex> lock(mutex);
  const auto found = cache.find(device_name);
  if (found != cache.end()) {
    return found->second;
  }
  std::string key = read_edid_stable_id(device_name);
  cache.emplace(device_name, key);
  return key;
}

}  // namespace

int rect_width(const RECT& rect) {
  return rect.right - rect.left;
}

int rect_height(const RECT& rect) {
  return rect.bottom - rect.top;
}

bool rect_contains_point(const RECT& rect, int x, int y) {
  return x >= rect.left && x < rect.right && y >= rect.top && y < rect.bottom;
}

bool rect_intersects(const RECT& left, const RECT& right) {
  return left.left < right.right && left.right > right.left && left.top < right.bottom &&
         left.bottom > right.top;
}

std::vector<MonitorInfo> get_monitors() {
  struct Collector {
    std::vector<MonitorInfo> monitors;
  } collector;

  EnumDisplayMonitors(
      nullptr, nullptr,
      [](HMONITOR monitor, HDC, LPRECT, LPARAM data) -> BOOL {
        auto* output = reinterpret_cast<Collector*>(data);
        MONITORINFOEXW info{};
        info.cbSize = sizeof(info);
        if (GetMonitorInfoW(monitor, &info) == FALSE) {
          return TRUE;
        }
        MonitorInfo item;
        item.device_name = wide_to_utf8(info.szDevice);
        item.stable_id = stable_id_for_device(info.szDevice);
        item.friendly_name = friendly_name_for(info.szDevice);
        item.bounds = RECT{info.rcMonitor.left, info.rcMonitor.top, info.rcMonitor.right,
                           info.rcMonitor.bottom};
        item.work_area = RECT{info.rcWork.left, info.rcWork.top, info.rcWork.right,
                              info.rcWork.bottom};
        item.dpi = monitor_dpi(monitor);
        item.is_primary = (info.dwFlags & kMonitorInfoPrimary) != 0;
        item.ordinal = 0;
        output->monitors.push_back(std::move(item));
        return TRUE;
      },
      reinterpret_cast<LPARAM>(&collector));

  auto& monitors = collector.monitors;
  std::sort(monitors.begin(), monitors.end(), [](const MonitorInfo& left, const MonitorInfo& right) {
    if (left.bounds.left != right.bounds.left) {
      return left.bounds.left < right.bounds.left;
    }
    return left.bounds.top < right.bounds.top;
  });
  for (std::size_t i = 0; i < monitors.size(); ++i) {
    monitors[i].ordinal = static_cast<int>(i) + 1;
  }

  if (monitors.empty()) {
    const int width = std::max(1, static_cast<int>(GetSystemMetrics(SM_CXSCREEN)));
    const int height = std::max(1, static_cast<int>(GetSystemMetrics(SM_CYSCREEN)));
    MonitorInfo fallback;
    fallback.device_name = "PRIMARY";
    fallback.friendly_name = "Primary display";
    fallback.stable_id =
        core::settings::monitor_fallback_stable_key(fallback.friendly_name, width, height);
    fallback.bounds = RECT{0, 0, width, height};
    fallback.work_area = fallback.bounds;
    fallback.dpi = 96;
    fallback.is_primary = true;
    fallback.ordinal = 1;
    monitors.push_back(std::move(fallback));
  }
  return monitors;
}

MonitorInfo get_primary(const std::vector<MonitorInfo>& monitors) {
  for (const MonitorInfo& monitor : monitors) {
    if (monitor.is_primary) {
      return monitor;
    }
  }
  if (!monitors.empty()) {
    return monitors.front();
  }
  return get_monitors().front();
}

MonitorResolution resolve_monitor(const std::vector<MonitorInfo>& monitors,
                                  const std::optional<std::string>& target_device_name,
                                  const RECT* saved_bounds, bool prefer_primary) {
  MonitorResolution result;
  if (monitors.empty()) {
    result.monitor = get_primary(monitors);
    result.preferred_available = false;
    return result;
  }

  if (prefer_primary) {
    result.monitor = get_primary(monitors);
    result.preferred_available =
        !target_device_name.has_value() || target_device_name->empty() ||
        equals_ignore_ascii_case(*target_device_name, result.monitor.device_name);
    return result;
  }

  if (target_device_name.has_value() && !target_device_name->empty()) {
    for (const MonitorInfo& monitor : monitors) {
      if (equals_ignore_ascii_case(monitor.device_name, *target_device_name)) {
        result.monitor = monitor;
        result.preferred_available = true;
        return result;
      }
    }
  }

  if (saved_bounds != nullptr && saved_bounds->right > saved_bounds->left) {
    const int centre_x = saved_bounds->left + (rect_width(*saved_bounds) / 2);
    const int centre_y = saved_bounds->top + (rect_height(*saved_bounds) / 2);
    for (const MonitorInfo& monitor : monitors) {
      if (rect_contains_point(monitor.bounds, centre_x, centre_y)) {
        result.monitor = monitor;
        result.preferred_available = false;
        return result;
      }
    }
    for (const MonitorInfo& monitor : monitors) {
      if (rect_intersects(monitor.bounds, *saved_bounds)) {
        result.monitor = monitor;
        result.preferred_available = false;
        return result;
      }
    }
  }

  result.monitor = get_primary(monitors);
  result.preferred_available = false;
  return result;
}

MonitorInfo get_monitor_at(const std::vector<MonitorInfo>& monitors, int x, int y) {
  if (monitors.empty()) {
    return get_primary(monitors);
  }
  MonitorInfo nearest = monitors.front();
  long long nearest_distance = -1;
  for (const MonitorInfo& monitor : monitors) {
    if (rect_contains_point(monitor.bounds, x, y)) {
      return monitor;
    }
    const long long dx =
        x < monitor.bounds.left ? monitor.bounds.left - x
                                : (x >= monitor.bounds.right ? x - monitor.bounds.right + 1 : 0);
    const long long dy =
        y < monitor.bounds.top ? monitor.bounds.top - y
                               : (y >= monitor.bounds.bottom ? y - monitor.bounds.bottom + 1 : 0);
    const long long distance = (dx * dx) + (dy * dy);
    if (nearest_distance < 0 || distance < nearest_distance) {
      nearest_distance = distance;
      nearest = monitor;
    }
  }
  return nearest;
}

RECT ensure_visible_rect(const RECT& bounds, const MonitorInfo& monitor, int margin) {
  const RECT screen = monitor.bounds;
  const int width = std::min(rect_width(bounds), std::max(1, rect_width(screen) - margin));
  const int height = std::min(rect_height(bounds), std::max(1, rect_height(screen) - margin));
  const int min_x = static_cast<int>(screen.left) + margin;
  const int min_y = static_cast<int>(screen.top) + margin;
  const int max_x =
      std::max(min_x, static_cast<int>(screen.right) - width - margin);
  const int max_y =
      std::max(min_y, static_cast<int>(screen.bottom) - height - margin);
  const int x = std::clamp(static_cast<int>(bounds.left), min_x, max_x);
  const int y = std::clamp(static_cast<int>(bounds.top), min_y, max_y);
  return RECT{x, y, x + width, y + height};
}

POINT default_monitor_position(const MonitorInfo& monitor, int width, int height,
                               int margin_right, int margin_top) {
  (void)height;
  const RECT work = monitor.work_area;
  int x = static_cast<int>(work.right) - width - margin_right;
  int y = static_cast<int>(work.top) + margin_top;
  x = std::max(static_cast<int>(work.left), x);
  y = std::max(static_cast<int>(work.top), y);
  return POINT{x, y};
}

}  // namespace desktop_clock::platform
