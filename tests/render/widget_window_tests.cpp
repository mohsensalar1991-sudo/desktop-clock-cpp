#include "test_framework.hpp"

#include <windows.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>

#include "desktop_clock/core/datetime.hpp"
#include "desktop_clock/core/settings/analog_settings.hpp"
#include "desktop_clock/core/settings/default_settings.hpp"
#include "desktop_clock/platform/widget_window.hpp"
#include "desktop_clock/render/clock_renderer.hpp"

namespace render = desktop_clock::render;
namespace settings = desktop_clock::core::settings;
namespace platform = desktop_clock::platform;
using desktop_clock::core::DateTime;

namespace {

settings::AppSettings test_settings() {
  settings::AppSettings app = settings::create_default_settings();
  app.appearance.fixed_size = true;
  app.clock.show_seconds = false;
  app.clock.colon_blink = false;
  return app;
}

void pump_messages(int milliseconds) {
  const ULONGLONG deadline = GetTickCount64() + static_cast<ULONGLONG>(milliseconds);
  while (GetTickCount64() < deadline) {
    MSG message{};
    while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE) != FALSE) {
      TranslateMessage(&message);
      DispatchMessageW(&message);
    }
    Sleep(5);
  }
}

void pump_until(const std::function<bool()>& condition, int timeout_ms) {
  const ULONGLONG deadline = GetTickCount64() + static_cast<ULONGLONG>(timeout_ms);
  while (!condition() && GetTickCount64() < deadline) {
    MSG message{};
    while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE) != FALSE) {
      TranslateMessage(&message);
      DispatchMessageW(&message);
    }
    Sleep(5);
  }
}

struct ApplyRecord {
  int calls = 0;
  HWND hwnd = nullptr;
  int x = 0;
  int y = 0;
  std::uint8_t opacity = 0;
  int width = 0;
  int height = 0;
};

}  // namespace

TEST_CASE(widget_window_styles_opacity_position_and_initial_frame) {
  render::ClockRenderer renderer;
  CHECK(renderer.ready());
  settings::AppSettings app = test_settings();
  app.appearance.window_opacity = 80;
  platform::WidgetWindow window(GetModuleHandleW(nullptr), renderer, app);

  ApplyRecord record;
  window.set_layered_applier([&](HWND hwnd, const render::RenderSurface& surface, int x, int y,
                                 std::uint8_t opacity) {
    ++record.calls;
    record.hwnd = hwnd;
    record.x = x;
    record.y = y;
    record.opacity = opacity;
    record.width = surface.width();
    record.height = surface.height();
    return true;
  });
  window.set_now_provider_for_test([] { return DateTime(2026, 12, 17, 12, 45, 32); });

  CHECK(window.initialize());
  CHECK(window.handle() != nullptr);
  CHECK_EQ(record.calls, 1);
  CHECK_EQ(record.hwnd, window.handle());
  CHECK_EQ(record.opacity, static_cast<std::uint8_t>(204));
  CHECK_EQ(record.width, window.current_frame().width);
  CHECK_EQ(record.height, window.current_frame().height);

  const LONG_PTR ex_style = GetWindowLongPtrW(window.handle(), GWL_EXSTYLE);
  CHECK((ex_style & WS_EX_LAYERED) != 0);
  CHECK((ex_style & WS_EX_TOOLWINDOW) != 0);
  CHECK((ex_style & WS_EX_NOACTIVATE) != 0);
  CHECK((ex_style & WS_EX_APPWINDOW) == 0);

  const LONG_PTR style = GetWindowLongPtrW(window.handle(), GWL_STYLE);
  CHECK((style & WS_VISIBLE) != 0);

  POINT origin{0, 0};
  HMONITOR monitor = MonitorFromPoint(origin, MONITOR_DEFAULTTOPRIMARY);
  MONITORINFO info{};
  info.cbSize = sizeof(info);
  CHECK(GetMonitorInfoW(monitor, &info) != FALSE);
  const int expected_x = std::max(static_cast<int>(info.rcWork.left),
                                  static_cast<int>(info.rcWork.right) -
                                      window.current_frame().width -
                                      app.monitor.default_margin_right);
  const int expected_y = std::max(static_cast<int>(info.rcWork.top),
                                  static_cast<int>(info.rcWork.top) +
                                      app.monitor.default_margin_top);
  CHECK_EQ(record.x, expected_x);
  CHECK_EQ(record.y, expected_y);

  window.destroy();
  CHECK(window.handle() == nullptr);
}

