#pragma once

#include <string>

#include "desktop_clock/core/settings/settings.hpp"

namespace desktop_clock::core::input {

enum class ShortcutKeyOutcome {
  Ignored,
  Cleared,
  LeaveForward,
  LeaveBackward,
  Updated,
  Rejected,
};

// Keyboard state machine of the shortcut capture box, kept separate from the
// UI so the regression rules stay tested: Escape clears the shortcut without
// closing Settings; Tab / Shift+Tab leave the box; an unusable combination is
// rejected without changing the binding.
class ShortcutCapture {
 public:
  explicit ShortcutCapture(settings::HotkeySettings value);

  const settings::HotkeySettings& value() const noexcept { return value_; }
  std::string display_text() const;

  ShortcutKeyOutcome on_escape();
  ShortcutKeyOutcome on_tab(bool shift);
  ShortcutKeyOutcome on_hotkey(int modifiers, int virtual_key);

 private:
  settings::HotkeySettings value_;
};

}  // namespace desktop_clock::core::input
