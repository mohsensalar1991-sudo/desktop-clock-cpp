#pragma once

#include <cstdint>
#include <string>
#include <string_view>

namespace desktop_clock::core {

// Shared identity strings of the application.
inline constexpr std::string_view kAppName = "Desktop Clock Native";
inline constexpr std::string_view kExeName = "DesktopClockNative.exe";
inline constexpr std::string_view kDataDirectoryName = "DesktopClockNative";
inline constexpr std::string_view kTrayTooltip = "Desktop Clock Native";
inline constexpr std::string_view kInstanceIdentityPrefix = "DesktopClockNative";
inline constexpr std::string_view kShowSettingsMessageName =
    "DesktopClockNative.Application.ShowSettings";
inline constexpr std::string_view kStartupRegistryValueName = "DesktopClockNative";
inline constexpr std::string_view kLogFileNamePrefix = "desktopclocknative-";
inline constexpr std::string_view kVersion = "1.0.0";

// FNV-1a 32-bit hash over UTF-16 code units.
std::uint32_t fnv1a32(std::u16string_view text) noexcept;

// Derives the per-installation identity used for the single-instance mutex,
// widget caption and show-settings message target: a whitespace-only input
// falls back to "DesktopClockNative.default"; otherwise trailing '\' and '/'
// are removed, the path is case-folded, and the result is
// "DesktopClockNative." followed by 8 uppercase hex digits.
std::string derive_instance_identity(std::u16string_view data_directory);

// Widget window caption and single-instance mutex name for one installation:
// "Desktop Clock Native [DesktopClockNative.<hash>]" and
// "Local\\DesktopClockNative.<hash>".
std::string widget_title_for_data_directory(std::u16string_view data_directory);
std::string mutex_name_for_data_directory(std::u16string_view data_directory);

}  // namespace desktop_clock::core
