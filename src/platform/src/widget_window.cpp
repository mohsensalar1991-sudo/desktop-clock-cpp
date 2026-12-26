#include "desktop_clock/platform/widget_window.hpp"

#include <windows.h>

#include <algorithm>
#include <cmath>
#include <string>
#include <utility>

#include "desktop_clock/core/formatting/clock_text_formatter.hpp"
#include "desktop_clock/platform/resource_ids.h"
#include "desktop_clock/platform/window_utils.hpp"
#include "desktop_clock/render/layered_window.hpp"

namespace desktop_clock::platform {
namespace {

constexpr wchar_t kWidgetClassName[] = L"DesktopClockNative.WidgetWindow";
constexpr UINT_PTR kTickerTimerId = 1;
constexpr UINT_PTR kRetryTimerId = 2;
constexpr UINT_PTR kTopmostTimerId = 3;
constexpr UINT_PTR kDisplaySettleTimerId = 4;
constexpr int kMaxRenderRetryAttempts = 3;
constexpr int kDisplaySettleDelayMs = 400;
constexpr int kTopmostRestartIntervalMs = 1000;
constexpr int kTopmostForegroundIntervalMs = 300;
constexpr int kTopmostBackedOffIntervalMs = 4000;
constexpr int kTopmostMaxIntervalMs = 8000;
constexpr WPARAM kPbtApmResumeCritical = 0x0006;
constexpr WPARAM kPbtApmResumeSuspend = 0x0007;
constexpr WPARAM kPbtApmResumeAutomatic = 0x0012;

int round_half_even(double value) {
  return static_cast<int>(std::nearbyint(value));
}

core::DateTime current_local_datetime() {
  SYSTEMTIME local{};
  GetLocalTime(&local);
  try {
    return core::DateTime(local.wYear, local.wMonth, local.wDay, local.wHour, local.wMinute,
                          local.wSecond, local.wMilliseconds);
  } catch (...) {
    return core::DateTime(2026, 1, 1, 0, 0, 0);
  }
}

std::wstring to_wide(std::string_view utf8) {
  if (utf8.empty()) {
    return {};
  }
  const int length =
      MultiByteToWideChar(CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()), nullptr, 0);
  if (length <= 0) {
    return {};
  }
  std::wstring wide(static_cast<std::size_t>(length), L'\0');
  MultiByteToWideChar(CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()), wide.data(), length);
  return wide;
}

core::window::IntRect to_backoff_rect(const RECT& rect) {
  return core::window::IntRect{rect.left, rect.top, rect.right - rect.left,
                               rect.bottom - rect.top};
}

}  // namespace

WidgetWindow::WidgetWindow(HINSTANCE instance, render::ClockRenderer& renderer,
                           core::settings::AppSettings settings,
                           std::string window_title_utf8)
    : instance_(instance),
      renderer_(renderer),
      settings_(std::move(settings)),
      window_title_utf8_(std::move(window_title_utf8)) {
  applier_ = [](HWND hwnd, const render::RenderSurface& surface, int x, int y,
                std::uint8_t opacity) {
    return render::apply_layered_window(hwnd, surface, x, y, opacity);
  };
  monitors_provider_ = [] { return get_monitors(); };
  cursor_provider_ = [] {
    POINT cursor{};
    GetCursorPos(&cursor);
    return cursor;
  };
  topmost_ignored_process_ = GetCurrentProcessId();
}

WidgetWindow::~WidgetWindow() {
  destroy();
}

void WidgetWindow::destroy() {
  if (dragging_) {
    dragging_ = false;
    ReleaseCapture();
  }
  if (hwnd_ != nullptr) {
    KillTimer(hwnd_, kTickerTimerId);
    KillTimer(hwnd_, kRetryTimerId);
    KillTimer(hwnd_, kTopmostTimerId);
    KillTimer(hwnd_, kDisplaySettleTimerId);
    retry_timer_active_ = false;
    HWND window = hwnd_;
    hwnd_ = nullptr;
    DestroyWindow(window);
  }
  if (class_registered_) {
    UnregisterClassW(kWidgetClassName, instance_);
    class_registered_ = false;
  }
}

