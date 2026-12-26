#include "desktop_clock/platform/window_utils.hpp"

#include <dwmapi.h>

#include <algorithm>
#include <cwchar>

#include "desktop_clock/platform/monitor_service.hpp"

namespace desktop_clock::platform {
namespace {

constexpr DWORD kDwmwaCloaked = 14;

bool attach_to_foreground_thread(DWORD& foreground_thread) {
  foreground_thread = 0;
  HWND foreground = GetForegroundWindow();
  if (foreground == nullptr) {
    return false;
  }
  const DWORD other_thread = GetWindowThreadProcessId(foreground, nullptr);
  const DWORD current_thread = GetCurrentThreadId();
  if (other_thread == 0 || other_thread == current_thread) {
    return false;
  }
  if (AttachThreadInput(current_thread, other_thread, TRUE) == FALSE) {
    return false;
  }
  foreground_thread = other_thread;
  return true;
}

std::wstring window_class_name(HWND hwnd) {
  wchar_t buffer[128] = {};
  const int length = GetClassNameW(hwnd, buffer, 128);
  if (length <= 0) {
    return {};
  }
  return std::wstring(buffer, static_cast<std::size_t>(length));
}

bool covers(HWND window, const RECT& bounds, DWORD ignored_process_id) {
  if (IsWindowVisible(window) == FALSE || IsIconic(window) != FALSE) {
    return false;
  }
  RECT other{};
  if (!try_get_window_bounds(window, other) || !rect_intersects(other, bounds)) {
    return false;
  }
  DWORD process_id = 0;
  GetWindowThreadProcessId(window, &process_id);
  if (process_id != 0 && process_id == ignored_process_id) {
    return false;
  }
  const LONG_PTR ex_style = GetWindowLongPtrW(window, GWL_EXSTYLE);
  if ((ex_style & WS_EX_TRANSPARENT) != 0) {
    return false;
  }
  if (is_transient_window_class(window_class_name(window))) {
    return false;
  }
  return !is_window_cloaked(window);
}

}  // namespace

bool is_transient_window_class(const std::wstring& class_name) {
  auto equals_ignore_case = [](const std::wstring& left, const wchar_t* right) {
    return _wcsicmp(left.c_str(), right) == 0;
  };
  return equals_ignore_case(class_name, L"#32768") ||
         equals_ignore_case(class_name, L"tooltips_class32");
}

bool is_window_cloaked(HWND hwnd) {
  if (hwnd == nullptr) {
    return false;
  }
  int cloaked = 0;
  return SUCCEEDED(DwmGetWindowAttribute(hwnd, kDwmwaCloaked, &cloaked, sizeof(cloaked))) &&
         cloaked != 0;
}

bool window_exists(HWND hwnd) {
  return hwnd != nullptr && IsWindow(hwnd) != FALSE;
}

bool try_get_window_bounds(HWND hwnd, RECT& bounds) {
  if (hwnd == nullptr) {
    return false;
  }
  return GetWindowRect(hwnd, &bounds) != FALSE;
}

HWND find_covering_window(HWND self, const RECT& bounds, DWORD ignored_process_id) {
  HWND window = GetTopWindow(nullptr);
  int guard = 0;
  while (window != nullptr && window != self && guard++ < 512) {
    if (covers(window, bounds, ignored_process_id)) {
      return window;
    }
    window = GetWindow(window, GW_HWNDNEXT);
  }
  return nullptr;
}

void set_topmost(HWND hwnd, bool topmost) {
  if (hwnd == nullptr) {
    return;
  }
  DWORD foreground_thread = 0;
  const bool attached = attach_to_foreground_thread(foreground_thread);
  SetWindowPos(hwnd, topmost ? HWND_TOPMOST : HWND_NOTOPMOST, 0, 0, 0, 0,
               SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
  if (attached) {
    AttachThreadInput(GetCurrentThreadId(), foreground_thread, FALSE);
  }
}

void raise_topmost(HWND hwnd) {
  set_topmost(hwnd, true);
}

void set_click_through_style(HWND hwnd, bool enabled) {
  if (hwnd == nullptr) {
    return;
  }
  LONG_PTR style = GetWindowLongPtrW(hwnd, GWL_EXSTYLE);
  if (enabled) {
    style |= WS_EX_TRANSPARENT | WS_EX_LAYERED;
  } else {
    style &= ~static_cast<LONG_PTR>(WS_EX_TRANSPARENT);
  }
  SetWindowLongPtrW(hwnd, GWL_EXSTYLE, style);
}

}  // namespace desktop_clock::platform
