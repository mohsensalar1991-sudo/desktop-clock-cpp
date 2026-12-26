#include "desktop_clock/core/input/shortcut_capture.hpp"

#include <utility>

#include "desktop_clock/core/input/hotkey_text.hpp"

namespace desktop_clock::core::input {

ShortcutCapture::ShortcutCapture(settings::HotkeySettings value) : value_(std::move(value)) {}

std::string ShortcutCapture::display_text() const {
  if (value_.virtual_key == 0) {
    return {};
  }
  if (value_.display.has_value() && !value_.display->empty()) {
    return *value_.display;
  }
  return format_hotkey(value_.modifiers, value_.virtual_key);
}

ShortcutKeyOutcome ShortcutCapture::on_escape() {
  value_ = settings::HotkeySettings{};
  return ShortcutKeyOutcome::Cleared;
}

ShortcutKeyOutcome ShortcutCapture::on_tab(bool shift) {
  return shift ? ShortcutKeyOutcome::LeaveBackward : ShortcutKeyOutcome::LeaveForward;
}

ShortcutKeyOutcome ShortcutCapture::on_hotkey(int modifiers, int virtual_key) {
  if (!is_usable_combination(modifiers, virtual_key)) {
    return ShortcutKeyOutcome::Rejected;
  }
  value_.enabled = true;
  value_.modifiers = modifiers & 0x0F;
  value_.virtual_key = virtual_key;
  value_.display = format_hotkey(value_.modifiers, value_.virtual_key);
  return ShortcutKeyOutcome::Updated;
}

}  // namespace desktop_clock::core::input
