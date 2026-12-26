#include "desktop_clock/core/settings/default_settings.hpp"

namespace desktop_clock::core::settings {

std::vector<AppearancePreset> create_built_in_presets() {
  AppearancePreset minimal;
  minimal.name = std::string(kMinimalPresetName);
  minimal.is_built_in = true;
  minimal.background_mode = BackgroundMode::Transparent;
  minimal.background_color = "#00000000";
  minimal.background_opacity = 0;
  minimal.corner_radius = 0;
  minimal.show_border = false;
  minimal.padding = 8;
  minimal.line_gap = 2.0;
  minimal.text_style = TextStyle::Outline;
  minimal.clock_color = "#FFFFFFFF";
  minimal.persian_date_color = "#FFEDEDED";
  minimal.gregorian_date_color = "#FFCFCFCF";
  minimal.clock_font_family = "Segoe UI Variable Display";
  minimal.date_font_family = "Segoe UI";
  minimal.persian_font_family = "Segoe UI";
  minimal.gregorian_font_family = "Segoe UI";
  minimal.clock_font_size = 60.0;
  minimal.persian_font_size = 18.0;
  minimal.gregorian_font_size = 16.0;
  minimal.font_weights = StrutWeights{700, 600, 400};

  AppearancePreset classic;
  classic.name = std::string(kClassicPresetName);
  classic.is_built_in = true;
  classic.background_mode = BackgroundMode::SemiTransparent;
  classic.background_color = "#FF16181D";
  classic.background_opacity = 72;
  classic.corner_radius = 18;
  classic.show_border = true;
  classic.border_color = "#33FFFFFF";
  classic.border_thickness = 1;
  classic.padding = 26;
  classic.line_gap = 6.0;
  classic.text_style = TextStyle::Shadow;
  classic.clock_color = "#FFFFFFFF";
  classic.persian_date_color = "#FFE9E9E9";
  classic.gregorian_date_color = "#FFB8BCC6";
  classic.clock_font_family = "Segoe UI Variable Display";
  classic.date_font_family = "Segoe UI";
  classic.persian_font_family = "Segoe UI";
  classic.gregorian_font_family = "Segoe UI";
  classic.clock_font_size = 66.0;
  classic.persian_font_size = 20.0;
  classic.gregorian_font_size = 18.0;
  classic.font_weights = StrutWeights{700, 600, 400};

  AppearancePreset cinema;
  cinema.name = std::string(kCinemaPresetName);
  cinema.is_built_in = true;
  cinema.background_mode = BackgroundMode::Transparent;
  cinema.background_color = "#00000000";
  cinema.background_opacity = 0;
  cinema.corner_radius = 0;
  cinema.show_border = false;
  cinema.padding = 12;
  cinema.line_gap = 10.0;
  cinema.text_style = TextStyle::Shadow;
  cinema.clock_color = "#FFF2F4F8";
  cinema.persian_date_color = "#FFD9DEE8";
  cinema.gregorian_date_color = "#FFAEB6C4";
  cinema.clock_font_family = "Segoe UI Variable Display";
  cinema.date_font_family = "Segoe UI";
  cinema.persian_font_family = "Segoe UI";
  cinema.gregorian_font_family = "Segoe UI";
  cinema.clock_font_size = 96.0;
  cinema.persian_font_size = 24.0;
  cinema.gregorian_font_size = 20.0;
  cinema.font_weights = StrutWeights{800, 600, 400};

  return {minimal, classic, cinema};
}

AppSettings create_default_settings() {
  AppSettings settings;
  settings.schema_version = AppSettings::kCurrentSchemaVersion;
  settings.active_preset = std::string(kClassicPresetName);
  settings.presets = create_built_in_presets();
  for (const AppearancePreset& preset : settings.presets) {
    if (preset.name == kClassicPresetName) {
      preset.apply_to(settings);
      break;
    }
  }
  return settings;
}

void restore_defaults(AppSettings& settings) {
  std::vector<AppearancePreset> custom_presets;
  for (const AppearancePreset& preset : settings.presets) {
    if (!preset.is_built_in) {
      custom_presets.push_back(preset);
    }
  }
  AppSettings fresh = create_default_settings();
  fresh.presets.insert(fresh.presets.end(), custom_presets.begin(), custom_presets.end());
  settings = fresh;
}

}  // namespace desktop_clock::core::settings