bool WidgetWindow::initialize() {
  WNDCLASSEXW window_class{};
  window_class.cbSize = sizeof(window_class);
  window_class.style = CS_DBLCLKS;
  window_class.lpfnWndProc = &WidgetWindow::window_proc;
  window_class.hInstance = instance_;
  window_class.lpszClassName = kWidgetClassName;
  window_class.hIcon = static_cast<HICON>(LoadImageW(
      instance_, MAKEINTRESOURCEW(IDI_APP_ICON), IMAGE_ICON, 0, 0,
      LR_DEFAULTSIZE | LR_DEFAULTCOLOR));
  window_class.hCursor = LoadCursorW(nullptr, IDC_ARROW);
  if (RegisterClassExW(&window_class) != 0) {
    class_registered_ = true;
  } else if (GetLastError() != ERROR_CLASS_ALREADY_EXISTS) {
    return false;
  }

  const DWORD ex_style = WS_EX_LAYERED | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE;
  const std::wstring title =
      to_wide(window_title_utf8_.empty() ? "Desktop Clock Native" : window_title_utf8_);
  hwnd_ = CreateWindowExW(ex_style, kWidgetClassName, title.c_str(), WS_POPUP, 0, 0, 1, 1,
                          nullptr, nullptr, instance_, this);
  if (hwnd_ == nullptr) {
    if (class_registered_) {
      UnregisterClassW(kWidgetClassName, instance_);
      class_registered_ = false;
    }
    return false;
  }

  user_visible_ = settings_.window.visible;
  apply_click_through_style();
  apply_always_on_top();
  render_and_present(true);
  update_visibility();
  return true;
}

void WidgetWindow::set_layered_applier(LayeredApplier applier) {
  applier_ = std::move(applier);
}

void WidgetWindow::set_retry_interval_ms_for_test(int interval_ms) {
  retry_interval_ms_ = std::max(1, interval_ms);
}

void WidgetWindow::set_now_provider_for_test(std::function<core::DateTime()> provider) {
  now_provider_ = std::move(provider);
}

void WidgetWindow::set_monitors_provider_for_test(
    std::function<std::vector<MonitorInfo>()> provider) {
  monitors_provider_ = std::move(provider);
}

void WidgetWindow::set_monitor_name_resolver(MonitorNameResolver resolver) {
  monitor_name_resolver_ = std::move(resolver);
}

void WidgetWindow::force_topmost_guard_tick_for_test() {
  if (hwnd_ != nullptr) {
    handle_topmost_tick(hwnd_);
  }
}

void WidgetWindow::set_save_callback(SaveCallback callback) {
  save_callback_ = std::move(callback);
}

void WidgetWindow::set_context_menu_callback(ContextMenuCallback callback) {
  context_menu_callback_ = std::move(callback);
}

void WidgetWindow::set_settings_requested_callback(std::function<void()> callback) {
  settings_requested_callback_ = std::move(callback);
}

void WidgetWindow::apply_displayed_settings(const core::settings::AppSettings& settings) {
  apply_displayed_settings(settings, analog_settings_);
}

void WidgetWindow::apply_displayed_settings(const core::settings::AppSettings& settings,
                                           const core::settings::AnalogClockSettings& analog) {
  settings_ = settings;
  analog_settings_ = analog;
  if (hwnd_ == nullptr) {
    user_visible_ = settings_.window.visible;
    return;
  }
  user_visible_ = settings_.window.visible;
  apply_click_through_style();
  apply_always_on_top();
  request_render(true);
  update_visibility();
  restart_topmost_guard();
}

void WidgetWindow::set_analog_settings(const core::settings::AnalogClockSettings& analog) {
  analog_settings_ = analog;
}

void WidgetWindow::adopt_saved_position() {
  if (hwnd_ == nullptr) {
    return;
  }
  on_fallback_monitor_ = false;
  last_signature_.clear();
  request_render(true);
  restart_topmost_guard();
}

void WidgetWindow::persist_settings() {
  if (save_callback_) {
    save_callback_(settings_);
  }
}

void WidgetWindow::apply_click_through_style() {
  set_click_through_style(hwnd_, settings_.window.click_through);
}

void WidgetWindow::apply_always_on_top() {
  set_topmost(hwnd_, settings_.window.always_on_top);
}

bool WidgetWindow::is_widget_visible() const noexcept {
  return hwnd_ != nullptr && user_visible_ && !hidden_for_application_ &&
         !hidden_for_startup_delay_;
}

