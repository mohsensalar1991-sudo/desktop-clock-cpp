#pragma once

#include <optional>

#include "desktop_clock/core/settings/settings.hpp"

namespace desktop_clock::core::settings {

// Window-level fields an outside action (tray, hotkey, clock menu, drag) can
// change while the Settings window is open.
enum WindowField : unsigned {
  kWindowFieldVisible = 1u << 0,
  kWindowFieldAlwaysOnTop = 1u << 1,
  kWindowFieldClickThrough = 1u << 2,
  kWindowFieldPositionLocked = 1u << 3,
  kAllWindowFields = kWindowFieldVisible | kWindowFieldAlwaysOnTop |
                     kWindowFieldClickThrough | kWindowFieldPositionLocked,
};

// What an outside widget action really changed, compared with the settings
// the widget was displaying before it (a Settings preview may be on screen).
struct WidgetChange {
  unsigned window_fields = 0;
  bool position_changed = false;
};

// Coordinates the live configuration with a settings window's preview clone.
// Window-level actions (tray, hotkey, clock menu) made during a live preview
// update both the live settings and the preview, so they survive Apply and
// Cancel; the preview stops being displayed as soon as it is applied or dropped.
class SettingsSession {
 public:
  explicit SettingsSession(AppSettings live);

  const AppSettings& live() const noexcept { return live_; }
  const AppSettings& displayed() const noexcept;
  bool has_preview() const noexcept { return preview_.has_value(); }

  void set_preview(const AppSettings& preview);
  AppSettings cancel_preview();
  AppSettings apply_preview();

  void set_window_visible(bool visible);
  void set_position_locked(bool locked);
  void set_always_on_top(bool enabled);
  void set_click_through(bool enabled);
  void toggle_click_through();

 private:
  AppSettings live_;
  std::optional<AppSettings> preview_;
};

// Merges a widget-originated change into the live settings and an optional
// queued preview, taking only what the user really changed: the toggled
// window field, or after a drag only x, y and the target device/names. The
// widget may be displaying an unapplied Settings preview, so the rest of the
// monitor section in updated (target mode, margins, keep-on-screen) must not
// leak into live settings.
WidgetChange merge_widget_change(AppSettings& live, AppSettings* pending_preview,
                                 const AppSettings& displayed, const AppSettings& updated);

}  // namespace desktop_clock::core::settings
