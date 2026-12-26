#pragma once

#include <windows.h>

#include <functional>
#include <string>
#include <utility>
#include <vector>

#include "desktop_clock/core/settings/settings.hpp"

namespace desktop_clock::platform {

// Registers the three configurable global hotkeys and reports refusals with
// the reason.
class HotkeyManager {
 public:
  static constexpr int kHotkeyShowHide = 9001;
  static constexpr int kHotkeyClickThrough = 9002;
  static constexpr int kHotkeyOpenSettings = 9003;

  explicit HotkeyManager(HWND hwnd);
  ~HotkeyManager();

  HotkeyManager(const HotkeyManager&) = delete;
  HotkeyManager& operator=(const HotkeyManager&) = delete;

  void apply(const core::settings::HotkeyBindings& hotkeys);
  bool handle_message(int identifier);
  bool is_registered(int identifier) const;
  const std::vector<std::pair<int, std::string>>& failures() const noexcept { return failures_; }

  std::function<void(int)> pressed;

 private:
  void register_one(int identifier, const core::settings::HotkeySettings& hotkey);
  void unregister_all();

  HWND hwnd_;
  std::vector<int> registered_;
  std::vector<std::pair<int, std::string>> failures_;
};

}  // namespace desktop_clock::platform