RECT WidgetWindow::widget_bounds() const noexcept {
  if (surface_.width() <= 0 || surface_.height() <= 0) {
    return RECT{pos_x_, pos_y_, pos_x_ + 1, pos_y_ + 1};
  }
  return RECT{pos_x_, pos_y_, pos_x_ + surface_.width(), pos_y_ + surface_.height()};
}

void WidgetWindow::set_click_through(bool enabled) {
  if (settings_.window.click_through == enabled) {
    return;
  }
  settings_.window.click_through = enabled;
  if (enabled && dragging_) {
    finish_drag(true);
  }
  apply_click_through_style();
  persist_settings();
}

void WidgetWindow::set_always_on_top(bool enabled) {
  settings_.window.always_on_top = enabled;
  apply_always_on_top();
  persist_settings();
  restart_topmost_guard();
}

void WidgetWindow::set_position_locked(bool locked) {
  if (settings_.window.position_locked == locked) {
    return;
  }
  settings_.window.position_locked = locked;
  if (locked && dragging_) {
    finish_drag(true);
  }
  persist_settings();
}

void WidgetWindow::update_visibility() {
  if (hwnd_ == nullptr) {
    return;
  }
  if (is_widget_visible()) {
    ShowWindow(hwnd_, SW_SHOWNOACTIVATE);
    if (settings_.window.always_on_top) {
      apply_always_on_top();
    }
    restart_topmost_guard();
    arm_ticker();
    return;
  }
  ShowWindow(hwnd_, SW_HIDE);
  KillTimer(hwnd_, kTickerTimerId);
  KillTimer(hwnd_, kRetryTimerId);
  KillTimer(hwnd_, kTopmostTimerId);
  retry_timer_active_ = false;
  retry_attempts_ = 0;
}

void WidgetWindow::set_user_visible(bool visible) {
  if (settings_.window.visible == visible) {
    return;
  }
  settings_.window.visible = visible;
  user_visible_ = visible;
  if (hwnd_ != nullptr) {
    update_visibility();
    if (visible) {
      request_render(true);
      restart_topmost_guard();
    }
  }
  persist_settings();
}

void WidgetWindow::toggle_user_visible() {
  if (is_widget_visible()) {
    set_user_visible(false);
    return;
  }
  hidden_for_application_ = false;
  if (!settings_.window.visible) {
    set_user_visible(true);
  } else {
    update_visibility();
    request_render(true);
  }
}

void WidgetWindow::set_hidden_for_application(bool hidden) {
  if (hidden_for_application_ == hidden) {
    return;
  }
  hidden_for_application_ = hidden;
  update_visibility();
  if (!hidden) {
    request_render(true);
  }
}

void WidgetWindow::set_startup_delay_hidden(bool hidden) {
  if (hidden_for_startup_delay_ == hidden) {
    return;
  }
  hidden_for_startup_delay_ = hidden;
  if (!hidden && hwnd_ != nullptr) {
    request_render(true);
  }
  update_visibility();
}

void WidgetWindow::show_for_handover() {
  if (hwnd_ == nullptr) {
    return;
  }
  if (!settings_.window.visible) {
    settings_.window.visible = true;
    user_visible_ = true;
    persist_settings();
  } else {
    user_visible_ = true;
  }
  update_visibility();
  request_render(true);
  if (settings_requested_callback_) {
    settings_requested_callback_();
  }
}

std::uint8_t WidgetWindow::current_opacity() const {
  const int clamped_opacity = std::clamp(settings_.appearance.window_opacity, 20, 100);
  return static_cast<std::uint8_t>(std::clamp(round_half_even(clamped_opacity * 2.55), 1, 255));
}

core::DateTime WidgetWindow::now() const {
  if (now_provider_) {
    return now_provider_();
  }
  return current_local_datetime();
}

std::vector<MonitorInfo> WidgetWindow::monitors() const {
  std::vector<MonitorInfo> list = monitors_provider_ ? monitors_provider_() : get_monitors();
  if (list.empty()) {
    list = get_monitors();
  }
  return list;
}

