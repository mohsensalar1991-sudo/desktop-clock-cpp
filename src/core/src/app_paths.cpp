#include "desktop_clock/core/app_paths.hpp"

#include "desktop_clock/core/app_identity.hpp"

namespace desktop_clock::core {

std::filesystem::path resolve_data_directory(const std::filesystem::path& application_folder,
                                             const std::filesystem::path& local_app_data,
                                             bool portable_marker_exists,
                                             bool portable_argument) {
  if (portable_marker_exists || portable_argument) {
    return application_folder;
  }
  return local_app_data / std::filesystem::path(std::string(kDataDirectoryName));
}

bool has_command_line_flag(const std::vector<std::string>& arguments, std::string_view flag) {
  auto lower = [](char c) {
    return (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c;
  };
  for (const std::string& argument : arguments) {
    if (argument.size() != flag.size()) {
      continue;
    }
    bool equal = true;
    for (std::size_t i = 0; i < argument.size(); ++i) {
      if (lower(argument[i]) != lower(flag[i])) {
        equal = false;
        break;
      }
    }
    if (equal) {
      return true;
    }
  }
  return false;
}

}  // namespace desktop_clock::core
