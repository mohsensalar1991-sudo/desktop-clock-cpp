#pragma once

#include <windows.h>

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace desktop_clock::platform {

struct MonitorInfo {
  std::string device_name;    // UTF-8 GDI name, e.g. "\\.\DISPLAY1"
  std::string stable_id;      // Hardware identity from EDID, or a name+size fallback
  std::string friendly_name;  // UTF-8 description
  RECT bounds{};
  RECT work_area{};
  std::uint32_t dpi = 96;
  bool is_primary = false;
  int ordinal = 1;
};

std::vector<MonitorInfo> get_monitors();
MonitorInfo get_primary(const std::vector<MonitorInfo>& monitors);

struct MonitorResolution {
  MonitorInfo monitor;
  bool preferred_available = false;
};

MonitorResolution resolve_monitor(const std::vector<MonitorInfo>& monitors,
                                  const std::optional<std::string>& target_device_name,
                                  const RECT* saved_bounds, bool prefer_primary);

MonitorInfo get_monitor_at(const std::vector<MonitorInfo>& monitors, int x, int y);

// Keeps a rectangle inside a monitor's full bounds.
RECT ensure_visible_rect(const RECT& bounds, const MonitorInfo& monitor, int margin = 0);

// Upper-right default position, offset by the configured margins.
POINT default_monitor_position(const MonitorInfo& monitor, int width, int height,
                               int margin_right, int margin_top);

bool rect_contains_point(const RECT& rect, int x, int y);
bool rect_intersects(const RECT& left, const RECT& right);
int rect_width(const RECT& rect);
int rect_height(const RECT& rect);

}  // namespace desktop_clock::platform
