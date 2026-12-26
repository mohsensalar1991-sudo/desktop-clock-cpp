#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "desktop_clock/core/settings/analog_settings.hpp"
#include "desktop_clock/core/settings/settings.hpp"

namespace desktop_clock::render {

struct Rect {
  int x = 0;
  int y = 0;
  int width = 0;
  int height = 0;

  bool operator==(const Rect&) const = default;
};

struct WidgetLine {
  std::string text;
  std::string font_family;
  int pixel_size = 12;
  int font_weight = 400;
  bool italic = false;
  bool strikeout = false;
  std::uint32_t color_argb = 0xFFFFFFFFu;
  core::settings::TextStyle style = core::settings::TextStyle::Shadow;
  Rect bounds;
  bool right_to_left = false;
  core::settings::TextAlignment alignment = core::settings::TextAlignment::Center;
};

struct AnalogDialFrame {
  bool visible = false;
  Rect bounds;
  core::settings::AnalogFaceDesign design = core::settings::AnalogFaceDesign::Minimal;
  core::settings::AnalogNumberMode numbers = core::settings::AnalogNumberMode::None;
  bool persian_numerals = false;
  bool show_second_hand = false;
  std::uint32_t face_argb = 0;
  std::uint32_t ring_argb = 0;
  std::uint32_t tick_argb = 0;
  std::uint32_t hand_argb = 0;
  std::uint32_t accent_argb = 0;
  double hour_angle_deg = 0.0;
  double minute_angle_deg = 0.0;
  double second_angle_deg = 0.0;
};

struct WidgetFrame {
  int width = 1;
  int height = 1;
  float scale = 1.0f;
  Rect card_bounds;
  int corner_radius = 0;
  core::settings::BackgroundMode background_mode =
      core::settings::BackgroundMode::SemiTransparent;
  std::uint32_t background_argb = 0;
  bool show_border = false;
  std::uint32_t border_argb = 0;
  int border_thickness = 0;
  std::vector<WidgetLine> lines;
  AnalogDialFrame analog;
  int shadow_opacity = 55;
  int card_shadow = 0;
  int card_shadow_spread = 0;

  // Identifies the frame's content so an unchanged frame can be skipped.
  // Deliberately excludes position and window opacity.
  std::string signature() const;
};

}  // namespace desktop_clock::render
