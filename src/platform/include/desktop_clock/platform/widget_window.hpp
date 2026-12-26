#pragma once

#include <windows.h>

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include "desktop_clock/core/datetime.hpp"
#include "desktop_clock/core/settings/analog_settings.hpp"
#include "desktop_clock/core/settings/settings.hpp"
#include "desktop_clock/core/window/topmost_backoff.hpp"
#include "desktop_clock/platform/monitor_service.hpp"
#include "desktop_clock/render/clock_renderer.hpp"

namespace desktop_clock::platform {

using LayeredApplier = std::function<bool(HWND, const render::RenderSurface&, int, int,
                                          std::uint8_t)>;
using SaveCallback = std::function<bool(core::settings::AppSettings&)>;
using ContextMenuCallback = std::function<void(HWND, POINT)>;
using MonitorNameResolver = std::function<std::string(
    const std::string&, const std::vector<MonitorInfo>&)>;

// The layered, no-activate clock widget window: rendering, retry, window
// actions, drag, monitors/DPI placement, topmost guard, auto-hide visibility,
// hotkeys/power refresh hooks and hand-over message handling.
class WidgetWindow {
 public:
  WidgetWindow(HINSTANCE instance, render::ClockRenderer& renderer,
               core::settings::AppSettings settings,
               std::string window_title_utf8 = "Desktop Clock Native");
  ~WidgetWindow();

  WidgetWindow(const WidgetWindow&) = delete;
  WidgetWindow& operator=(const WidgetWindow&) = delete;

  bool initialize();
  void destroy();

  void request_render(bool force = false);

  HWND handle() const noexcept { return hwnd_; }
  const render::WidgetFrame& current_frame() const noexcept { return frame_; }
  const core::settings::AppSettings& settings() const noexcept { return settings_; }
  const MonitorInfo& current_monitor() const noexcept { return current_monitor_; }
  bool on_fallback_monitor() const noexcept { return on_fallback_monitor_; }
  RECT widget_bounds() const noexcept;
  bool is_user_visible() const noexcept { return settings_.window.visible; }
  bool is_widget_visible() const noexcept;
  int topmost_raise_count() const noexcept { return topmost_raise_count_; }

  // Adopts a settings object for display (Apply, Cancel or a live preview)
  // without persisting it. Window styles, visibility and placement follow it.
  void apply_displayed_settings(const core::settings::AppSettings& settings);
  void apply_displayed_settings(const core::settings::AppSettings& settings,
                                const core::settings::AnalogClockSettings& analog);

  void set_analog_settings(const core::settings::AnalogClockSettings& analog);
  const core::settings::AnalogClockSettings& analog_settings() const noexcept {
    return analog_settings_;
  }

  // Re-reads a saved position after Apply: the widget stops holding the
  // fallback placement and re-renders at the stored coordinates.
  void adopt_saved_position();

  void toggle_user_visible();
  void set_user_visible(bool visible);
  void set_position_locked(bool locked);
  void set_always_on_top(bool enabled);
  void set_click_through(bool enabled);
  void set_hidden_for_application(bool hidden);
  void set_startup_delay_hidden(bool hidden);
  void on_foreground_application_changed();

  void set_show_message(UINT message_id) noexcept { show_message_id_ = message_id; }
  void set_monitor_name_resolver(MonitorNameResolver resolver);
  void set_save_callback(SaveCallback callback);
  void set_context_menu_callback(ContextMenuCallback callback);
  void set_settings_requested_callback(std::function<void()> callback);

  // Test seams.
  void set_layered_applier(LayeredApplier applier);
  void set_retry_interval_ms_for_test(int interval_ms);
  void set_now_provider_for_test(std::function<core::DateTime()> provider);
  void set_monitors_provider_for_test(std::function<std::vector<MonitorInfo>()> provider);
  void set_topmost_ignored_process_for_test(DWORD process_id) noexcept {
    topmost_ignored_process_ = process_id;
  }
  void set_cursor_provider_for_test(std::function<POINT()> provider) {
    cursor_provider_ = std::move(provider);
  }
  void force_topmost_guard_tick_for_test();
  int retry_interval_ms() const noexcept { return retry_interval_ms_; }
  bool retry_pending() const noexcept { return retry_timer_active_; }

 private:
  static LRESULT CALLBACK window_proc(HWND window, UINT message, WPARAM wparam, LPARAM lparam);
  LRESULT handle_message(HWND window, UINT message, WPARAM wparam, LPARAM lparam);

  bool render_and_present(bool force);
  void schedule_render_retry();
  void reset_render_retry();
  void arm_ticker();
  void update_visibility();
  void restart_topmost_guard();
  void schedule_display_settle();
  void handle_topmost_tick(HWND window);
  void redraw_after_system_time_change();
  void show_for_handover();

  core::DateTime now() const;
  std::vector<MonitorInfo> monitors() const;
  void apply_click_through_style();
  void apply_always_on_top();
  void persist_settings();
  void finish_drag(bool save_position);
  std::uint8_t current_opacity() const;
  bool start_drag();
  void move_drag_to(int new_x, int new_y);
  void rebuild_for_monitor(const MonitorInfo& monitor);

  HINSTANCE instance_;
  render::ClockRenderer& renderer_;
  core::settings::AppSettings settings_;
  core::settings::AnalogClockSettings analog_settings_;
  std::string window_title_utf8_;
  HWND hwnd_ = nullptr;
  bool class_registered_ = false;
  bool user_visible_ = true;
  bool hidden_for_application_ = false;
  bool hidden_for_startup_delay_ = false;
  bool rendering_ = false;
  UINT show_message_id_ = 0;

  float scale_ = 1.0f;
  render::RenderSurface surface_;
  render::WidgetFrame frame_;
  std::string last_signature_;
  int pos_x_ = 0;
  int pos_y_ = 0;
  MonitorInfo current_monitor_;
  bool on_fallback_monitor_ = false;
  bool dragging_ = false;
  bool drag_moved_ = false;
  bool drag_apply_failed_ = false;
  POINT drag_offset_{0, 0};

  int retry_attempts_ = 0;
  int retry_interval_ms_ = 1000;
  bool retry_timer_active_ = false;

  core::window::TopmostBackoff topmost_backoff_;
  int quiet_topmost_ticks_ = 0;
  int topmost_interval_ms_ = 1000;
  int topmost_raise_count_ = 0;
  DWORD topmost_ignored_process_ = 0;

  LayeredApplier applier_;
  std::function<core::DateTime()> now_provider_;
  std::function<std::vector<MonitorInfo>()> monitors_provider_;
  std::function<POINT()> cursor_provider_;
  MonitorNameResolver monitor_name_resolver_;
  SaveCallback save_callback_;
  ContextMenuCallback context_menu_callback_;
  std::function<void()> settings_requested_callback_;
};

}  // namespace desktop_clock::platform
