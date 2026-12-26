#include "desktop_clock/core/settings/startup_command.hpp"

#include "internal/text_utils.hpp"

namespace desktop_clock::core::settings {
std::string build_startup_command(std::string_view executable_path,
                                  std::string_view arguments) {
  const std::string_view trimmed_path = detail::trim_ascii(executable_path);
  if (trimmed_path.empty()) {
    return {};
  }
  std::string command = "\"" + std::string(trimmed_path) + "\"";
  const std::string_view trimmed_args = detail::trim_ascii(arguments);
  if (!trimmed_args.empty()) {
    command += " ";
    command += trimmed_args;
  }
  return command;
}

bool startup_command_matches(std::string_view stored_command,
                             std::string_view executable_path, std::string_view arguments) {
  if (detail::is_blank_ascii(stored_command)) {
    return false;
  }
  const std::string expected = build_startup_command(executable_path, arguments);
  return detail::equals_ignore_ascii_case(detail::trim_ascii(stored_command), expected);
}

}  // namespace desktop_clock::core::settings
