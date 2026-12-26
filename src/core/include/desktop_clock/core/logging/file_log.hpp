#pragma once

#include <filesystem>
#include <mutex>
#include <string>
#include <string_view>

namespace desktop_clock::core::logging {

// Rolling text log: one file per day named
// "<prefix>-YYYYMMDD.log" next to the settings, older files removed after a
// retention period. Logging never throws: a failed write is dropped.
class FileLog {
 public:
  FileLog(std::filesystem::path directory, std::string prefix = "desktopclock",
          int retention_days = 7);

  FileLog(const FileLog&) = delete;
  FileLog& operator=(const FileLog&) = delete;

  // Path of today's log file.
  std::filesystem::path current_file() const;

  void info(std::string_view message);
  void warn(std::string_view message);
  void error(std::string_view message, std::string_view detail = {});

 private:
  struct LocalNow {
    std::tm parts{};
    long long milliseconds = 0;
  };

  static LocalNow local_now();
  static std::string format_timestamp(const LocalNow& now);

  void write(std::string_view level, std::string_view message, std::string_view detail);
  void cleanup_old_files_if_needed(const LocalNow& now);

  std::filesystem::path directory_;
  std::string prefix_;
  int retention_days_;
  std::mutex gate_;
  std::string cleanup_day_;
};

}  // namespace desktop_clock::core::logging
