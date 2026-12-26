#pragma once

#include <string>
#include <vector>

#include "desktop_clock/core/settings/settings.hpp"

namespace desktop_clock::core::settings {

inline constexpr double kMinFontSize = 8;
inline constexpr double kMaxFontSize = 400;
inline constexpr int kMinMargin = -4000;
inline constexpr int kMaxMargin = 8000;
inline constexpr int kMinBackgroundOpacity = 0;
inline constexpr int kMaxBackgroundOpacity = 100;
inline constexpr int kMinWindowOpacity = 20;
inline constexpr int kMaxWindowOpacity = 100;
inline constexpr int kMinCornerRadius = 0;
inline constexpr int kMaxCornerRadius = 120;
inline constexpr int kMinBorderThickness = 0;
inline constexpr int kMaxBorderThickness = 12;
inline constexpr int kMinPadding = 0;
inline constexpr int kMaxPadding = 160;
inline constexpr double kMinLineGap = 0;
inline constexpr double kMaxLineGap = 80;
inline constexpr int kMinShadowOpacity = 0;
inline constexpr int kMaxShadowOpacity = 100;
inline constexpr int kMinCardShadow = 0;
inline constexpr int kMaxCardShadow = 100;
inline constexpr int kMinAutoHideDelaySeconds = 0;
inline constexpr int kMaxAutoHideDelaySeconds = 600;
inline constexpr int kMinStartupDelaySeconds = 0;
inline constexpr int kMaxStartupDelaySeconds = 120;

// Repairs settings in place; returns what changed.
std::vector<std::string> normalize_settings(AppSettings& settings);

// Reports duplicate enabled global hotkeys.
std::vector<std::string> find_hotkey_conflicts(const AppSettings& settings);

}  // namespace desktop_clock::core::settings
