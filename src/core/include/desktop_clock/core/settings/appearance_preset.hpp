#pragma once

#include <optional>
#include <string>

#include "desktop_clock/core/settings/enums.hpp"

namespace desktop_clock::core::settings {

struct AppSettings;

struct StrutWeights {
  int clock = 700;
  int persian = 600;
  int gregorian = 400;
};

// A named, recolourable subset of the appearance settings.
struct AppearancePreset {
  std::string name = "Custom";
  bool is_built_in = false;

  BackgroundMode background_mode = BackgroundMode::SemiTransparent;
  std::string background_color = "#FF101114";
  int background_opacity = 70;
  int corner_radius = 18;
  bool show_border = false;
  std::string border_color = "#33FFFFFF";
  int border_thickness = 1;
  int padding = 24;
  double line_gap = 6.0;
  TextStyle text_style = TextStyle::Shadow;
  int shadow_opacity = 55;
  int card_shadow = 0;
  TextAlignment clock_alignment = TextAlignment::Center;

  std::string clock_color = "#FFFFFFFF";
  std::string persian_date_color = "#FFE8E8E8";
  std::string gregorian_date_color = "#FFB4B4B4";

  std::string clock_font_family = "Segoe UI Variable Display";
  // Single date font kept for old presets; new presets use the two below.
  std::string date_font_family = "Segoe UI";
  std::optional<std::string> persian_font_family;
  std::optional<std::string> gregorian_font_family;

  double clock_font_size = 64.0;
  double persian_font_size = 20.0;
  double gregorian_font_size = 18.0;

  StrutWeights font_weights;

  void apply_to(AppSettings& settings) const;

  static AppearancePreset from_settings(const std::string& name, const AppSettings& settings,
                                        bool is_built_in = false);
};

}  // namespace desktop_clock::core::settings