TEST_CASE(failed_layered_update_retries_three_times_then_stops) {
  render::ClockRenderer renderer;
  settings::AppSettings app = test_settings();
  platform::WidgetWindow window(GetModuleHandleW(nullptr), renderer, app);
  int applies = 0;
  window.set_layered_applier([&](HWND, const render::RenderSurface&, int, int, std::uint8_t) {
    ++applies;
    return false;
  });
  window.set_now_provider_for_test([] { return DateTime(2026, 12, 17, 12, 45, 32); });
  CHECK_EQ(window.retry_interval_ms(), 1000);
  window.set_retry_interval_ms_for_test(20);

  CHECK(window.initialize());
  CHECK_EQ(applies, 1);
  CHECK(window.retry_pending());

  pump_until([&] { return !window.retry_pending(); }, 3000);
  CHECK_EQ(applies, 4);
  CHECK(!window.retry_pending());

  pump_messages(150);
  CHECK_EQ(applies, 4);
}

TEST_CASE(failed_frame_is_retried_on_next_render_then_skipped_when_unchanged) {
  render::ClockRenderer renderer;
  settings::AppSettings app = test_settings();
  platform::WidgetWindow window(GetModuleHandleW(nullptr), renderer, app);
  int applies = 0;
  bool result = false;
  window.set_layered_applier([&](HWND, const render::RenderSurface&, int, int, std::uint8_t) {
    ++applies;
    return result;
  });
  window.set_now_provider_for_test([] { return DateTime(2026, 12, 17, 12, 45, 32); });
  CHECK(window.initialize());
  CHECK_EQ(applies, 1);

  result = true;
  window.request_render(false);
  CHECK_EQ(applies, 2);
  CHECK(!window.retry_pending());

  window.request_render(false);
  CHECK_EQ(applies, 2);
}

TEST_CASE(redraws_only_when_the_displayed_text_changes) {
  render::ClockRenderer renderer;
  settings::AppSettings app = test_settings();
  app.clock.show_seconds = true;
  platform::WidgetWindow window(GetModuleHandleW(nullptr), renderer, app);
  int applies = 0;
  window.set_layered_applier([&](HWND, const render::RenderSurface&, int, int, std::uint8_t) {
    ++applies;
    return true;
  });
  DateTime current(2026, 12, 17, 12, 45, 32);
  window.set_now_provider_for_test([&] { return current; });
  CHECK(window.initialize());
  CHECK_EQ(applies, 1);

  window.request_render(false);
  CHECK_EQ(applies, 1);

  current = DateTime(2026, 12, 17, 12, 45, 33);
  window.request_render(false);
  CHECK_EQ(applies, 2);

  window.request_render(false);
  CHECK_EQ(applies, 2);
}

TEST_CASE(hidden_by_settings_starts_without_showing_the_window) {
  render::ClockRenderer renderer;
  settings::AppSettings app = test_settings();
  app.window.visible = false;
  platform::WidgetWindow window(GetModuleHandleW(nullptr), renderer, app);
  int applies = 0;
  window.set_layered_applier([&](HWND, const render::RenderSurface&, int, int, std::uint8_t) {
    ++applies;
    return true;
  });
  window.set_now_provider_for_test([] { return DateTime(2026, 12, 17, 12, 45, 32); });
  CHECK(window.initialize());
  CHECK(window.handle() != nullptr);
  CHECK_EQ(applies, 1);
  const LONG_PTR style = GetWindowLongPtrW(window.handle(), GWL_STYLE);
  CHECK((style & WS_VISIBLE) == 0);
}

TEST_CASE(destroy_cleans_the_window_and_stops_timers) {
  render::ClockRenderer renderer;
  settings::AppSettings app = test_settings();
  platform::WidgetWindow window(GetModuleHandleW(nullptr), renderer, app);
  window.set_layered_applier(
      [](HWND, const render::RenderSurface&, int, int, std::uint8_t) { return true; });
  window.set_now_provider_for_test([] { return DateTime(2026, 12, 17, 12, 45, 32); });
  CHECK(window.initialize());
  HWND handle = window.handle();
  CHECK(handle != nullptr);
  window.destroy();
  CHECK(window.handle() == nullptr);
  CHECK(IsWindow(handle) == FALSE);
  CHECK(!window.retry_pending());
}

