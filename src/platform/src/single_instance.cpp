#include "desktop_clock/platform/single_instance.hpp"

#include <chrono>
#include <thread>

#include "desktop_clock/core/app_identity.hpp"

namespace desktop_clock::platform {
namespace {

std::wstring utf8_to_wide(const std::string& utf8) {
  if (utf8.empty()) {
    return {};
  }
  const int length = MultiByteToWideChar(CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()),
                                         nullptr, 0);
  if (length <= 0) {
    return {};
  }
  std::wstring wide(static_cast<std::size_t>(length), L'\0');
  MultiByteToWideChar(CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()), wide.data(),
                      length);
  return wide;
}

}  // namespace

SingleInstanceGuard::SingleInstanceGuard(const std::string& mutex_name_utf8,
                                         DWORD timeout_ms) {
  if (mutex_name_utf8.empty()) {
    return;
  }
  owner_thread_ = GetCurrentThreadId();
  const std::wstring name = utf8_to_wide(mutex_name_utf8);
  mutex_ = CreateMutexW(nullptr, FALSE, name.c_str());
  if (mutex_ == nullptr) {
    return;
  }
  const DWORD wait = WaitForSingleObject(mutex_, timeout_ms);
  if (wait == WAIT_OBJECT_0 || wait == WAIT_ABANDONED) {
    owned_ = true;
  }
}

SingleInstanceGuard::~SingleInstanceGuard() {
  if (owned_ && mutex_ != nullptr && GetCurrentThreadId() == owner_thread_) {
    ReleaseMutex(mutex_);
    owned_ = false;
  }
  if (mutex_ != nullptr) {
    CloseHandle(mutex_);
    mutex_ = nullptr;
  }
}

UINT register_show_message() {
  const std::wstring name = utf8_to_wide(std::string(core::kShowSettingsMessageName));
  return RegisterWindowMessageW(name.c_str());
}

HWND find_widget_window(const std::string& title_utf8) {
  const std::wstring title = utf8_to_wide(title_utf8);
  return FindWindowW(nullptr, title.c_str());
}

bool signal_running_instance(const std::string& widget_title_utf8) {
  const UINT message = register_show_message();
  if (message == 0) {
    return false;
  }
  HWND widget = find_widget_window(widget_title_utf8);
  if (widget == nullptr) {
    return false;
  }
  return PostMessageW(widget, message, 0, 0) != FALSE;
}

bool hand_over_to_running_instance(const std::string& widget_title_utf8, int attempts,
                                   int delay_ms) {
  for (int attempt = 0; attempt < attempts; ++attempt) {
    if (signal_running_instance(widget_title_utf8)) {
      return true;
    }
    if (attempt + 1 < attempts) {
      std::this_thread::sleep_for(std::chrono::milliseconds(delay_ms));
    }
  }
  return false;
}

}  // namespace desktop_clock::platform