bool WidgetWindow::render_and_present(bool force) {
  if (hwnd_ == nullptr || rendering_ || dragging_) {
    return false;
  }
  rendering_ = true;
  bool presented = false;
  try {
    const std::vector<MonitorInfo> available = monitors();
    RECT current{};
    bool has_current = surface_.width() > 0 && surface_.height() > 0;
    if (has_current) {
      current = RECT{pos_x_, pos_y_, pos_x_ + surface_.width(), pos_y_ + surface_.height()};
    }

    RECT saved_bounds{};
    const RECT* saved_ptr = nullptr;
    const int current_width = has_current ? surface_.width() : 1;
    const int current_height = has_current ? surface_.height() : 1;
    if (settings_.monitor.x.has_value() && settings_.monitor.y.has_value()) {
      saved_bounds = RECT{*settings_.monitor.x, *settings_.monitor.y,
                          *settings_.monitor.x + std::max(1, current_width),
                          *settings_.monitor.y + std::max(1, current_height)};
      saved_ptr = &saved_bounds;
    } else if (has_current) {
      saved_ptr = &current;
    }

    MonitorResolution resolved;
    if (settings_.monitor.target == core::settings::MonitorTarget::Primary) {
      resolved = resolve_monitor(available, std::nullopt, nullptr, true);
    } else {
      std::optional<std::string> target_device_name = settings_.monitor.target_device_name;
      if (target_device_name.has_value() && !target_device_name->empty() &&
          monitor_name_resolver_) {
        const std::string resolved_name =
            monitor_name_resolver_(*target_device_name, available);
        if (!resolved_name.empty()) {
          target_device_name = resolved_name;
        }
      }
      resolved = resolve_monitor(available, target_device_name, saved_ptr, false);
    }
    current_monitor_ = resolved.monitor;
    on_fallback_monitor_ = !resolved.preferred_available;
    scale_ = static_cast<float>(current_monitor_.dpi) / 96.0f;

    const int max_width = std::max(1, rect_width(current_monitor_.work_area));
    const render::WidgetFrame frame =
        renderer_.build(now(), settings_, analog_settings_, scale_, max_width);
    const std::string signature = frame.signature();
    if (!force && surface_.width() > 0 && signature == last_signature_) {
      rendering_ = false;
      return true;
    }

    frame_ = frame;
    if (!renderer_.paint(frame_, surface_)) {
      last_signature_.clear();
      schedule_render_retry();
      rendering_ = false;
      return false;
    }

    int x = 0;
    int y = 0;
    if (settings_.monitor.x.has_value() && settings_.monitor.y.has_value() &&
        (!on_fallback_monitor_ ||
         rect_contains_point(current_monitor_.bounds, *settings_.monitor.x + frame_.width / 2,
                             *settings_.monitor.y + frame_.height / 2))) {
      x = *settings_.monitor.x;
      y = *settings_.monitor.y;
    } else {
      const POINT corner =
          default_monitor_position(current_monitor_, frame_.width, frame_.height,
                                   settings_.monitor.default_margin_right,
                                   settings_.monitor.default_margin_top);
      x = corner.x;
      y = corner.y;
    }
    if (settings_.monitor.keep_on_screen) {
      const RECT requested{x, y, x + frame_.width, y + frame_.height};
      const RECT clamped = ensure_visible_rect(requested, current_monitor_);
      x = clamped.left;
      y = clamped.top;
    }
    pos_x_ = x;
    pos_y_ = y;

    const bool updated = applier_(hwnd_, surface_, x, y, current_opacity());
    if (updated) {
      last_signature_ = signature;
      reset_render_retry();
      presented = true;
    } else {
      last_signature_.clear();
      schedule_render_retry();
    }
  } catch (...) {
    last_signature_.clear();
    schedule_render_retry();
  }
  rendering_ = false;
  return presented;
}

void WidgetWindow::request_render(bool force) {
  if (hwnd_ == nullptr || rendering_ || dragging_) {
    return;
  }
  render_and_present(force);
}

void WidgetWindow::schedule_render_retry() {
  if (hwnd_ == nullptr || !is_widget_visible() ||
      retry_attempts_ >= kMaxRenderRetryAttempts) {
    return;
  }
  ++retry_attempts_;
  retry_timer_active_ = true;
  SetTimer(hwnd_, kRetryTimerId, static_cast<UINT>(retry_interval_ms_), nullptr);
}

