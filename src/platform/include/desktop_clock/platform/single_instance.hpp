#pragma once

#include <windows.h>

#include <string>

namespace desktop_clock::platform {

// One instance per installation key (a named Local\ mutex); the creator waits
// once up front so a second launch is deterministic even while the first is
// still starting.
class SingleInstanceGuard {
 public:
  explicit SingleInstanceGuard(const std::string& mutex_name_utf8,
                               DWORD timeout_ms = 2000);
  ~SingleInstanceGuard();

  SingleInstanceGuard(const SingleInstanceGuard&) = delete;
  SingleInstanceGuard& operator=(const SingleInstanceGuard&) = delete;

  bool is_first_instance() const noexcept { return owned_; }

 private:
  HANDLE mutex_ = nullptr;
  DWORD owner_thread_ = 0;
  bool owned_ = false;
};

UINT register_show_message();
HWND find_widget_window(const std::string& title_utf8);
bool signal_running_instance(const std::string& widget_title_utf8);
bool hand_over_to_running_instance(const std::string& widget_title_utf8, int attempts = 20,
                                   int delay_ms = 150);

}  // namespace desktop_clock::platform
