#pragma once

#include <string_view>
#include <vector>

#include "desktop_clock/core/settings/settings.hpp"

namespace desktop_clock::core::settings {

inline constexpr std::string_view kMinimalPresetName = "Minimal";
inline constexpr std::string_view kClassicPresetName = "Classic";
inline constexpr std::string_view kCinemaPresetName = "Cinema";

// Complete, validated default configuration (Classic look applied).
AppSettings create_default_settings();

// The three built-in presets, always returned fresh.
std::vector<AppearancePreset> create_built_in_presets();

// Resets settings to factory values, keeping custom (non built-in) presets.
void restore_defaults(AppSettings& settings);

}  // namespace desktop_clock::core::settings