void WidgetWindow::reset_render_retry() {
  retry_attempts_ = 0;
  if (retry_timer_active_ && hwnd_ != nullptr) {
    KillTimer(hwnd_, kRetryTimerId);
  }
  retry_timer_active_ = false;
}

void WidgetWindow::arm_ticker() {
  if (hwnd_ == nullptr || !is_widget_visible()) {
    return;
  }
  KillTimer(hwnd_, kTickerTimerId);
  const int delay = core::formatting::next_update_delay(now(), settings_, analog_settings_);
  const bool analog_tick =
      analog_settings_.display == core::settings::ClockDisplayMode::Analog &&
      settings_.clock.show_clock && analog_settings_.show_second_hand;
  SetTimer(hwnd_, kTickerTimerId,
           static_cast<UINT>(std::clamp(delay, analog_tick ? 15 : 200, 60000)), nullptr);
}

void WidgetWindow::restart_topmost_guard() {
  if (hwnd_ == nullptr) {
    return;
  }
  KillTimer(hwnd_, kTopmostTimerId);
  topmost_backoff_.reset();
  quiet_topmost_ticks_ = 0;
  topmost_interval_ms_ = kTopmostRestartIntervalMs;
  if (!settings_.window.always_on_top || !settings_.startup.raise_over_fullscreen ||
      !is_widget_visible()) {
    return;
  }
  SetTimer(hwnd_, kTopmostTimerId, kTopmostRestartIntervalMs, nullptr);
}

void WidgetWindow::on_foreground_application_changed() {
  if (hwnd_ == nullptr || !settings_.window.always_on_top ||
      !settings_.startup.raise_over_fullscreen || !is_widget_visible()) {
    return;
  }
  KillTimer(hwnd_, kTopmostTimerId);
  topmost_backoff_.reset();
  quiet_topmost_ticks_ = 0;
  topmost_interval_ms_ = kTopmostRestartIntervalMs;
  SetTimer(hwnd_, kTopmostTimerId, kTopmostForegroundIntervalMs, nullptr);
}

void WidgetWindow::handle_topmost_tick(HWND window) {
  KillTimer(window, kTopmostTimerId);
  if (!settings_.window.always_on_top || !settings_.startup.raise_over_fullscreen ||
      !is_widget_visible()) {
    return;
  }

  const RECT bounds = widget_bounds();
  const std::int64_t now_ms = static_cast<std::int64_t>(GetTickCount64());
  HWND blocker = find_covering_window(window, bounds, topmost_ignored_process_);
  RECT blocker_rect{};
  if (blocker != nullptr && try_get_window_bounds(blocker, blocker_rect)) {
    const core::window::IntRect blocker_bounds = to_backoff_rect(blocker_rect);
    if (topmost_backoff_.should_attempt(reinterpret_cast<std::intptr_t>(blocker),
                                        blocker_bounds, now_ms)) {
      apply_always_on_top();
      ++topmost_raise_count_;
      topmost_backoff_.record_cover(reinterpret_cast<std::intptr_t>(blocker), blocker_bounds,
                                    now_ms);
      quiet_topmost_ticks_ = 0;
      topmost_interval_ms_ =
          topmost_backoff_.is_backed_off() ? kTopmostBackedOffIntervalMs
                                           : kTopmostRestartIntervalMs;
    } else {
      topmost_interval_ms_ = kTopmostBackedOffIntervalMs;
    }
  } else {
    if (topmost_backoff_.has_remembered_window()) {
      HWND remembered = reinterpret_cast<HWND>(topmost_backoff_.remembered_window());
      RECT remembered_rect{};
      if (!window_exists(remembered) ||
          (try_get_window_bounds(remembered, remembered_rect) &&
           !(to_backoff_rect(remembered_rect) == topmost_backoff_.remembered_bounds()))) {
        topmost_backoff_.reset();
      }
    }
    ++quiet_topmost_ticks_;
    if (quiet_topmost_ticks_ >= 3) {
      topmost_interval_ms_ =
          std::min(kTopmostMaxIntervalMs, topmost_interval_ms_ * 2);
    }
  }
  SetTimer(window, kTopmostTimerId, static_cast<UINT>(topmost_interval_ms_), nullptr);
}

