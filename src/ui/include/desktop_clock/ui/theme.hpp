#pragma once

#include <cstdint>
#include <string>

namespace desktop_clock::ui {

// The colours of the settings window, plus a high-contrast variant built from
// the Windows high-contrast system colours.
struct ThemePalette {
  std::uint32_t page = 0;
  std::uint32_t card = 0;
  std::uint32_t card_hover = 0;
  std::uint32_t text = 0;
  std::uint32_t muted = 0;
  std::uint32_t accent = 0;
  std::uint32_t divider = 0;
  std::uint32_t field = 0;
  std::uint32_t accent_fill = 0;
  std::uint32_t accent_fill_hover = 0;
  std::uint32_t accent_fill_pressed = 0;
  std::uint32_t on_accent = 0;
  std::uint32_t field_hover = 0;
  std::uint32_t field_pressed = 0;
  std::uint32_t control_border = 0;
  std::uint32_t control_border_hover = 0;
  std::uint32_t disabled_fill = 0;
  std::uint32_t disabled_text = 0;
  std::uint32_t disabled_border = 0;
  std::uint32_t focus_ring = 0;
  std::uint32_t focus_ring_on_primary = 0;
  std::uint32_t warning = 0;
  std::uint32_t scrim = 0;
  std::uint32_t nav_selected = 0;
  std::uint32_t preview_page = 0;
  std::uint32_t preview_backdrop = 0;
};

// The default dark theme of the settings window.
inline ThemePalette dark_palette() {
  ThemePalette p;
  p.page = 0xFF15171B;
  p.card = 0xFF1E2126;
  p.card_hover = 0xFF262A31;
  p.text = 0xFFEBECEF;
  p.muted = 0xFF9A9FAA;
  p.accent = 0xFF4C9AFF;
  p.divider = 0x33FFFFFF;
  p.field = 0xFF24282F;
  p.accent_fill = 0xFF2A6BE0;
  p.accent_fill_hover = 0xFF3070E6;
  p.accent_fill_pressed = 0xFF235DC9;
  p.on_accent = 0xFFFFFFFF;
  p.field_hover = 0xFF2D323B;
  p.field_pressed = 0xFF343A45;
  p.control_border = 0xFF6A7385;
  p.control_border_hover = 0xFF9AA3B5;
  p.disabled_fill = 0xFF2A2E35;
  p.disabled_text = 0xFF8A909C;
  p.disabled_border = 0xFF667080;
  p.focus_ring = 0xFF4C9AFF;
  p.focus_ring_on_primary = 0xFFFFFFFF;
  p.warning = 0xFFFFB46A;
  p.scrim = 0xA6000000;
  p.nav_selected = 0xFF2A3A57;
  p.preview_page = 0xFF101114;
  p.preview_backdrop = 0xFF33404F;
  return p;
}

// The native-only light Settings theme. Same accent fills and metrics as the
// dark palette on light surfaces; text pairs meet WCAG AA contrast and the
// accent text colour is darkened for AA on the light page and card.
inline ThemePalette light_palette() {
  ThemePalette p;
  p.page = 0xFFF2F3F5;
  p.card = 0xFFFFFFFF;
  p.card_hover = 0xFFF4F6F9;
  p.text = 0xFF1B1D21;
  p.muted = 0xFF5A6270;
  p.accent = 0xFF1F5FD1;
  p.divider = 0x1F000000;
  p.field = 0xFFF7F8FA;
  p.accent_fill = 0xFF2A6BE0;
  p.accent_fill_hover = 0xFF3070E6;
  p.accent_fill_pressed = 0xFF235DC9;
  p.on_accent = 0xFFFFFFFF;
  p.field_hover = 0xFFECF0F5;
  p.field_pressed = 0xFFE2E7EE;
  p.control_border = 0xFF707A89;
  p.control_border_hover = 0xFF4B5563;
  p.disabled_fill = 0xFFE7EAEF;
  p.disabled_text = 0xFF5E6673;
  p.disabled_border = 0xFFB3BAC4;
  p.focus_ring = 0xFF1F5FD1;
  p.focus_ring_on_primary = 0xFFFFFFFF;
  p.warning = 0xFF8A4A00;
  p.scrim = 0x66000000;
  p.nav_selected = 0xFFD9E6FF;
  p.preview_page = 0xFFECEFF3;
  p.preview_backdrop = 0xFFD3DBE5;
  return p;
}

struct HighContrastColors {
  std::uint32_t window = 0xFF000000;
  std::uint32_t window_text = 0xFFFFFFFF;
  std::uint32_t highlight = 0xFF0078D7;
  std::uint32_t highlight_text = 0xFFFFFFFF;
  std::uint32_t button_face = 0xFF202020;
  std::uint32_t button_text = 0xFFFFFFFF;
  std::uint32_t gray_text = 0xFFC0C0C0;
  std::uint32_t hot_light = 0xFF707070;
};

// Maps the Windows high-contrast system colours onto the palette. Every
// normal/background pair keeps the system contrast; disabled text uses the
// system gray-on-face pair, and the focus ring uses the highlight colour.
inline ThemePalette high_contrast_palette(const HighContrastColors& c) {
  ThemePalette p;
  p.page = c.window;
  p.card = c.window;
  p.card_hover = c.highlight;
  p.text = c.window_text;
  p.muted = c.button_text;
  p.accent = c.highlight;
  p.divider = c.window_text;
  p.field = c.button_face;
  p.accent_fill = c.highlight;
  p.accent_fill_hover = c.highlight;
  p.accent_fill_pressed = c.highlight;
  p.on_accent = c.highlight_text;
  p.field_hover = c.button_face;
  p.field_pressed = c.button_face;
  p.control_border = c.window_text;
  p.control_border_hover = c.window_text;
  p.disabled_fill = c.button_face;
  p.disabled_text = c.gray_text;
  p.disabled_border = c.gray_text;
  p.focus_ring = c.highlight;
  p.focus_ring_on_primary = c.highlight_text;
  p.warning = c.window_text;
  p.scrim = 0x00000000;
  p.nav_selected = c.highlight;
  p.preview_page = c.window;
  p.preview_backdrop = c.button_face;
  (void)c.hot_light;
  return p;
}

// A font of the settings window, in DIPs (1/96 inch) at 96 DPI. The renderer
// scales the size to the display DPI in physical pixels.
struct FontStyle {
  std::string family;
  double size_dip = 14.333333333333334;
  int weight = 400;
  bool italic = false;
};

inline FontStyle body_font() {
  return FontStyle{"Segoe UI", 10.75 * 96.0 / 72.0, 400, false};
}

inline FontStyle body_strong_font() {
  return FontStyle{"Segoe UI", 10.75 * 96.0 / 72.0, 700, false};
}

inline FontStyle small_font() {
  return FontStyle{"Segoe UI", 9.75 * 96.0 / 72.0, 400, false};
}

inline FontStyle heading_font() {
  return FontStyle{"Segoe UI", 16.0 * 96.0 / 72.0, 400, false};
}

inline FontStyle section_heading_font() {
  return FontStyle{"Segoe UI", 10.75 * 96.0 / 72.0, 700, false};
}

inline FontStyle glyph_font() {
  return FontStyle{"Segoe MDL2 Assets", 10.0 * 96.0 / 72.0, 400, false};
}

}  // namespace desktop_clock::ui
