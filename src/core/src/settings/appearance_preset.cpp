#include "desktop_clock/core/settings/appearance_preset.hpp"

#include "desktop_clock/core/settings/settings.hpp"
#include "internal/text_utils.hpp"

namespace desktop_clock::core::settings {
namespace {

std::string resolve_date_font(const std::optional<std::string>& font_family,
                              const std::string& legacy_font_family) {
  if (font_family.has_value() && !detail::is_blank_ascii(*font_family)) {
    return *font_family;
  }
  if (detail::is_blank_ascii(legacy_font_family)) {
    return "Segoe UI";
  }
  return legacy_font_family;
}

}  // namespace

void AppearancePreset::apply_to(AppSettings& settings) const {
  settings.active_preset = name;
  const StrutWeights weights = font_weights;

  auto& appearance = settings.appearance;
  appearance.background_mode = background_mode;
  appearance.background_color = background_color;
  appearance.background_opacity = background_opacity;
  appearance.corner_radius = corner_radius;
  appearance.show_border = show_border;
  appearance.border_color = border_color;
  appearance.border_thickness = border_thickness;
  appearance.padding = padding;
  appearance.line_gap = line_gap;
  appearance.text_style = text_style;
  appearance.shadow_opacity = shadow_opacity;
  appearance.card_shadow = card_shadow;

  settings.clock.color = clock_color;
  settings.clock.font_family = clock_font_family;
  settings.clock.font_size = clock_font_size;
  settings.clock.font_weight = weights.clock;
  settings.clock.alignment = clock_alignment;

  settings.dates.persian.color = persian_date_color;
  settings.dates.persian.font_family = resolve_date_font(persian_font_family, date_font_family);
  settings.dates.persian.font_size = persian_font_size;
  settings.dates.persian.font_weight = weights.persian;

  settings.dates.gregorian.color = gregorian_date_color;
  settings.dates.gregorian.font_family =
      resolve_date_font(gregorian_font_family, date_font_family);
  settings.dates.gregorian.font_size = gregorian_font_size;
  settings.dates.gregorian.font_weight = weights.gregorian;
}

AppearancePreset AppearancePreset::from_settings(const std::string& name,
                                                 const AppSettings& settings,
                                                 bool is_built_in) {
  AppearancePreset preset;
  preset.name = name;
  preset.is_built_in = is_built_in;
  preset.background_mode = settings.appearance.background_mode;
  preset.background_color = settings.appearance.background_color;
  preset.background_opacity = settings.appearance.background_opacity;
  preset.corner_radius = settings.appearance.corner_radius;
  preset.show_border = settings.appearance.show_border;
  preset.border_color = settings.appearance.border_color;
  preset.border_thickness = settings.appearance.border_thickness;
  preset.padding = settings.appearance.padding;
  preset.line_gap = settings.appearance.line_gap;
  preset.text_style = settings.appearance.text_style;
  preset.shadow_opacity = settings.appearance.shadow_opacity;
  preset.card_shadow = settings.appearance.card_shadow;
  preset.clock_alignment = settings.clock.alignment;
  preset.clock_color = settings.clock.color;
  preset.persian_date_color = settings.dates.persian.color;
  preset.gregorian_date_color = settings.dates.gregorian.color;
  preset.clock_font_family = settings.clock.font_family;
  preset.date_font_family = settings.dates.persian.font_family;
  preset.persian_font_family = settings.dates.persian.font_family;
  preset.gregorian_font_family = settings.dates.gregorian.font_family;
  preset.clock_font_size = settings.clock.font_size;
  preset.persian_font_size = settings.dates.persian.font_size;
  preset.gregorian_font_size = settings.dates.gregorian.font_size;
  preset.font_weights.clock = settings.clock.font_weight;
  preset.font_weights.persian = settings.dates.persian.font_weight;
  preset.font_weights.gregorian = settings.dates.gregorian.font_weight;
  return preset;
}

}  // namespace desktop_clock::core::settings
