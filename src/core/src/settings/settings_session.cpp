#include "desktop_clock/core/settings/settings_session.hpp"

#include <utility>

namespace desktop_clock::core::settings {

SettingsSession::SettingsSession(AppSettings live) : live_(std::move(live)) {}

const AppSettings& SettingsSession::displayed() const noexcept {
  if (preview_.has_value()) {
    return *preview_;
  }
  return live_;
}

void SettingsSession::set_preview(const AppSettings& preview) {
  preview_ = preview;
}

AppSettings SettingsSession::cancel_preview() {
  preview_.reset();
  return live_;
}

AppSettings SettingsSession::apply_preview() {
  if (preview_.has_value()) {
    live_ = *preview_;
    preview_.reset();
  }
  return live_;
}

void SettingsSession::set_window_visible(bool visible) {
  live_.window.visible = visible;
  if (preview_.has_value()) {
    preview_->window.visible = visible;
  }
}

void SettingsSession::set_position_locked(bool locked) {
  live_.window.position_locked = locked;
  if (preview_.has_value()) {
    preview_->window.position_locked = locked;
  }
}

void SettingsSession::set_always_on_top(bool enabled) {
  live_.window.always_on_top = enabled;
  if (preview_.has_value()) {
    preview_->window.always_on_top = enabled;
  }
}

void SettingsSession::set_click_through(bool enabled) {
  live_.window.click_through = enabled;
  if (preview_.has_value()) {
    preview_->window.click_through = enabled;
  }
}

void SettingsSession::toggle_click_through() {
  set_click_through(!displayed().window.click_through);
}

WidgetChange merge_widget_change(AppSettings& live, AppSettings* pending_preview,
                                 const AppSettings& displayed, const AppSettings& updated) {
  WidgetChange change;
  auto merge_flag = [&](unsigned field, bool WindowSettings::*member) {
    if (updated.window.*member == displayed.window.*member) {
      return;
    }
    live.window.*member = updated.window.*member;
    if (pending_preview != nullptr) {
      pending_preview->window.*member = updated.window.*member;
    }
    change.window_fields |= field;
  };
  merge_flag(kWindowFieldVisible, &WindowSettings::visible);
  merge_flag(kWindowFieldAlwaysOnTop, &WindowSettings::always_on_top);
  merge_flag(kWindowFieldClickThrough, &WindowSettings::click_through);
  merge_flag(kWindowFieldPositionLocked, &WindowSettings::position_locked);

  if (updated.monitor.x != displayed.monitor.x) {
    live.monitor.x = updated.monitor.x;
    if (pending_preview != nullptr) {
      pending_preview->monitor.x = updated.monitor.x;
    }
    change.position_changed = true;
  }
  if (updated.monitor.y != displayed.monitor.y) {
    live.monitor.y = updated.monitor.y;
    if (pending_preview != nullptr) {
      pending_preview->monitor.y = updated.monitor.y;
    }
    change.position_changed = true;
  }
  if (updated.monitor.target_device_name != displayed.monitor.target_device_name) {
    live.monitor.target_device_name = updated.monitor.target_device_name;
    if (pending_preview != nullptr) {
      pending_preview->monitor.target_device_name = updated.monitor.target_device_name;
    }
    change.position_changed = true;
  }
  if (updated.monitor.target_friendly_name != displayed.monitor.target_friendly_name) {
    live.monitor.target_friendly_name = updated.monitor.target_friendly_name;
    if (pending_preview != nullptr) {
      pending_preview->monitor.target_friendly_name = updated.monitor.target_friendly_name;
    }
    change.position_changed = true;
  }
  return change;
}

}  // namespace desktop_clock::core::settings
