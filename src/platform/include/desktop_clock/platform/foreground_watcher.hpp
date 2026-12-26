#pragma once

#include <windows.h>

#include <functional>
#include <string>
#include <vector>

namespace desktop_clock::platform {

// Watches the foreground window with an out-of-context WinEvent hook and
// reports the foreground process name (normalized, lower case, no .exe/path).
class ForegroundWatcher {
 public:
  ForegroundWatcher();
  ~ForegroundWatcher();

  ForegroundWatcher(const ForegroundWatcher&) = delete;
  ForegroundWatcher& operator=(const ForegroundWatcher&) = delete;

  static std::string normalize_process_name(const std::string& name);

  void set_watched_processes(const std::vector<std::string>& process_names);
  bool should_hide_for(const std::string& process_name) const;

  void start();
  void stop();
  std::string get_foreground_process_name() const;

  std::function<void(const std::string&)> foreground_changed;

 private:
  static void CALLBACK win_event_proc(HWINEVENTHOOK hook, DWORD event, HWND hwnd, LONG id_object,
                                      LONG id_child, DWORD thread, DWORD time);
  static std::string process_name_for_window(HWND window);

  HWINEVENTHOOK hook_ = nullptr;
  std::vector<std::string> watched_;
};

}  // namespace desktop_clock::platform
