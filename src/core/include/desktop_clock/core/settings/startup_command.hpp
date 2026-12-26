#pragma once

#include <string>
#include <string_view>

namespace desktop_clock::core::settings {

inline constexpr std::string_view kStartupArgument = "--startup";

// Builds the quoted executable plus arguments string the registry holds.
std::string build_startup_command(std::string_view executable_path,
                                  std::string_view arguments);

bool startup_command_matches(std::string_view stored_command,
                             std::string_view executable_path, std::string_view arguments);

}  // namespace desktop_clock::core::settings
