#include "desktop_clock/platform/settings_services.hpp"

#include <windows.h>
#include <knownfolders.h>
#include <shellapi.h>
#include <shlobj.h>
#include <tlhelp32.h>

#include <algorithm>
#include <exception>
#include <filesystem>
#include <string>
#include <utility>
#include <vector>

#include "desktop_clock/core/input/hotkey_text.hpp"
#include "desktop_clock/platform/monitor_service.hpp"
#include "desktop_clock/platform/startup_registration.hpp"

namespace desktop_clock::platform {
namespace {

constexpr wchar_t kProbeWindowClass[] = L"DesktopClockNative.HotkeyProbeWindow";

char ascii_lower_char(char c) {
  return (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c;
}

bool ascii_less_ignore_case(std::string_view left, std::string_view right) {
  const std::size_t count = std::min(left.size(), right.size());
  for (std::size_t i = 0; i < count; ++i) {
    const char l = ascii_lower_char(left[i]);
    const char r = ascii_lower_char(right[i]);
    if (l != r) {
      return l < r;
    }
  }
  return left.size() < right.size();
}

bool ascii_equals_ignore_case(std::string_view left, std::string_view right) {
  if (left.size() != right.size()) {
    return false;
  }
  for (std::size_t i = 0; i < left.size(); ++i) {
    if (ascii_lower_char(left[i]) != ascii_lower_char(right[i])) {
      return false;
    }
  }
  return true;
}

std::filesystem::path local_app_data_folder() {
  PWSTR raw = nullptr;
  if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &raw)) && raw != nullptr) {
    std::filesystem::path base(raw);
    CoTaskMemFree(raw);
    return base;
  }
  wchar_t buffer[MAX_PATH] = {};
  const DWORD length = GetEnvironmentVariableW(L"LOCALAPPDATA", buffer, MAX_PATH);
  if (length > 0 && length < MAX_PATH) {
    return std::filesystem::path(buffer);
  }
  return {};
}

}  // namespace

std::string utf8_from_wide(const std::wstring& wide) {
  if (wide.empty()) {
    return {};
  }
  const int length = WideCharToMultiByte(CP_UTF8, 0, wide.data(), static_cast<int>(wide.size()),
                                         nullptr, 0, nullptr, nullptr);
  if (length <= 0) {
    return {};
  }
  std::string utf8(static_cast<std::size_t>(length), '\0');
  WideCharToMultiByte(CP_UTF8, 0, wide.data(), static_cast<int>(wide.size()), utf8.data(), length,
                      nullptr, nullptr);
  return utf8;
}

std::wstring wide_from_utf8(std::string_view utf8) {
  if (utf8.empty()) {
    return {};
  }
  const int length =
      MultiByteToWideChar(CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()), nullptr, 0);
  if (length <= 0) {
    return {};
  }
  std::wstring wide(static_cast<std::size_t>(length), L'\0');
  MultiByteToWideChar(CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()), wide.data(), length);
  return wide;
}

std::vector<ui::MonitorChoiceInfo> settings_monitor_choices() {
  std::vector<ui::MonitorChoiceInfo> result;
  for (const MonitorInfo& monitor : get_monitors()) {
    ui::MonitorChoiceInfo info;
    info.device_name = monitor.device_name;
    info.friendly_name = monitor.friendly_name.empty() ? monitor.device_name : monitor.friendly_name;
    info.ordinal = monitor.ordinal;
    info.bounds_left = monitor.bounds.left;
    info.bounds_top = monitor.bounds.top;
    info.bounds_width = rect_width(monitor.bounds);
    info.bounds_height = rect_height(monitor.bounds);
    info.work_left = monitor.work_area.left;
    info.work_top = monitor.work_area.top;
    info.work_right = monitor.work_area.right;
    info.work_bottom = monitor.work_area.bottom;
    info.scale = static_cast<double>(monitor.dpi) / 96.0;
    info.is_primary = monitor.is_primary;
    result.push_back(std::move(info));
  }
  return result;
}

std::vector<std::string> running_process_names() {
  std::vector<std::string> names;
  const HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
  if (snapshot == INVALID_HANDLE_VALUE) {
    return names;
  }
  PROCESSENTRY32W entry{};
  entry.dwSize = sizeof(entry);
  if (Process32FirstW(snapshot, &entry) != FALSE) {
    do {
      std::wstring name(entry.szExeFile);
      if (name.size() > 4 &&
          ascii_equals_ignore_case(utf8_from_wide(name.substr(name.size() - 4)), ".exe")) {
        name.resize(name.size() - 4);
      }
      const std::string utf8 = utf8_from_wide(name);
      if (utf8.empty() || ascii_equals_ignore_case(utf8, "[System Process]")) {
        continue;
      }
      bool duplicate = false;
      for (const std::string& existing : names) {
        if (ascii_equals_ignore_case(existing, utf8)) {
          duplicate = true;
          break;
        }
      }
      if (!duplicate) {
        names.push_back(utf8);
      }
    } while (Process32NextW(snapshot, &entry) != FALSE);
  }
  CloseHandle(snapshot);
  std::sort(names.begin(), names.end(), ascii_less_ignore_case);
  return names;
}

bool is_hotkey_combination_available(int modifiers, int virtual_key) {
  WNDCLASSEXW window_class{};
  window_class.cbSize = sizeof(window_class);
  window_class.lpfnWndProc = DefWindowProcW;
  window_class.hInstance = GetModuleHandleW(nullptr);
  window_class.lpszClassName = kProbeWindowClass;
  const bool registered = RegisterClassExW(&window_class) != 0;
  const bool class_exists = !registered && GetLastError() == ERROR_CLASS_ALREADY_EXISTS;
  if (!registered && !class_exists) {
    return true;
  }
  HWND probe = CreateWindowExW(0, kProbeWindowClass, L"", WS_OVERLAPPED, 0, 0, 0, 0, nullptr,
                               nullptr, window_class.hInstance, nullptr);
  if (probe == nullptr) {
    return true;
  }
  const bool available = RegisterHotKey(probe, 1, static_cast<UINT>(modifiers),
                                        static_cast<UINT>(virtual_key)) != FALSE;
  if (available) {
    UnregisterHotKey(probe, 1);
  }
  DestroyWindow(probe);
  if (registered) {
    UnregisterClassW(kProbeWindowClass, window_class.hInstance);
  }
  return available;
}

bool startup_registration_registered() {
  return !get_startup_registration_command().empty();
}

std::string executable_path_utf8() {
  std::wstring buffer(MAX_PATH, L'\0');
  for (;;) {
    const DWORD length =
        GetModuleFileNameW(nullptr, buffer.data(), static_cast<DWORD>(buffer.size()));
    if (length == 0) {
      return {};
    }
    if (length < buffer.size()) {
      buffer.resize(length);
      return utf8_from_wide(buffer);
    }
    buffer.resize(buffer.size() * 2);
  }
}

void open_folder_in_explorer(const std::string& path_utf8) {
  if (path_utf8.empty()) {
    return;
  }
  const std::wstring folder = wide_from_utf8(path_utf8);
  ShellExecuteW(nullptr, L"open", folder.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
}

core::DateTime current_local_datetime() {
  SYSTEMTIME local{};
  GetLocalTime(&local);
  try {
    return core::DateTime(local.wYear, local.wMonth, local.wDay, local.wHour, local.wMinute,
                          local.wSecond, local.wMilliseconds);
  } catch (const std::exception&) {
    return core::DateTime(2026, 1, 1, 0, 0, 0);
  }
}

}  // namespace desktop_clock::platform