TEST_CASE(window_actions_update_settings_styles_and_persist) {
  render::ClockRenderer renderer;
  settings::AppSettings app = test_settings();
  platform::WidgetWindow window(GetModuleHandleW(nullptr), renderer, app);
  window.set_layered_applier(
      [](HWND, const render::RenderSurface&, int, int, std::uint8_t) { return true; });
  window.set_now_provider_for_test([] { return DateTime(2026, 12, 17, 12, 45, 32); });
  int saves = 0;
  window.set_save_callback([&](settings::AppSettings&) {
    ++saves;
    return true;
  });
  CHECK(window.initialize());
  CHECK(window.handle() != nullptr);

  window.set_click_through(true);
  CHECK(window.settings().window.click_through);
  LONG_PTR ex_style = GetWindowLongPtrW(window.handle(), GWL_EXSTYLE);
  CHECK((ex_style & WS_EX_TRANSPARENT) != 0);
  CHECK((ex_style & WS_EX_LAYERED) != 0);
  CHECK((ex_style & WS_EX_TOOLWINDOW) != 0);
  CHECK_EQ(saves, 1);

  window.set_click_through(false);
  CHECK(!window.settings().window.click_through);
  ex_style = GetWindowLongPtrW(window.handle(), GWL_EXSTYLE);
  CHECK((ex_style & WS_EX_TRANSPARENT) == 0);
  CHECK((ex_style & WS_EX_LAYERED) != 0);
  CHECK_EQ(saves, 2);

  window.set_position_locked(true);
  CHECK(window.settings().window.position_locked);
  CHECK_EQ(saves, 3);

  window.set_user_visible(false);
  CHECK(!window.is_user_visible());
  CHECK(!window.settings().window.visible);
  const LONG_PTR hidden_style = GetWindowLongPtrW(window.handle(), GWL_STYLE);
  CHECK((hidden_style & WS_VISIBLE) == 0);
  CHECK_EQ(saves, 4);

  window.set_user_visible(true);
  CHECK(window.is_user_visible());
  CHECK(window.settings().window.visible);
  const LONG_PTR shown_style = GetWindowLongPtrW(window.handle(), GWL_STYLE);
  CHECK((shown_style & WS_VISIBLE) != 0);
  CHECK_EQ(saves, 5);

  window.toggle_user_visible();
  CHECK(!window.is_user_visible());
  CHECK_EQ(saves, 6);
  window.toggle_user_visible();
  CHECK(window.is_user_visible());
  CHECK_EQ(saves, 7);
}

TEST_CASE(always_on_top_toggles_the_topmost_style) {
  render::ClockRenderer renderer;
  settings::AppSettings app = test_settings();
  platform::WidgetWindow window(GetModuleHandleW(nullptr), renderer, app);
  window.set_layered_applier(
      [](HWND, const render::RenderSurface&, int, int, std::uint8_t) { return true; });
  window.set_now_provider_for_test([] { return DateTime(2026, 12, 17, 12, 45, 32); });
  CHECK(window.initialize());

  bool is_topmost = false;
  for (int attempt = 0; attempt < 20 && !is_topmost; ++attempt) {
    window.set_always_on_top(true);
    const LONG_PTR style = GetWindowLongPtrW(window.handle(), GWL_EXSTYLE);
    is_topmost = (style & WS_EX_TOPMOST) != 0;
    if (!is_topmost) {
      Sleep(100);
    }
  }
  CHECK(is_topmost);
  CHECK(window.settings().window.always_on_top);

  window.set_always_on_top(false);
  const LONG_PTR cleared = GetWindowLongPtrW(window.handle(), GWL_EXSTYLE);
  CHECK((cleared & WS_EX_TOPMOST) == 0);
  CHECK(!window.settings().window.always_on_top);
}

TEST_CASE(right_click_on_widget_invokes_the_context_menu_callback) {
  render::ClockRenderer renderer;
  settings::AppSettings app = test_settings();
  platform::WidgetWindow window(GetModuleHandleW(nullptr), renderer, app);
  window.set_layered_applier(
      [](HWND, const render::RenderSurface&, int, int, std::uint8_t) { return true; });
  window.set_now_provider_for_test([] { return DateTime(2026, 12, 17, 12, 45, 32); });
  int menus = 0;
  window.set_context_menu_callback([&](HWND, POINT) { ++menus; });
  CHECK(window.initialize());
  SendMessageW(window.handle(), WM_RBUTTONUP, 0, 0);
  CHECK_EQ(menus, 1);
}

