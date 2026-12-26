#include "desktop_clock/platform/hotkey_manager.hpp"

#include <algorithm>

#include "desktop_clock/core/input/hotkey_text.hpp"

namespace desktop_clock::platform {
namespace {

constexpr int kErrorHotkeyAlreadyRegistered = 1409;
constexpr int kModNoRepeat = 0x4000;

}  // namespace

HotkeyManager::HotkeyManager(HWND hwnd) : hwnd_(hwnd) {}

HotkeyManager::~HotkeyManager() {
  unregister_all();
}

void HotkeyManager::unregister_all() {
  for (int identifier : registered_) {
    UnregisterHotKey(hwnd_, identifier);
  }
  registered_.clear();
}

void HotkeyManager::apply(const core::settings::HotkeyBindings& hotkeys) {
  unregister_all();
  failures_.clear();
  register_one(kHotkeyShowHide, hotkeys.show_hide);
  register_one(kHotkeyClickThrough, hotkeys.toggle_click_through);
  register_one(kHotkeyOpenSettings, hotkeys.open_settings);
}

void HotkeyManager::register_one(int identifier,
                                 const core::settings::HotkeySettings& hotkey) {
  if (!hotkey.enabled || hotkey.is_empty()) {
    return;
  }
  if (!core::input::is_usable_combination(hotkey.modifiers, hotkey.virtual_key)) {
    failures_.emplace_back(
        identifier,
        "The shortcut needs at least one modifier (Ctrl, Alt, Shift or Win).");
    return;
  }
  if (RegisterHotKey(hwnd_, identifier, hotkey.modifiers | kModNoRepeat, hotkey.virtual_key) !=
      FALSE) {
    registered_.push_back(identifier);
    return;
  }
  const int error = static_cast<int>(GetLastError());
  const std::string formatted =
      core::input::format_hotkey(hotkey.modifiers, hotkey.virtual_key);
  if (error == kErrorHotkeyAlreadyRegistered) {
    failures_.emplace_back(identifier,
                           formatted + " is already used by another application.");
  } else {
    failures_.emplace_back(
        identifier, "Windows refused the shortcut " + formatted + " (error " +
                        std::to_string(error) + ").");
  }
}

bool HotkeyManager::is_registered(int identifier) const {
  return std::find(registered_.begin(), registered_.end(), identifier) != registered_.end();
}

bool HotkeyManager::handle_message(int identifier) {
  if (!is_registered(identifier)) {
    return false;
  }
  if (pressed) {
    pressed(identifier);
  }
  return true;
}

}  // namespace desktop_clock::platform