void WidgetWindow::schedule_display_settle() {
  if (hwnd_ == nullptr) {
    return;
  }
  KillTimer(hwnd_, kDisplaySettleTimerId);
  SetTimer(hwnd_, kDisplaySettleTimerId, kDisplaySettleDelayMs, nullptr);
}

void WidgetWindow::redraw_after_system_time_change() {
  if (hwnd_ == nullptr) {
    return;
  }
  last_signature_.clear();
  request_render(true);
  KillTimer(hwnd_, kTickerTimerId);
  if (is_widget_visible()) {
    arm_ticker();
  }
}

void WidgetWindow::rebuild_for_monitor(const MonitorInfo& monitor) {
  current_monitor_ = monitor;
  scale_ = static_cast<float>(monitor.dpi) / 96.0f;
  const int max_width = std::max(1, rect_width(monitor.work_area));
  render::WidgetFrame rebuilt =
      renderer_.build(now(), settings_, analog_settings_, scale_, max_width);
  if (!renderer_.paint(rebuilt, surface_)) {
    drag_apply_failed_ = true;
    return;
  }
  frame_ = rebuilt;
  last_signature_ = rebuilt.signature();
}

bool WidgetWindow::start_drag() {
  if (settings_.window.position_locked || settings_.window.click_through) {
    return false;
  }
  POINT cursor{};
  if (cursor_provider_) {
    cursor = cursor_provider_();
  } else if (GetCursorPos(&cursor) == FALSE) {
    return false;
  }
  drag_offset_.x = cursor.x - pos_x_;
  drag_offset_.y = cursor.y - pos_y_;
  dragging_ = true;
  drag_moved_ = false;
  drag_apply_failed_ = false;
  SetCapture(hwnd_);
  return true;
}

void WidgetWindow::move_drag_to(int new_x, int new_y) {
  if (!dragging_ || surface_.width() <= 0) {
    return;
  }
  POINT cursor{};
  if (cursor_provider_) {
    cursor = cursor_provider_();
  } else if (GetCursorPos(&cursor) == FALSE) {
    return;
  }
  const std::vector<MonitorInfo> available = monitors();
  const MonitorInfo monitor = get_monitor_at(available, cursor.x, cursor.y);
  if (monitor.dpi != current_monitor_.dpi) {
    rebuild_for_monitor(monitor);
  } else {
    current_monitor_ = monitor;
  }
  drag_moved_ = drag_moved_ || std::abs(new_x - pos_x_) > 1 || std::abs(new_y - pos_y_) > 1;
  pos_x_ = new_x;
  pos_y_ = new_y;
  if (!applier_(hwnd_, surface_, pos_x_, pos_y_, current_opacity())) {
    drag_apply_failed_ = true;
    last_signature_.clear();
  }
}

void WidgetWindow::finish_drag(bool save_position) {
  if (!dragging_) {
    return;
  }
  dragging_ = false;
  ReleaseCapture();
  if (save_position && drag_moved_) {
    const std::vector<MonitorInfo> available = monitors();
    const MonitorInfo monitor =
        get_monitor_at(available, pos_x_ + surface_.width() / 2,
                       pos_y_ + surface_.height() / 2);
    current_monitor_ = monitor;
    on_fallback_monitor_ = false;
    if (settings_.monitor.keep_on_screen && surface_.width() > 0) {
      const RECT requested{pos_x_, pos_y_, pos_x_ + surface_.width(),
                           pos_y_ + surface_.height()};
      const RECT clamped = ensure_visible_rect(requested, monitor);
      if (clamped.left != pos_x_ || clamped.top != pos_y_ ||
          rect_width(clamped) != surface_.width()) {
        pos_x_ = clamped.left;
        pos_y_ = clamped.top;
        if (!applier_(hwnd_, surface_, pos_x_, pos_y_, current_opacity())) {
          drag_apply_failed_ = true;
        }
      }
    }
    settings_.monitor.x = pos_x_;
    settings_.monitor.y = pos_y_;
    settings_.monitor.target_device_name = monitor.device_name;
    settings_.monitor.target_friendly_name = monitor.friendly_name;
    persist_settings();
  }
  if (drag_apply_failed_) {
    drag_apply_failed_ = false;
    last_signature_.clear();
    request_render(true);
  }
}

