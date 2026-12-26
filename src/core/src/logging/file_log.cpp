#include "desktop_clock/core/logging/file_log.hpp"

#include <chrono>
#include <cstdio>
#include <ctime>
#include <fstream>
#include <system_error>
#include <utility>

namespace desktop_clock::core::logging {

FileLog::FileLog(std::filesystem::path directory, std::string prefix, int retention_days)
    : directory_(std::move(directory)),
      prefix_(std::move(prefix)),
      retention_days_(retention_days) {
  std::error_code ec;
  std::filesystem::create_directories(directory_, ec);
}

FileLog::LocalNow FileLog::local_now() {
  LocalNow now;
  const auto clock_now = std::chrono::system_clock::now();
  const std::time_t seconds = std::chrono::system_clock::to_time_t(clock_now);
  const auto milliseconds =
      std::chrono::duration_cast<std::chrono::milliseconds>(clock_now.time_since_epoch()) %
      1000;
  now.milliseconds = static_cast<long long>(milliseconds.count());
  if (now.milliseconds < 0) {
    now.milliseconds += 1000;
  }
#ifdef _WIN32
  localtime_s(&now.parts, &seconds);
#else
  localtime_r(&seconds, &now.parts);
#endif
  return now;
}

std::string FileLog::format_timestamp(const LocalNow& now) {
  char buffer[32] = {};
  std::strftime(buffer, sizeof(buffer), "%Y-%m-%d %H:%M:%S", &now.parts);
  char stamp[48] = {};
  std::snprintf(stamp, sizeof(stamp), "%s.%03lld", buffer, now.milliseconds);
  return stamp;
}

std::filesystem::path FileLog::current_file() const {
  const LocalNow now = local_now();
  char day[16] = {};
  std::strftime(day, sizeof(day), "%Y%m%d", &now.parts);
  return directory_ / (prefix_ + "-" + day + ".log");
}

void FileLog::info(std::string_view message) {
  write("INFO ", message, {});
}

void FileLog::warn(std::string_view message) {
  write("WARN ", message, {});
}

void FileLog::error(std::string_view message, std::string_view detail) {
  write("ERROR", message, detail);
}

void FileLog::write(std::string_view level, std::string_view message, std::string_view detail) {
  try {
    std::lock_guard<std::mutex> lock(gate_);
    std::error_code ec;
    std::filesystem::create_directories(directory_, ec);
    const LocalNow now = local_now();
    cleanup_old_files_if_needed(now);

    char day[16] = {};
    std::strftime(day, sizeof(day), "%Y%m%d", &now.parts);
    const std::filesystem::path file = directory_ / (prefix_ + "-" + day + ".log");

    std::string line = format_timestamp(now) + " " + std::string(level) + " " +
                       std::string(message) + "\n";
    if (!detail.empty()) {
      line += "    " + std::string(detail) + "\n";
    }
    std::ofstream output(file, std::ios::binary | std::ios::app);
    if (output) {
      output.write(line.data(), static_cast<std::streamsize>(line.size()));
      output.flush();
    }
  } catch (...) {
    // Logging must never be the reason the application stops working.
  }
}

void FileLog::cleanup_old_files_if_needed(const LocalNow& now) {
  if (retention_days_ <= 0) {
    return;
  }
  char day[16] = {};
  std::strftime(day, sizeof(day), "%Y%m%d", &now.parts);
  const std::string today = day;
  if (cleanup_day_ == today) {
    return;
  }
  cleanup_day_ = today;

  std::error_code ec;
  const auto cutoff = std::filesystem::file_time_type::clock::now() -
                      std::chrono::hours(24 * retention_days_);
  const std::string prefix = prefix_ + "-";
  for (const auto& entry : std::filesystem::directory_iterator(directory_, ec)) {
    if (ec) {
      break;
    }
    std::error_code entry_ec;
    if (!entry.is_regular_file(entry_ec) || entry_ec) {
      continue;
    }
    const std::string name = entry.path().filename().string();
    if (name.rfind(prefix, 0) != 0 || name.size() < prefix.size() + 4 ||
        name.substr(name.size() - 4) != ".log") {
      continue;
    }
    std::error_code time_ec;
    const auto write_time = entry.last_write_time(time_ec);
    if (time_ec) {
      continue;
    }
    if (write_time < cutoff) {
      std::error_code remove_ec;
      std::filesystem::remove(entry.path(), remove_ec);
    }
  }
}

}  // namespace desktop_clock::core::logging
