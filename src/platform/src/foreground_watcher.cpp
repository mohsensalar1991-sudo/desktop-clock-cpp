#include "desktop_clock/platform/foreground_watcher.hpp"

#include <algorithm>
#include <cctype>

namespace desktop_clock::platform {
namespace {

constexpr DWORD kEventSystemForeground = 0x0003;
constexpr DWORD kWineventOutOfContext = 0x0000;
constexpr DWORD kWineventSkipOwnProcess = 0x0002;

std::string to_lower_ascii(std::string text) {
  for (char& c : text) {
    c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  }
  return text;
}

std::string wide_to_utf8(const wchar_t* text) {
  if (text == nullptr || text[0] == L'\0') {
    return {};
  }
  const int length = WideCharToMultiByte(CP_UTF8, 0, text, -1, nullptr, 0, nullptr, nullptr);
  if (length <= 1) {
    return {};
  }
  std::string result(static_cast<std::size_t>(length - 1), '\0');
  WideCharToMultiByte(CP_UTF8, 0, text, -1, result.data(), length - 1, nullptr, nullptr);
  return result;
}

thread_local ForegroundWatcher* active_watcher = nullptr;

}  // namespace

ForegroundWatcher::ForegroundWatcher() = default;

ForegroundWatcher::~ForegroundWatcher() {
  stop();
}

std::string ForegroundWatcher::normalize_process_name(const std::string& name) {
  auto space = [](char c) {
    return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\f' || c == '\v';
  };
  std::size_t start = 0;
  std::size_t end = name.size();
  while (start < end && space(name[start])) {
    ++start;
  }
  while (end > start && space(name[end - 1])) {
    --end;
  }
  std::string trimmed = name.substr(start, end - start);
  if (trimmed.size() >= 4 &&
      to_lower_ascii(trimmed.substr(trimmed.size() - 4)) == ".exe") {
    trimmed.resize(trimmed.size() - 4);
  }
  const std::size_t separator = trimmed.find_last_of("\\/");
  if (separator != std::string::npos && separator + 1 < trimmed.size()) {
    trimmed = trimmed.substr(separator + 1);
  }
  return to_lower_ascii(trimmed);
}

void ForegroundWatcher::set_watched_processes(const std::vector<std::string>& process_names) {
  watched_.clear();
  for (const std::string& name : process_names) {
    const std::string normalized = normalize_process_name(name);
    if (!normalized.empty()) {
      watched_.push_back(normalized);
    }
  }
}

bool ForegroundWatcher::should_hide_for(const std::string& process_name) const {
  if (watched_.empty()) {
    return false;
  }
  const std::string normalized = normalize_process_name(process_name);
  return std::find(watched_.begin(), watched_.end(), normalized) != watched_.end();
}

void ForegroundWatcher::start() {
  if (hook_ != nullptr) {
    return;
  }
  active_watcher = this;
  hook_ = SetWinEventHook(kEventSystemForeground, kEventSystemForeground, nullptr,
                          &ForegroundWatcher::win_event_proc, 0, 0,
                          kWineventOutOfContext | kWineventSkipOwnProcess);
  if (hook_ == nullptr) {
    active_watcher = nullptr;
  }
}

void ForegroundWatcher::stop() {
  if (hook_ != nullptr) {
    UnhookWinEvent(hook_);
    hook_ = nullptr;
  }
  if (active_watcher == this) {
    active_watcher = nullptr;
  }
}

std::string ForegroundWatcher::process_name_for_window(HWND window) {
  if (window == nullptr) {
    return {};
  }
  DWORD process_id = 0;
  GetWindowThreadProcessId(window, &process_id);
  if (process_id == 0) {
    return {};
  }
  HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, process_id);
  if (process == nullptr) {
    return {};
  }
  wchar_t path[MAX_PATH * 4] = {};
  DWORD size = static_cast<DWORD>(std::size(path));
  std::string result;
  if (QueryFullProcessImageNameW(process, 0, path, &size) != FALSE) {
    result = normalize_process_name(wide_to_utf8(path));
  }
  CloseHandle(process);
  return result;
}

std::string ForegroundWatcher::get_foreground_process_name() const {
  return process_name_for_window(GetForegroundWindow());
}

void CALLBACK ForegroundWatcher::win_event_proc(HWINEVENTHOOK, DWORD, HWND hwnd, LONG, LONG, DWORD,
                                                DWORD) {
  ForegroundWatcher* watcher = active_watcher;
  if (watcher == nullptr) {
    return;
  }
  const std::string name = process_name_for_window(hwnd);
  if (!name.empty() && watcher->foreground_changed) {
    watcher->foreground_changed(name);
  }
}

}  // namespace desktop_clock::platform
