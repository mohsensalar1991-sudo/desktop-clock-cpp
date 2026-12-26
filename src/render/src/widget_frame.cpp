#include "desktop_clock/render/widget_frame.hpp"

#include <cstdio>

namespace desktop_clock::render {
namespace {

std::string hex8(std::uint32_t value) {
  char buffer[16] = {};
  std::snprintf(buffer, sizeof(buffer), "%08X", value);
  return buffer;
}

}  // namespace

std::string WidgetFrame::signature() const {
  std::string result = std::to_string(width) + "x" + std::to_string(height) + "|" +
                       hex8(background_argb) + "|" + std::to_string(corner_radius) + "|" +
                       (show_border ? "True" : "False") + "|" +
                       std::to_string(border_thickness) + "|" + std::to_string(card_shadow) +
                       "|" + std::to_string(shadow_opacity) + "|";
  bool first = true;
  for (const WidgetLine& line : lines) {
    if (!first) {
      result.push_back('\x01');
    }
    first = false;
    result += line.text;
    result.push_back(':');
    result += hex8(line.color_argb);
    result.push_back(':');
    result += std::to_string(static_cast<int>(line.alignment));
    result.push_back(':');
    result += line.font_family;
    result.push_back(':');
    result += std::to_string(line.pixel_size);
    result.push_back(':');
    result += std::to_string(line.font_weight);
    result.push_back(':');
    result += (line.italic ? "1" : "0");
    result += (line.strikeout ? "1" : "0");
  }
  if (analog.visible) {
    result += "|A:";
    result += std::to_string(static_cast<int>(analog.design));
    result.push_back(':');
    result += std::to_string(static_cast<int>(analog.numbers));
    result.push_back(':');
    result += (analog.persian_numerals ? "1" : "0");
    result += (analog.show_second_hand ? "1" : "0");
    result.push_back(':');
    result += hex8(analog.face_argb);
    result.push_back(':');
    result += hex8(analog.ring_argb);
    result.push_back(':');
    result += hex8(analog.tick_argb);
    result.push_back(':');
    result += hex8(analog.hand_argb);
    result.push_back(':');
    result += hex8(analog.accent_argb);
    result.push_back(':');
    char angles[96] = {};
    if (analog.show_second_hand) {
      std::snprintf(angles, sizeof(angles), "%.4f:%.4f:%.4f", analog.hour_angle_deg,
                    analog.minute_angle_deg, analog.second_angle_deg);
    } else {
      std::snprintf(angles, sizeof(angles), "%.4f:%.4f", analog.hour_angle_deg,
                    analog.minute_angle_deg);
    }
    result += angles;
  }
  return result;
}

}  // namespace desktop_clock::render