LRESULT CALLBACK WidgetWindow::window_proc(HWND window, UINT message, WPARAM wparam,
                                           LPARAM lparam) {
  WidgetWindow* widget = nullptr;
  if (message == WM_NCCREATE) {
    const auto* create = reinterpret_cast<const CREATESTRUCTW*>(lparam);
    widget = static_cast<WidgetWindow*>(create->lpCreateParams);
    SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(widget));
    if (widget != nullptr) {
      widget->hwnd_ = window;
    }
  } else {
    widget = reinterpret_cast<WidgetWindow*>(GetWindowLongPtrW(window, GWLP_USERDATA));
  }
  if (widget != nullptr) {
    return widget->handle_message(window, message, wparam, lparam);
  }
  return DefWindowProcW(window, message, wparam, lparam);
}

LRESULT WidgetWindow::handle_message(HWND window, UINT message, WPARAM wparam, LPARAM lparam) {
  if (show_message_id_ != 0 && message == show_message_id_) {
    show_for_handover();
    return 0;
  }
  switch (message) {
    case WM_TIMER:
      if (wparam == kTickerTimerId) {
        KillTimer(window, kTickerTimerId);
        if (!is_widget_visible()) {
          return 0;
        }
        request_render(false);
        arm_ticker();
        return 0;
      }
      if (wparam == kRetryTimerId) {
        KillTimer(window, kRetryTimerId);
        retry_timer_active_ = false;
        if (!is_widget_visible() || rendering_) {
          return 0;
        }
        request_render(true);
        return 0;
      }
      if (wparam == kTopmostTimerId) {
        handle_topmost_tick(window);
        return 0;
      }
      if (wparam == kDisplaySettleTimerId) {
        KillTimer(window, kDisplaySettleTimerId);
        if (hwnd_ != nullptr) {
          apply_click_through_style();
          apply_always_on_top();
          request_render(true);
          restart_topmost_guard();
        }
        return 0;
      }
      break;
    case WM_DISPLAYCHANGE:
    case WM_DPICHANGED:
      schedule_display_settle();
      return 0;
    case WM_TIMECHANGE:
      redraw_after_system_time_change();
      return 0;
    case WM_POWERBROADCAST:
      if (wparam == kPbtApmResumeCritical || wparam == kPbtApmResumeSuspend ||
          wparam == kPbtApmResumeAutomatic) {
        redraw_after_system_time_change();
      }
      return 0;
    case WM_NCHITTEST:
      return settings_.window.click_through ? HTTRANSPARENT : HTCLIENT;
    case WM_LBUTTONDOWN:
      start_drag();
      return 0;
    case WM_MOUSEMOVE:
      if (dragging_) {
        POINT cursor{};
        if (cursor_provider_) {
          cursor = cursor_provider_();
        } else if (GetCursorPos(&cursor) == FALSE) {
          return 0;
        }
        move_drag_to(cursor.x - drag_offset_.x, cursor.y - drag_offset_.y);
      }
      return 0;
    case WM_LBUTTONUP:
      finish_drag(true);
      return 0;
    case WM_CAPTURECHANGED:
      if (dragging_) {
        finish_drag(true);
      }
      return 0;
    case WM_LBUTTONDBLCLK:
      if (!settings_.window.click_through && settings_requested_callback_) {
        settings_requested_callback_();
      }
      return 0;
    case WM_RBUTTONUP: {
      if (settings_.window.click_through || !context_menu_callback_) {
        return 0;
      }
      POINT cursor{};
      if (GetCursorPos(&cursor) == FALSE) {
        return 0;
      }
      context_menu_callback_(window, cursor);
      return 0;
    }
    case WM_ERASEBKGND:
      return 1;
    case WM_PAINT: {
      PAINTSTRUCT paint{};
      BeginPaint(window, &paint);
      EndPaint(window, &paint);
      return 0;
    }
    case WM_CLOSE:
      return 0;
    case WM_DESTROY:
      KillTimer(window, kTickerTimerId);
      KillTimer(window, kRetryTimerId);
      KillTimer(window, kTopmostTimerId);
      KillTimer(window, kDisplaySettleTimerId);
      retry_timer_active_ = false;
      if (hwnd_ == window) {
        hwnd_ = nullptr;
      }
      return 0;
    default:
      break;
  }
  (void)wparam;
  (void)lparam;
  return DefWindowProcW(window, message, wparam, lparam);
}

}  // namespace desktop_clock::platform
