#include <chrono>
#include <filesystem>
#include <fstream>
#include <string>

#include "desktop_clock/core/logging/file_log.hpp"
#include "support/temp_dir.hpp"
#include "test_framework.hpp"

namespace {

using desktop_clock::core::logging::FileLog;

std::string read_all(const std::filesystem::path& path) {
  return test_support::read_file(path);
}

bool contains_text(const std::string& text, const std::string& needle) {
  return text.find(needle) != std::string::npos;
}

}  // namespace

TEST_CASE(file_log_writes_one_file_per_day_with_levels_and_detail) {
  test_support::TempDir directory;
  FileLog log(directory.path() / "logs", "desktopclocknative", 7);
  const std::filesystem::path file = log.current_file();
  CHECK(file.filename().string().rfind("desktopclocknative-", 0) == 0);
  CHECK(file.filename().string().size() == std::string("desktopclocknative-").size() + 8 + 4);
  CHECK(file.extension() == ".log");
  CHECK(file.parent_path() == directory.path() / "logs");

  log.info("Started cleanly.");
  log.warn("The interface language could not be saved.");
  log.error("Registering hotkeys failed.", "std::runtime_error: boom");
  CHECK(test_support::file_exists(file));
  const std::string contents = read_all(file);
  CHECK(contains_text(contents, " INFO  Started cleanly."));
  CHECK(contains_text(contents, " WARN  The interface language could not be saved."));
  CHECK(contains_text(contents, " ERROR Registering hotkeys failed."));
  CHECK(contains_text(contents, "\n    std::runtime_error: boom\n"));

  // The timestamp has the expected shape: date time with milliseconds.
  CHECK(contents.size() > 24);
  CHECK_EQ(contents[4], '-');
  CHECK_EQ(contents[7], '-');
  CHECK_EQ(contents[10], ' ');
  CHECK_EQ(contents[13], ':');
  CHECK_EQ(contents[16], ':');
  CHECK_EQ(contents[19], '.');
}

TEST_CASE(file_log_appends_and_removes_old_files_only) {
  test_support::TempDir directory;
  const std::filesystem::path logs = directory.path() / "logs";
  std::error_code ec;
  std::filesystem::create_directories(logs, ec);
  const std::filesystem::path old_file = logs / "desktopclocknative-20200101.log";
  const std::filesystem::path recent_file = logs / "desktopclocknative-20200102.log";
  const std::filesystem::path other_file = logs / "notes.txt";
  CHECK(test_support::write_file(old_file, "old\n"));
  CHECK(test_support::write_file(recent_file, "recent\n"));
  CHECK(test_support::write_file(other_file, "keep\n"));
  const auto old_time = std::filesystem::file_time_type::clock::now() -
                        std::chrono::hours(24 * 30);
  std::filesystem::last_write_time(old_file, old_time, ec);
  CHECK(!ec);

  FileLog log(logs, "desktopclocknative", 7);
  log.info("first");
  log.info("second");
  CHECK(!test_support::file_exists(old_file));
  CHECK(test_support::file_exists(recent_file));
  CHECK(test_support::file_exists(other_file));
  const std::string contents = read_all(log.current_file());
  CHECK(contains_text(contents, "first"));
  CHECK(contains_text(contents, "second"));
}

TEST_CASE(file_log_swallows_write_failures_and_honours_the_prefix) {
  test_support::TempDir directory;
  const std::filesystem::path blocker = directory.path() / "blocker";
  CHECK(test_support::write_file(blocker, "a file, not a folder\n"));
  // Using a regular file as the log directory makes every write fail; the
  // logger must stay silent rather than throw.
  FileLog broken(blocker, "myprefix", 7);
  broken.info("dropped");
  broken.error("dropped", "detail");
  CHECK(broken.current_file().filename().string().rfind("myprefix-", 0) == 0);

  FileLog custom(directory.path() / "other", "myprefix", 7);
  custom.warn("kept");
  CHECK(test_support::file_exists(custom.current_file()));
  CHECK(contains_text(read_all(custom.current_file()), " WARN  kept"));
  // A zero or negative retention disables cleanup without breaking writes.
  FileLog no_cleanup(directory.path() / "other", "myprefix", 0);
  no_cleanup.info("still written");
  CHECK(contains_text(read_all(no_cleanup.current_file()), "still written"));
}
