#include "desktop_clock/platform/startup_registration.hpp"

#include <windows.h>

#include <cwchar>

#include "desktop_clock/core/app_identity.hpp"
#include "desktop_clock/core/settings/startup_command.hpp"

namespace desktop_clock::platform {
namespace {

constexpr wchar_t kRunKeyPath[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";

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

std::string wide_to_utf8(const std::wstring& wide) {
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

}  // namespace

std::string get_startup_registration_command() {
  HKEY key = nullptr;
  if (RegOpenKeyExW(HKEY_CURRENT_USER, kRunKeyPath, 0, KEY_READ, &key) != ERROR_SUCCESS) {
    return {};
  }
  const std::wstring value_name = utf8_to_wide(std::string(core::kStartupRegistryValueName));
  DWORD type = 0;
  DWORD bytes = 0;
  std::string result;
  if (RegQueryValueExW(key, value_name.c_str(), nullptr, &type, nullptr, &bytes) ==
          ERROR_SUCCESS &&
      type == REG_SZ && bytes > 0) {
    std::wstring buffer(bytes / sizeof(wchar_t) + 1, L'\0');
    DWORD capacity = bytes;
    if (RegQueryValueExW(key, value_name.c_str(), nullptr, &type,
                         reinterpret_cast<BYTE*>(buffer.data()), &capacity) == ERROR_SUCCESS) {
      buffer.resize(wcsnlen(buffer.c_str(), buffer.size()));
      result = wide_to_utf8(buffer);
    }
  }
  RegCloseKey(key);
  return result;
}

bool apply_startup_registration(bool run_at_windows_startup, const std::string& executable_path,
                                bool is_portable, std::string* error) {
  if (is_portable) {
    return true;
  }
  if (error != nullptr) {
    error->clear();
  }
  const std::string stored = get_startup_registration_command();
  const std::string argument(core::settings::kStartupArgument);

  if (run_at_windows_startup) {
    if (core::settings::startup_command_matches(stored, executable_path, argument)) {
      return true;
    }
    HKEY key = nullptr;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, kRunKeyPath, 0, nullptr, 0, KEY_SET_VALUE, nullptr,
                        &key, nullptr) != ERROR_SUCCESS) {
      if (error != nullptr) {
        *error = "The Windows startup key could not be opened.";
      }
      return false;
    }
    const std::wstring value_name = utf8_to_wide(std::string(core::kStartupRegistryValueName));
    const std::string command =
        core::settings::build_startup_command(executable_path, argument);
    const std::wstring wide_command = utf8_to_wide(command);
    const DWORD bytes = static_cast<DWORD>((wide_command.size() + 1) * sizeof(wchar_t));
    const LONG written = RegSetValueExW(key, value_name.c_str(), 0, REG_SZ,
                                        reinterpret_cast<const BYTE*>(wide_command.c_str()),
                                        bytes);
    RegCloseKey(key);
    if (written != ERROR_SUCCESS) {
      if (error != nullptr) {
        *error = "The Windows startup registration could not be written.";
      }
      return false;
    }
    if (!core::settings::startup_command_matches(get_startup_registration_command(),
                                                 executable_path, argument)) {
      if (error != nullptr) {
        *error = "The Windows startup registration could not be verified after writing it.";
      }
      return false;
    }
    return true;
  }

  if (stored.empty()) {
    return true;
  }
  HKEY key = nullptr;
  if (RegOpenKeyExW(HKEY_CURRENT_USER, kRunKeyPath, 0, KEY_SET_VALUE, &key) != ERROR_SUCCESS) {
    if (error != nullptr) {
      *error = "The Windows startup key could not be opened.";
    }
    return false;
  }
  const std::wstring value_name = utf8_to_wide(std::string(core::kStartupRegistryValueName));
  const LONG deleted = RegDeleteValueW(key, value_name.c_str());
  RegCloseKey(key);
  if (deleted != ERROR_SUCCESS && deleted != ERROR_FILE_NOT_FOUND) {
    if (error != nullptr) {
      *error = "The Windows startup registration could not be removed.";
    }
    return false;
  }
  if (!get_startup_registration_command().empty()) {
    if (error != nullptr) {
      *error = "The Windows startup registration could not be verified after removing it.";
    }
    return false;
  }
  return true;
}

}  // namespace desktop_clock::platform
