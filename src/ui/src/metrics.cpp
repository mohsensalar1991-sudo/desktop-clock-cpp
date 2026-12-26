#include "desktop_clock/ui/metrics.hpp"

#include <algorithm>
#include <cmath>

namespace desktop_clock::ui::metrics {
namespace {

constexpr int kMinDpi = 48;
constexpr int kMaxDpi = 480;

// Round-half-to-even; std::nearbyint follows the current
// rounding mode, which is round-to-nearest-even by default.
int round_even(double value) {
  return static_cast<int>(std::nearbyint(value));
}

}  // namespace

int px(int dip, int dpi) {
  return round_even(static_cast<double>(dip) * static_cast<double>(dpi) / 96.0);
}

int button_width(int dpi, int measured_at_96, int minimum_dip) {
  const int scale_dpi = std::clamp(dpi, kMinDpi, kMaxDpi);
  const double scaled = static_cast<double>(std::max(0, measured_at_96)) *
                        static_cast<double>(scale_dpi) / 96.0;
  const int text = static_cast<int>(std::ceil(scaled));
  return std::max(px(minimum_dip, scale_dpi), text + px(kButtonHorizontalPadding, scale_dpi));
}

int content_width_for(int dpi, int host_width) {
  const int available = host_width - (px(kMainPaddingX, dpi) * 2);
  return std::clamp(available, 1, px(kContentMaxWidth, dpi));
}

int minimum_client_width(int dpi) {
  return px(kNavWidth + kMainMinWidth + kPreviewWidth, dpi);
}

int required_client_height(int dpi, int tab_count) {
  const int buttons = std::max(1, tab_count);
  const int nav_height = px(kNavPaddingTop + kNavPaddingBottom, dpi) +
                         (buttons * px(kNavButtonHeight, dpi)) +
                         ((buttons - 1) * px(kNavGap, dpi));
  return std::max(px(kMinClientHeight, dpi), nav_height);
}

Size fit_client_size(int dpi, Size requested, Size work_area, Size frame, int tab_count) {
  const int max_width = std::max(1, work_area.width - std::max(0, frame.width));
  const int max_height = std::max(1, work_area.height - std::max(0, frame.height));
  const int min_width = minimum_client_width(dpi);
  const int min_height = required_client_height(dpi, tab_count);

  const int width = std::clamp(std::max(1, requested.width), std::min(min_width, max_width),
                               max_width);
  const int height = std::clamp(std::max(1, requested.height), std::min(min_height, max_height),
                                max_height);
  return Size{width, height};
}

Size minimum_window_size(int dpi, Size work_area, Size frame, int tab_count) {
  const int width = minimum_client_width(dpi) + std::max(0, frame.width);
  const int height = required_client_height(dpi, tab_count) + std::max(0, frame.height);
  return Size{std::max(1, std::min(width, std::max(1, work_area.width))),
              std::max(1, std::min(height, std::max(1, work_area.height)))};
}

int nav_button_height_for(int column_height, int dpi, int tab_count) {
  const int buttons = std::max(1, tab_count);
  const int available = column_height - ((buttons - 1) * px(kNavGap, dpi));
  const int fitted = available / buttons;
  return std::clamp(fitted, px(kNavButtonMinHeight, dpi), px(kNavButtonHeight, dpi));
}

int nav_grouped_button_height_for(int column_height, int dpi, int page_count, int group_count) {
  const int buttons = std::max(1, page_count);
  const int groups = std::clamp(group_count, 1, buttons);
  const int caption_space =
      groups * (px(kNavGroupCaptionHeight, dpi) + px(kNavGroupCaptionGap, dpi)) +
      std::max(0, groups - 1) * px(kNavGroupGap, dpi);
  const int internal_gaps = std::max(0, buttons - groups);
  const int available =
      column_height - caption_space - (internal_gaps * px(kNavGap, dpi));
  const int fitted = available / buttons;
  return std::clamp(fitted, px(kNavButtonMinHeight, dpi), px(kNavButtonHeight, dpi));
}

RowPlacement row(int dpi, int inner_width, int requested_control_width, bool rtl) {
  const int inner = std::max(px(kMinRowWidth, dpi), inner_width);
  const int gap = px(kRowGap, dpi);
  const int control_width =
      requested_control_width > 0
          ? std::min(requested_control_width,
                     std::max(px(kMinControlWidth, dpi), inner - px(kLabelReserve, dpi)))
          : px(kFallbackControlWidth, dpi);
  const int label_width = std::max(px(kMinLabelWidth, dpi), inner - control_width - gap);

  RowPlacement placement;
  placement.label_width = label_width;
  placement.control_width = control_width;
  placement.label_x = rtl ? control_width + gap : 0;
  placement.control_x = rtl ? 0 : label_width + gap;
  return placement;
}

CheckHintPlacement check_hint(int dpi, int width, bool rtl) {
  const int inset = px(kCheckHintInset, dpi);
  CheckHintPlacement placement;
  placement.x = rtl ? 0 : inset;
  placement.width = std::max(0, width - inset);
  return placement;
}

FooterPlacement footer(int dpi, int footer_width, const std::vector<int>& button_widths,
                       bool rtl) {
  const int padding = px(kFooterPadding, dpi);
  const int gap = px(kFooterGap, dpi);
  const int count = static_cast<int>(button_widths.size());
  FooterPlacement placement;
  placement.button_x.assign(static_cast<std::size_t>(count), 0);

  if (rtl) {
    int left = padding;
    for (int index = count - 1; index >= 0; --index) {
      placement.button_x[static_cast<std::size_t>(index)] = left;
      left += button_widths[static_cast<std::size_t>(index)] + gap;
    }
    placement.status_x = left + gap;
    placement.status_width = std::max(0, footer_width - padding - placement.status_x);
  } else {
    int right = footer_width - padding;
    for (int index = count - 1; index >= 0; --index) {
      placement.button_x[static_cast<std::size_t>(index)] =
          right - button_widths[static_cast<std::size_t>(index)];
      right -= button_widths[static_cast<std::size_t>(index)] + gap;
    }
    placement.status_x = padding;
    placement.status_width = std::max(0, right - gap - padding);
  }
  return placement;
}

PreviewFooterPlacement preview_footer(int dpi, int inner_width, int count, bool rtl) {
  PreviewFooterPlacement placement;
  const int buttons = std::max(1, count);
  const int gap = px(kPreviewButtonGap, dpi);
  const int usable = std::max(1, inner_width - (gap * (buttons - 1)));
  placement.button_width = std::max(1, usable / buttons);
  placement.button_x.assign(static_cast<std::size_t>(buttons), 0);
  for (int index = 0; index < buttons; ++index) {
    const int slot = rtl ? index : (buttons - 1 - index);
    placement.button_x[static_cast<std::size_t>(index)] = slot * (placement.button_width + gap);
  }
  return placement;
}

SliderPlacement slider(int dpi, bool rtl) {
  const int track_width = px(kSliderTrackWidth, dpi);
  const int readout_width = px(kSliderReadoutWidth, dpi);
  const int gap = px(kSliderGap, dpi);

  SliderPlacement placement;
  placement.track_width = track_width;
  placement.readout_width = readout_width;
  if (rtl) {
    placement.track_x = readout_width + gap;
    placement.readout_x = 0;
  } else {
    placement.track_x = 0;
    placement.readout_x = track_width + gap;
  }
  return placement;
}

int drop_down_width(int combo_width, int widest_item_width, int extra) {
  return std::max(combo_width, widest_item_width + std::max(0, extra));
}

namespace {

Rect sized_indicator(int width, int height, int dpi, bool rtl) {
  const int size = px(kIndicatorSize, dpi);
  const int inset = px(kIndicatorInset, dpi);
  const int x = rtl ? std::max(0, width - inset - size) : inset;
  const int y = std::max(0, (height - size) / 2);
  return Rect{x, y, size, size};
}

Rect inset_caption(int width, int height, int dpi, bool rtl, int inset_dip) {
  const int inset = px(inset_dip, dpi);
  const int x = rtl ? 0 : inset;
  return Rect{x, 0, std::max(0, width - inset), std::max(1, height)};
}

}  // namespace

Rect indicator(int width, int height, int dpi, bool rtl) {
  return sized_indicator(width, height, dpi, rtl);
}

Rect caption_text(int width, int height, int dpi, bool rtl) {
  return inset_caption(width, height, dpi, rtl, kTextInset);
}

Rect toggle_text(int width, int height, int dpi, bool rtl) {
  return inset_caption(width, height, dpi, rtl, kToggleTextInset);
}

Rect swatch_text(int width, int height, int dpi, bool rtl) {
  return inset_caption(width, height, dpi, rtl, kSwatchTextInset);
}

Rect toggle_pill(int width, int height, int dpi, bool rtl) {
  const int pill_width = px(kTogglePillWidth, dpi);
  const int pill_height = px(kTogglePillHeight, dpi);
  const int inset = px(kTogglePillInset, dpi);
  const int x = rtl ? std::max(0, width - inset - pill_width) : inset;
  const int y = std::max(0, (height - pill_height) / 2);
  return Rect{x, y, pill_width, pill_height};
}

Rect toggle_knob(const Rect& pill, bool on, int dpi, bool rtl) {
  const int inset = px(kToggleKnobInset, dpi);
  const int knob = std::min(px(kToggleKnobSize, dpi),
                            std::max(1, std::min(pill.width, pill.height) - (inset * 2)));
  const bool on_right = on != rtl;
  const int x = on_right ? pill.right() - inset - knob : pill.x + inset;
  const int y = pill.y + std::max(0, (pill.height - knob) / 2);
  return Rect{std::max(0, x), std::max(0, y), knob, knob};
}

Rect radio_dot(const Rect& ring, int dpi) {
  const int dot = std::min(px(kRadioDotSize, dpi),
                           std::max(1, std::min(ring.width, ring.height) - 4));
  return Rect{ring.x + std::max(0, (ring.width - dot) / 2),
              ring.y + std::max(0, (ring.height - dot) / 2), dot, dot};
}

int radio_group_height(int dpi, int count) {
  return (std::max(1, count) * px(kRadioRowHeight, dpi)) +
         (std::max(0, count - 1) * px(kRadioGap, dpi));
}

Rect radio_row(int index, int width, int dpi) {
  return Rect{0, std::max(0, index) * (px(kRadioRowHeight, dpi) + px(kRadioGap, dpi)),
              std::max(1, width), px(kRadioRowHeight, dpi)};
}

Rect swatch(int width, int height, int dpi, bool rtl) {
  const int size = px(kSwatchSize, dpi);
  const int inset = px(kSwatchInset, dpi);
  const int x = rtl ? std::max(0, width - inset - size) : inset;
  const int y = std::max(0, (height - size) / 2);
  return Rect{x, y, size, size};
}

Rect focus_ring(const Rect& indicator_bounds, int dpi) {
  const int inset = px(kFocusRingInset, dpi);
  return Rect{indicator_bounds.x - inset, indicator_bounds.y - inset,
              indicator_bounds.width + inset * 2, indicator_bounds.height + inset * 2};
}

Rect button_focus_ring(const Rect& button, int dpi) {
  const int inset = px(kFocusRingInset, dpi);
  return Rect{button.x + inset, button.y + inset, button.width - inset * 2,
              button.height - inset * 2};
}

void check_tick(const Rect& box, int dpi, Point out_points[3]) {
  out_points[0] = Point{box.x + px(4, dpi), box.y + px(9, dpi)};
  out_points[1] = Point{box.x + px(7, dpi), box.y + px(12, dpi)};
  out_points[2] = Point{box.x + px(14, dpi), box.y + px(5, dpi)};
}

}  // namespace desktop_clock::ui::metrics
