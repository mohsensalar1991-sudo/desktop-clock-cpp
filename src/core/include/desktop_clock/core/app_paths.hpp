#pragma once

#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace desktop_clock::core {

inline constexpr std::string_view kPortableMarkerFileName = "portable.txt";
inline constexpr std::string_view kStartupArgumentFlag = "--startup";
inline constexpr std::string_view kPortableArgumentFlag = "--portable";

// Portable mode (a portable.txt beside the EXE or --portable) keeps the data in
// the application folder; otherwise it lives in
// %LOCALAPPDATA%\DesktopClockNative.
std::filesystem::path resolve_data_directory(const std::filesystem::path& application_folder,
                                             const std::filesystem::path& local_app_data,
                                             bool portable_marker_exists,
                                             bool portable_argument);

bool has_command_line_flag(const std::vector<std::string>& arguments, std::string_view flag);

}  // namespace desktop_clock::core
