#include "test_framework.hpp"

#include <windows.h>
#include <dwmapi.h>

#include <atomic>
#include <chrono>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <thread>
#include <vector>

#include "desktop_clock/core/app_identity.hpp"
#include "desktop_clock/core/datetime.hpp"
#include "desktop_clock/core/settings/default_settings.hpp"
#include "desktop_clock/core/settings/monitor_identity.hpp"
#include "desktop_clock/platform/foreground_watcher.hpp"
#include "desktop_clock/platform/hotkey_manager.hpp"
#include "desktop_clock/platform/monitor_identity.hpp"
#include "desktop_clock/platform/monitor_service.hpp"
#include "desktop_clock/platform/single_instance.hpp"
#include "desktop_clock/platform/startup_registration.hpp"
#include "desktop_clock/platform/widget_window.hpp"
#include "desktop_clock/platform/window_utils.hpp"
#include "desktop_clock/render/clock_renderer.hpp"
#include "support/temp_dir.hpp"

namespace core = desktop_clock::core;
namespace settings = desktop_clock::core::settings;
namespace platform = desktop_clock::platform;
namespace render = desktop_clock::render;
using desktop_clock::core::DateTime;

namespace {

constexpr wchar_t kTestWindowClass[] = L"DesktopClockNative.Phase4TestWindow";

void ensure_test_window_class() {
  WNDCLASSEXW window_class{};
  window_class.cbSize = sizeof(window_class);
  window_class.lpfnWndProc = DefWindowProcW;
  window_class.hInstance = GetModuleHandleW(nullptr);
  window_class.lpszClassName = kTestWindowClass;
  RegisterClassExW(&window_class);
}

HWND create_test_window(int x, int y, int width, int height, DWORD ex_style = 0,
                        bool visible = true) {
  ensure_test_window_class();
  return CreateWindowExW(ex_style, kTestWindowClass, L"Phase4Test", WS_POPUP | (visible ? WS_VISIBLE : 0),
                         x, y, width, height, nullptr, nullptr, GetModuleHandleW(nullptr),
                         nullptr);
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

settings::AppSettings test_settings() {
  settings::AppSettings app = settings::create_default_settings();
  app.appearance.fixed_size = true;
  app.clock.show_seconds = false;
  app.clock.colon_blink = false;
  return app;
}

platform::MonitorInfo make_monitor(std::string device, int left, int top, int right, int bottom,
                                   std::uint32_t dpi, bool primary, int ordinal) {
  platform::MonitorInfo monitor;
  monitor.device_name = std::move(device);
  monitor.friendly_name = monitor.device_name;
  monitor.bounds = RECT{left, top, right, bottom};
  monitor.work_area = RECT{left, top, right, bottom - 40};
  monitor.dpi = dpi;
  monitor.is_primary = primary;
  monitor.ordinal = ordinal;
  return monitor;
}

struct ApplyRecord {
  int calls = 0;
  int x = 0;
  int y = 0;
  int width = 0;
  int height = 0;
  std::uint8_t opacity = 0;
};

void install_recorder(platform::WidgetWindow& window, ApplyRecord& record,
                      const bool& should_succeed) {
  window.set_layered_applier([&](HWND, const render::RenderSurface& surface, int x, int y,
                                 std::uint8_t opacity) {
    ++record.calls;
    record.x = x;
    record.y = y;
    record.width = surface.width();
    record.height = surface.height();
    record.opacity = opacity;
    return should_succeed;
  });
}

}  // namespace

TEST_CASE(monitor_service_resolves_targets_and_fallbacks) {
  const platform::MonitorInfo primary =
      make_monitor("PRIMARY", 0, 0, 1920, 1080, 96, true, 1);
  const platform::MonitorInfo secondary =
      make_monitor("\\\\.\\DISPLAY2", 1920, 0, 3840, 1080, 144, false, 2);
  const std::vector<platform::MonitorInfo> monitors = {primary, secondary};

  CHECK_EQ(platform::get_primary(monitors).device_name, std::string("PRIMARY"));

  auto exact = platform::resolve_monitor(monitors, "\\\\.\\DISPLAY2", nullptr, false);
  CHECK_EQ(exact.monitor.device_name, std::string("\\\\.\\DISPLAY2"));
  CHECK(exact.preferred_available);

  RECT saved_on_secondary{2000, 100, 2300, 300};
  auto by_bounds = platform::resolve_monitor(monitors, "\\\\.\\MISSING", &saved_on_secondary, false);
  CHECK_EQ(by_bounds.monitor.device_name, std::string("\\\\.\\DISPLAY2"));
  CHECK(!by_bounds.preferred_available);

  RECT saved_offscreen{9000, 9000, 9300, 9200};
  auto fallback = platform::resolve_monitor(monitors, "\\\\.\\MISSING", &saved_offscreen, false);
  CHECK_EQ(fallback.monitor.device_name, std::string("PRIMARY"));
  CHECK(!fallback.preferred_available);

  auto prefer_primary = platform::resolve_monitor(monitors, "\\\\.\\DISPLAY2", nullptr, true);
  CHECK_EQ(prefer_primary.monitor.device_name, std::string("PRIMARY"));

  const POINT corner = platform::default_monitor_position(secondary, 300, 200, 48, 48);
  CHECK_EQ(corner.x, 3492);
  CHECK_EQ(corner.y, 48);

  const RECT clamped =
      platform::ensure_visible_rect(RECT{3900, -50, 4200, 150}, secondary);
  CHECK_EQ(clamped.left, 3840 - 300);
  CHECK_EQ(clamped.top, 0);

  CHECK_EQ(platform::get_monitor_at(monitors, 2000, 10).device_name,
           std::string("\\\\.\\DISPLAY2"));
  CHECK_EQ(platform::get_monitor_at(monitors, 10, 10).device_name, std::string("PRIMARY"));
}

TEST_CASE(window_utils_ignores_own_clickthrough_and_cloaked_windows) {
  HWND clock = create_test_window(100, 100, 240, 140);
  HWND blocker = create_test_window(120, 120, 240, 140);
  CHECK(clock != nullptr);
  CHECK(blocker != nullptr);
  RECT clock_bounds{};
  CHECK(platform::try_get_window_bounds(clock, clock_bounds));
  const RECT probe_bounds{100, 100, 340, 240};

  BringWindowToTop(blocker);
  pump_messages(30);

  CHECK_EQ(platform::find_covering_window(clock, probe_bounds, 0), blocker);
  CHECK_EQ(platform::find_covering_window(clock, probe_bounds, GetCurrentProcessId()),
           static_cast<HWND>(nullptr));

  platform::set_click_through_style(blocker, true);
  CHECK_EQ(platform::find_covering_window(clock, probe_bounds, 0),
           static_cast<HWND>(nullptr));
  platform::set_click_through_style(blocker, false);
  CHECK_EQ(platform::find_covering_window(clock, probe_bounds, 0), blocker);

  int cloaked = 1;
  const HRESULT cloak_result =
      DwmSetWindowAttribute(blocker, 13 /* DWMWA_CLOAK */, &cloaked, sizeof(cloaked));
  CHECK_EQ(cloak_result, static_cast<HRESULT>(S_OK));
  CHECK(platform::is_window_cloaked(blocker));
  CHECK_EQ(platform::find_covering_window(clock, probe_bounds, 0),
           static_cast<HWND>(nullptr));
  cloaked = 0;
  DwmSetWindowAttribute(blocker, 13 /* DWMWA_CLOAK */, &cloaked, sizeof(cloaked));

  DestroyWindow(blocker);
  DestroyWindow(clock);
  (void)clock_bounds;
}

TEST_CASE(window_utils_identifies_transient_window_classes) {
  CHECK(platform::is_transient_window_class(L"#32768"));
  CHECK(platform::is_transient_window_class(L"tooltips_class32"));
  CHECK(platform::is_transient_window_class(L"TOOLTIPS_CLASS32"));
  CHECK(!platform::is_transient_window_class(L"Notepad"));
  CHECK(!platform::is_transient_window_class(L""));
}

TEST_CASE(hotkey_manager_reports_invalid_and_conflicting_combinations) {
  HWND window = create_test_window(50, 50, 10, 10);
  CHECK(window != nullptr);
  platform::HotkeyManager manager(window);
  int pressed_identifier = 0;
  manager.pressed = [&](int identifier) { pressed_identifier = identifier; };

  settings::HotkeyBindings bindings;
  bindings.show_hide = settings::HotkeySettings{true, 0x07, 0x87, std::nullopt};
  bindings.toggle_click_through = settings::HotkeySettings{true, 0, 0x41, std::nullopt};
  bindings.open_settings = settings::HotkeySettings{};
  manager.apply(bindings);

  CHECK_EQ(manager.failures().size(), static_cast<std::size_t>(1));
  CHECK_EQ(manager.failures()[0].first, platform::HotkeyManager::kHotkeyClickThrough);
  CHECK_CONTAINS(manager.failures()[0].second, "at least one modifier");

  if (manager.is_registered(platform::HotkeyManager::kHotkeyShowHide)) {
    CHECK(manager.handle_message(platform::HotkeyManager::kHotkeyShowHide));
    CHECK_EQ(pressed_identifier, platform::HotkeyManager::kHotkeyShowHide);
    CHECK(!manager.handle_message(platform::HotkeyManager::kHotkeyClickThrough));

    HWND second_window = create_test_window(60, 60, 10, 10);
    platform::HotkeyManager second(second_window);
    second.apply(bindings);
    bool conflict_reported = false;
    for (const auto& failure : second.failures()) {
      if (failure.first == platform::HotkeyManager::kHotkeyShowHide &&
          failure.second.find("already used") != std::string::npos) {
        conflict_reported = true;
      }
    }
    CHECK(conflict_reported);
    DestroyWindow(second_window);
  }

  manager.apply(settings::HotkeyBindings{});
  CHECK(manager.failures().empty());
  DestroyWindow(window);
}

TEST_CASE(single_instance_mutex_and_handover_message) {
  const std::string key = "Local\\DesktopClockNative.Test." +
                          std::to_string(GetCurrentProcessId()) + "." +
                          std::to_string(reinterpret_cast<std::uintptr_t>(&key));
  bool second_is_first = true;
  {
    platform::SingleInstanceGuard first(key, 100);
    CHECK(first.is_first_instance());
    std::thread other([&] {
      platform::SingleInstanceGuard second(key, 100);
      second_is_first = second.is_first_instance();
    });
    other.join();
    CHECK(!second_is_first);
  }
  platform::SingleInstanceGuard after(key, 100);
  CHECK(after.is_first_instance());

  const std::string other_key = key + ".other";
  platform::SingleInstanceGuard different(other_key, 100);
  CHECK(different.is_first_instance());

  const UINT first_message = platform::register_show_message();
  const UINT second_message = platform::register_show_message();
  CHECK(first_message != 0);
  CHECK_EQ(first_message, second_message);
  CHECK(first_message >= 0xC000 && first_message <= 0xFFFF);
  CHECK(!platform::signal_running_instance("Desktop Clock Native [no such window]"));
}

TEST_CASE(two_installations_signal_only_their_own_widget) {
  render::ClockRenderer renderer;
  CHECK(renderer.ready());
  const std::string title_a = core::widget_title_for_data_directory(
      u"C:\\Temp\\DesktopClockNative.Phase4A");
  const std::string title_b = core::widget_title_for_data_directory(
      u"C:\\Temp\\DesktopClockNative.Phase4B");
  CHECK(title_a != title_b);

  settings::AppSettings app = test_settings();
  platform::WidgetWindow widget_a(GetModuleHandleW(nullptr), renderer, app, title_a);
  platform::WidgetWindow widget_b(GetModuleHandleW(nullptr), renderer, app, title_b);
  const bool succeed = true;
  ApplyRecord record_a;
  ApplyRecord record_b;
  install_recorder(widget_a, record_a, succeed);
  install_recorder(widget_b, record_b, succeed);
  widget_a.set_now_provider_for_test([] { return DateTime(2026, 12, 17, 12, 45, 32); });
  widget_b.set_now_provider_for_test([] { return DateTime(2026, 12, 17, 12, 45, 32); });
  const UINT message = platform::register_show_message();
  widget_a.set_show_message(message);
  widget_b.set_show_message(message);
  int requested_a = 0;
  int requested_b = 0;
  widget_a.set_settings_requested_callback([&] { ++requested_a; });
  widget_b.set_settings_requested_callback([&] { ++requested_b; });
  CHECK(widget_a.initialize());
  CHECK(widget_b.initialize());
  CHECK(platform::find_widget_window(title_a) == widget_a.handle());
  CHECK(platform::find_widget_window(title_b) == widget_b.handle());

  CHECK(platform::signal_running_instance(title_a));
  pump_until([&] { return requested_a > 0; }, 3000);
  CHECK_EQ(requested_a, 1);
  CHECK_EQ(requested_b, 0);

  CHECK(platform::signal_running_instance(title_b));
  pump_until([&] { return requested_b > 0; }, 3000);
  CHECK_EQ(requested_a, 1);
  CHECK_EQ(requested_b, 1);
}

TEST_CASE(foreground_watcher_normalizes_and_matches_process_names) {
  using platform::ForegroundWatcher;
  CHECK_EQ(ForegroundWatcher::normalize_process_name(" VLC.exe "), std::string("vlc"));
  CHECK_EQ(ForegroundWatcher::normalize_process_name(
               "C:\\Program Files\\VideoLAN\\VLC\\vlc.exe"),
           std::string("vlc"));
  CHECK_EQ(ForegroundWatcher::normalize_process_name("/usr/bin/firefox"),
           std::string("firefox"));

  ForegroundWatcher watcher;
  watcher.set_watched_processes({"VLC", " mpv.exe ", "  "});
  CHECK(watcher.should_hide_for("vlc.exe"));
  CHECK(watcher.should_hide_for("C:\\tools\\MPV.EXE"));
  CHECK(!watcher.should_hide_for("notepad"));
  watcher.set_watched_processes({});
  CHECK(!watcher.should_hide_for("vlc"));
  watcher.start();
  watcher.stop();
}

TEST_CASE(startup_registration_round_trips_and_verifies) {
  const std::string original = platform::get_startup_registration_command();
  if (!original.empty()) {
    // Do not disturb a real registration if this ever runs on a developer machine.
    return;
  }
  const std::string executable = "C:\\Apps\\DesktopClockNative.exe";
  std::string error;
  CHECK(platform::apply_startup_registration(true, executable, true, &error));
  CHECK(platform::get_startup_registration_command().empty());

  CHECK(platform::apply_startup_registration(true, executable, false, &error));
  CHECK(error.empty());
  const std::string stored = platform::get_startup_registration_command();
  CHECK_CONTAINS(stored, "DesktopClockNative.exe");
  CHECK_CONTAINS(stored, "--startup");

  const std::string moved = "D:\\Tools\\DesktopClockNative.exe";
  CHECK(platform::apply_startup_registration(true, moved, false, &error));
  CHECK_CONTAINS(platform::get_startup_registration_command(), "D:\\Tools\\DesktopClockNative.exe");

  CHECK(platform::apply_startup_registration(false, moved, false, &error));
  CHECK(platform::get_startup_registration_command().empty());
}

TEST_CASE(widget_first_frame_uses_target_monitor_dpi) {
  // Regression 7: the first frame uses the DPI of the TARGET monitor.
  render::ClockRenderer renderer;
  settings::AppSettings app = test_settings();
  app.monitor.target = settings::MonitorTarget::Automatic;
  app.monitor.target_device_name = "\\\\.\\DISPLAY9";
  app.monitor.x = 2000;
  app.monitor.y = 100;
  platform::WidgetWindow window(GetModuleHandleW(nullptr), renderer, app);

  platform::MonitorInfo primary = make_monitor("PRIMARY", 0, 0, 1920, 1080, 96, true, 1);
  platform::MonitorInfo target =
      make_monitor("\\\\.\\DISPLAY9", 1920, 0, 3840, 1080, 144, false, 2);
  std::vector<platform::MonitorInfo> monitors = {primary, target};
  window.set_monitors_provider_for_test([&] { return monitors; });
  ApplyRecord record;
  const bool succeed = true;
  install_recorder(window, record, succeed);
  window.set_now_provider_for_test([] { return DateTime(2026, 12, 17, 12, 45, 32); });

  CHECK(window.initialize());
  CHECK_EQ(window.current_monitor().device_name, std::string("\\\\.\\DISPLAY9"));
  CHECK_EQ(window.current_frame().scale, 1.5f);
  CHECK_EQ(record.width, window.current_frame().width);
  CHECK_EQ(record.height, window.current_frame().height);
  CHECK_EQ(record.x, 2000);
  CHECK_EQ(record.y, 100);

  monitors[1].dpi = 120;
  window.request_render(true);
  CHECK_EQ(window.current_frame().scale, 1.25f);
  CHECK_EQ(record.width, window.current_frame().width);
}

TEST_CASE(widget_fallback_never_overwrites_saved_position_and_returns) {
  // Regression 1: fallback position must never overwrite the saved
  // monitor/position (disconnect, hide/show, exit/restart, reconnect).
  render::ClockRenderer renderer;
  settings::AppSettings app = test_settings();
  app.monitor.target = settings::MonitorTarget::Automatic;
  app.monitor.target_device_name = "\\\\.\\DISPLAY2";
  app.monitor.x = 2000;
  app.monitor.y = 100;

  platform::MonitorInfo primary = make_monitor("PRIMARY", 0, 0, 1920, 1080, 96, true, 1);
  platform::MonitorInfo secondary =
      make_monitor("\\\\.\\DISPLAY2", 1920, 0, 3840, 1080, 96, false, 2);

  platform::WidgetWindow window(GetModuleHandleW(nullptr), renderer, app);
  std::vector<platform::MonitorInfo> monitors = {primary, secondary};
  window.set_monitors_provider_for_test([&] { return monitors; });
  ApplyRecord record;
  const bool succeed = true;
  install_recorder(window, record, succeed);
  window.set_now_provider_for_test([] { return DateTime(2026, 12, 17, 12, 45, 32); });
  int saves = 0;
  window.set_save_callback([&](settings::AppSettings&) {
    ++saves;
    return true;
  });

  CHECK(window.initialize());
  CHECK_EQ(window.current_monitor().device_name, std::string("\\\\.\\DISPLAY2"));
  CHECK_EQ(record.x, 2000);
  CHECK_EQ(record.y, 100);

  monitors = {primary};
  window.request_render(true);
  CHECK(window.on_fallback_monitor());
  CHECK_EQ(window.current_monitor().device_name, std::string("PRIMARY"));
  const POINT fallback_corner = platform::default_monitor_position(
      primary, window.current_frame().width, window.current_frame().height,
      app.monitor.default_margin_right, app.monitor.default_margin_top);
  CHECK_EQ(record.x, fallback_corner.x);
  CHECK_EQ(record.y, fallback_corner.y);
  CHECK_EQ(window.settings().monitor.x, std::optional<int>(2000));
  CHECK_EQ(window.settings().monitor.y, std::optional<int>(100));
  CHECK_EQ(window.settings().monitor.target_device_name,
           std::optional<std::string>("\\\\.\\DISPLAY2"));
  CHECK_EQ(saves, 0);

  window.set_user_visible(false);
  window.set_user_visible(true);
  CHECK_EQ(window.settings().monitor.x, std::optional<int>(2000));
  CHECK_EQ(window.settings().monitor.target_device_name,
           std::optional<std::string>("\\\\.\\DISPLAY2"));
  CHECK_EQ(record.x, fallback_corner.x);

  // Simulated exit/restart while the remembered monitor is still gone.
  settings::AppSettings persisted = window.settings();
  platform::WidgetWindow restarted(GetModuleHandleW(nullptr), renderer, persisted);
  restarted.set_monitors_provider_for_test([&] { return monitors; });
  ApplyRecord restart_record;
  install_recorder(restarted, restart_record, succeed);
  restarted.set_now_provider_for_test([] { return DateTime(2026, 12, 17, 12, 45, 32); });
  CHECK(restarted.initialize());
  CHECK(restarted.on_fallback_monitor());
  CHECK_EQ(restart_record.x, fallback_corner.x);
  CHECK_EQ(restarted.settings().monitor.x, std::optional<int>(2000));
  CHECK_EQ(restarted.settings().monitor.target_device_name,
           std::optional<std::string>("\\\\.\\DISPLAY2"));

  // Reconnect: the clock returns to the saved monitor and position.
  monitors = {primary, secondary};
  restarted.request_render(true);
  CHECK(!restarted.on_fallback_monitor());
  CHECK_EQ(restarted.current_monitor().device_name, std::string("\\\\.\\DISPLAY2"));
  CHECK_EQ(restart_record.x, 2000);
  CHECK_EQ(restart_record.y, 100);
  CHECK_EQ(restarted.settings().monitor.x, std::optional<int>(2000));
}

TEST_CASE(widget_time_zone_and_resume_events_redraw_immediately) {
  // Regression 9: time/time-zone changes and resume from sleep refresh at once.
  render::ClockRenderer renderer;
  settings::AppSettings app = test_settings();
  platform::WidgetWindow window(GetModuleHandleW(nullptr), renderer, app);
  ApplyRecord record;
  const bool succeed = true;
  install_recorder(window, record, succeed);
  window.set_now_provider_for_test([] { return DateTime(2026, 12, 17, 12, 45, 32); });
  CHECK(window.initialize());
  CHECK_EQ(record.calls, 1);

  SendMessageW(window.handle(), WM_TIMECHANGE, 0, 0);
  CHECK_EQ(record.calls, 2);
  const WPARAM resume_events[] = {0x0006, 0x0007, 0x0012};
  int expected = 2;
  for (WPARAM event : resume_events) {
    SendMessageW(window.handle(), WM_POWERBROADCAST, event, 0);
    ++expected;
    CHECK_EQ(record.calls, expected);
  }
  SendMessageW(window.handle(), WM_POWERBROADCAST, 0x000A, 0);
  CHECK_EQ(record.calls, expected);
}

TEST_CASE(widget_auto_hide_and_startup_delay_visibility_are_transient) {
  render::ClockRenderer renderer;
  settings::AppSettings app = test_settings();
  platform::WidgetWindow window(GetModuleHandleW(nullptr), renderer, app);
  ApplyRecord record;
  const bool succeed = true;
  install_recorder(window, record, succeed);
  window.set_now_provider_for_test([] { return DateTime(2026, 12, 17, 12, 45, 32); });
  int saves = 0;
  window.set_save_callback([&](settings::AppSettings&) {
    ++saves;
    return true;
  });
  CHECK(window.initialize());
  CHECK(window.is_widget_visible());

  window.set_hidden_for_application(true);
  CHECK(!window.is_widget_visible());
  CHECK(window.is_user_visible());
  CHECK((GetWindowLongPtrW(window.handle(), GWL_STYLE) & WS_VISIBLE) == 0);
  CHECK_EQ(saves, 0);

  window.set_hidden_for_application(false);
  CHECK(window.is_widget_visible());
  CHECK((GetWindowLongPtrW(window.handle(), GWL_STYLE) & WS_VISIBLE) != 0);

  window.set_startup_delay_hidden(true);
  CHECK(!window.is_widget_visible());
  window.set_startup_delay_hidden(false);
  CHECK(window.is_widget_visible());
  CHECK_EQ(saves, 0);
}

TEST_CASE(widget_topmost_guard_backs_off_after_three_covers) {
  // Regression 2 (integration half): a covering window is countered three
  // times within ten seconds and then backed off; covering detection ignores
  // own windows/menus/tooltips/click-through/cloaked windows (window_utils tests).
  render::ClockRenderer renderer;
  settings::AppSettings app = test_settings();
  app.window.always_on_top = true;
  app.startup.raise_over_fullscreen = true;
  platform::WidgetWindow window(GetModuleHandleW(nullptr), renderer, app);
  ApplyRecord record;
  const bool succeed = true;
  install_recorder(window, record, succeed);
  window.set_now_provider_for_test([] { return DateTime(2026, 12, 17, 12, 45, 32); });
  CHECK(window.initialize());

  const RECT bounds = window.widget_bounds();
  HWND blocker = create_test_window(bounds.left - 10, bounds.top - 10,
                                    (bounds.right - bounds.left) + 20,
                                    (bounds.bottom - bounds.top) + 20, WS_EX_TOPMOST);
  CHECK(blocker != nullptr);
  SetWindowPos(blocker, HWND_TOPMOST, bounds.left - 10, bounds.top - 10,
               (bounds.right - bounds.left) + 20, (bounds.bottom - bounds.top) + 20,
               SWP_NOACTIVATE | SWP_SHOWWINDOW);
  pump_messages(30);
  window.set_topmost_ignored_process_for_test(0);

  auto raise_blocker = [&] {
    SetWindowPos(blocker, HWND_TOPMOST, bounds.left - 10, bounds.top - 10,
                 (bounds.right - bounds.left) + 20, (bounds.bottom - bounds.top) + 20,
                 SWP_NOACTIVATE | SWP_SHOWWINDOW);
    pump_messages(20);
  };
  for (int cover = 1; cover <= 3; ++cover) {
    raise_blocker();
    window.force_topmost_guard_tick_for_test();
    CHECK_EQ(window.topmost_raise_count(), cover);
  }
  raise_blocker();
  window.force_topmost_guard_tick_for_test();
  CHECK_EQ(window.topmost_raise_count(), 3);

  DestroyWindow(blocker);
  pump_messages(20);
}

TEST_CASE(monitor_identity_resolver_persists_and_follows_renumbered_display) {
  test_support::TempDir temp;
  platform::MonitorInfo primary = make_monitor("\\\\.\\DISPLAY1", 0, 0, 1920, 1080, 96, true, 1);
  primary.friendly_name = "Primary Panel";
  primary.stable_id = "edid:DEL:A09B:1";
  platform::MonitorInfo secondary =
      make_monitor("\\\\.\\DISPLAY2", 1920, 0, 4480, 1440, 96, false, 2);
  secondary.friendly_name = "DELL U2720Q";
  secondary.stable_id = "edid:DEL:A09B:2";

  platform::MonitorIdentityResolver identity(temp.path());
  identity.load();
  CHECK_EQ(identity.resolve("\\\\.\\DISPLAY2", {primary, secondary}),
           std::string("\\\\.\\DISPLAY2"));
  CHECK(test_support::file_exists(temp.path() / "monitors.json"));
  CHECK(!test_support::file_exists(temp.path() / "settings.json"));
  CHECK(!test_support::file_exists(temp.path() / "settings.ui.json"));

  // Windows renumbers the secondary display after a reboot or cable change.
  platform::MonitorInfo renamed = secondary;
  renamed.device_name = "\\\\.\\DISPLAY3";
  renamed.ordinal = 2;
  platform::MonitorIdentityResolver restarted(temp.path());
  restarted.load();
  CHECK_EQ(restarted.resolve("\\\\.\\DISPLAY2", {primary, renamed}),
           std::string("\\\\.\\DISPLAY3"));
  CHECK(!test_support::file_exists(temp.path() / "settings.json"));
}

TEST_CASE(widget_uses_monitor_name_resolver_for_renumbered_display) {
  test_support::TempDir temp;
  platform::MonitorInfo primary = make_monitor("PRIMARY", 0, 0, 1920, 1080, 96, true, 1);
  primary.friendly_name = "Primary Panel";
  primary.stable_id = "edid:DEL:A09B:1";
  platform::MonitorInfo old_secondary =
      make_monitor("\\\\.\\DISPLAY2", 1920, 0, 4480, 1440, 96, false, 2);
  old_secondary.friendly_name = "DELL U2720Q";
  old_secondary.stable_id = "edid:DEL:A09B:2";
  platform::MonitorInfo renamed_secondary = old_secondary;
  renamed_secondary.device_name = "\\\\.\\DISPLAY3";

  platform::MonitorIdentityResolver identity(temp.path());
  identity.load();
  identity.resolve("\\\\.\\DISPLAY2", {primary, old_secondary});

  render::ClockRenderer renderer;
  settings::AppSettings app = test_settings();
  app.monitor.target = settings::MonitorTarget::Specific;
  app.monitor.target_device_name = "\\\\.\\DISPLAY2";
  app.monitor.target_friendly_name = "DELL U2720Q";
  platform::WidgetWindow window(GetModuleHandleW(nullptr), renderer, app);
  ApplyRecord record;
  const bool succeed = true;
  install_recorder(window, record, succeed);
  window.set_now_provider_for_test([] { return DateTime(2026, 12, 17, 12, 45, 32); });
  std::vector<platform::MonitorInfo> monitors = {primary, renamed_secondary};
  window.set_monitors_provider_for_test([&] { return monitors; });
  window.set_monitor_name_resolver(
      [&](const std::string& saved, const std::vector<platform::MonitorInfo>& available) {
        return identity.resolve(saved, available);
      });
  CHECK(window.initialize());
  CHECK(!window.on_fallback_monitor());
  CHECK_EQ(window.current_monitor().device_name, std::string("\\\\.\\DISPLAY3"));
  CHECK(test_support::file_exists(temp.path() / "monitors.json"));
  CHECK(!test_support::file_exists(temp.path() / "settings.json"));
}

TEST_CASE(platform_monitors_expose_stable_identity_for_every_display) {
  const std::vector<platform::MonitorInfo> monitors = platform::get_monitors();
  CHECK(!monitors.empty());
  const std::vector<settings::MonitorIdentityEntry> entries =
      platform::monitor_identity_entries(monitors);
  CHECK_EQ(entries.size(), monitors.size());
  for (const settings::MonitorIdentityEntry& entry : entries) {
    CHECK(!entry.device_name.empty());
    CHECK(!entry.stable_id.empty());
    CHECK(entry.stable_id.rfind("edid:", 0) == 0 || entry.stable_id.rfind("name:", 0) == 0);
  }
  test_support::TempDir temp;
  platform::MonitorIdentityResolver resolver(temp.path());
  resolver.load();
  CHECK_EQ(resolver.resolve(monitors.front().device_name, monitors),
           monitors.front().device_name);
  CHECK(test_support::file_exists(temp.path() / "monitors.json"));
}

TEST_CASE(widget_double_click_requests_settings) {
  render::ClockRenderer renderer;
  settings::AppSettings app = test_settings();
  platform::WidgetWindow window(GetModuleHandleW(nullptr), renderer, app);
  ApplyRecord record;
  const bool succeed = true;
  install_recorder(window, record, succeed);
  window.set_now_provider_for_test([] { return DateTime(2026, 12, 17, 12, 45, 32); });
  int requested = 0;
  window.set_settings_requested_callback([&] { ++requested; });
  CHECK(window.initialize());
  SendMessageW(window.handle(), WM_LBUTTONDBLCLK, 0, 0);
  CHECK_EQ(requested, 1);
}