TEST_CASE(analog_widget_redraws_only_when_hands_change) {
  render::ClockRenderer renderer;
  settings::AppSettings app = test_settings();
  settings::AnalogClockSettings analog;
  analog.display = settings::ClockDisplayMode::Analog;
  analog.face = settings::AnalogFaceDesign::Minimal;
  analog.numbers = settings::AnalogNumberMode::Four;
  analog.show_second_hand = true;
  platform::WidgetWindow window(GetModuleHandleW(nullptr), renderer, app);
  window.set_analog_settings(analog);
  int applies = 0;
  window.set_layered_applier([&](HWND, const render::RenderSurface&, int, int, std::uint8_t) {
    ++applies;
    return true;
  });
  DateTime current(2026, 12, 17, 12, 45, 32);
  window.set_now_provider_for_test([&] { return current; });
  CHECK(window.initialize());
  CHECK_EQ(applies, 1);
  CHECK(window.current_frame().analog.visible);

  window.request_render(false);
  CHECK_EQ(applies, 1);

  current = DateTime(2026, 12, 17, 12, 45, 33);
  window.request_render(false);
  CHECK_EQ(applies, 2);

  analog.show_second_hand = false;
  window.apply_displayed_settings(app, analog);
  CHECK_EQ(applies, 3);
  CHECK(!window.current_frame().analog.show_second_hand);

  current = DateTime(2026, 12, 17, 12, 45, 59);
  window.request_render(false);
  CHECK_EQ(applies, 3);

  current = DateTime(2026, 12, 17, 12, 46, 0);
  window.request_render(false);
  CHECK_EQ(applies, 4);

  analog.display = settings::ClockDisplayMode::Digital;
  window.apply_displayed_settings(app, analog);
  CHECK(window.current_frame().analog.visible == false);
  CHECK_EQ(window.analog_settings().display, settings::ClockDisplayMode::Digital);
}

TEST_CASE(analog_widget_drag_across_monitors_rebuilds_at_target_dpi) {
  render::ClockRenderer renderer;
  settings::AppSettings app = test_settings();
  app.monitor.keep_on_screen = true;
  settings::AnalogClockSettings analog;
  analog.display = settings::ClockDisplayMode::Analog;
  analog.face = settings::AnalogFaceDesign::Classic;
  analog.size_px = 220;
  platform::WidgetWindow window(GetModuleHandleW(nullptr), renderer, app);
  window.set_analog_settings(analog);

  platform::MonitorInfo primary;
  primary.device_name = "\\\\.\\DISPLAY1";
  primary.friendly_name = "Primary";
  primary.bounds = RECT{0, 0, 1920, 1080};
  primary.work_area = RECT{0, 0, 1920, 1040};
  primary.dpi = 96;
  primary.is_primary = true;
  platform::MonitorInfo secondary;
  secondary.device_name = "\\\\.\\DISPLAY2";
  secondary.friendly_name = "Secondary";
  secondary.bounds = RECT{1920, 0, 4480, 1440};
  secondary.work_area = RECT{1920, 0, 4480, 1400};
  secondary.dpi = 144;
  secondary.is_primary = false;
  secondary.ordinal = 2;
  window.set_monitors_provider_for_test([&] {
    return std::vector<platform::MonitorInfo>{primary, secondary};
  });

  int applies = 0;
  window.set_layered_applier([&](HWND, const render::RenderSurface&, int, int, std::uint8_t) {
    ++applies;
    return true;
  });
  window.set_now_provider_for_test([] { return DateTime(2026, 12, 17, 12, 45, 32); });
  POINT cursor{0, 0};
  window.set_cursor_provider_for_test([&] { return cursor; });
  int saves = 0;
  window.set_save_callback([&](settings::AppSettings&) {
    ++saves;
    return true;
  });
  CHECK(window.initialize());
  CHECK(window.current_monitor().device_name == "\\\\.\\DISPLAY1");
  CHECK_EQ(window.current_frame().scale, 1.0f);
  CHECK_EQ(window.current_frame().analog.bounds.width, 220);
  CHECK(applies >= 1);

  const RECT bounds = window.widget_bounds();
  const int start_x = bounds.left + 100;
  const int start_y = bounds.top + 100;
  cursor = POINT{start_x, start_y};
  SendMessageW(window.handle(), WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(start_x, start_y));
  cursor = POINT{1920 + 300, 300};
  SendMessageW(window.handle(), WM_MOUSEMOVE, MK_LBUTTON,
               MAKELPARAM(cursor.x, cursor.y));
  CHECK(window.current_monitor().device_name == "\\\\.\\DISPLAY2");
  CHECK_EQ(window.current_monitor().dpi, 144u);
  CHECK_EQ(window.current_frame().scale, 1.5f);
  CHECK_EQ(window.current_frame().analog.bounds.width, 330);
  SendMessageW(window.handle(), WM_LBUTTONUP, 0, MAKELPARAM(cursor.x, cursor.y));
  CHECK(saves >= 1);
  CHECK(window.settings().monitor.x.has_value());
  CHECK(window.settings().monitor.y.has_value());
  CHECK(window.settings().monitor.target_device_name ==
        std::optional<std::string>("\\\\.\\DISPLAY2"));
}
