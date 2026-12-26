#pragma once

#include <string>
#include <vector>

#include "desktop_clock/ui/geometry.hpp"

namespace desktop_clock::ui {

// Pure size arithmetic of the settings window
// (settings window, layout and control metrics).
// Design numbers are 96-DPI pixels; every function takes and returns physical
// pixels for the given DPI.
namespace metrics {

int px(int dip, int dpi);

// SettingsWindowMetrics (Phase 9 layout: navigation, content column and the
// persistent live-preview column).
inline constexpr int kNavWidth = 170;
inline constexpr int kNavPaddingLeft = 10;
inline constexpr int kNavPaddingTop = 14;
inline constexpr int kNavPaddingRight = 10;
inline constexpr int kNavPaddingBottom = 14;
inline constexpr int kNavButtonWidth = 150;
inline constexpr int kNavButtonHeight = 44;
inline constexpr int kNavButtonMinHeight = 28;
inline constexpr int kNavGap = 8;
inline constexpr int kPreviewWidth = 300;
inline constexpr int kPreviewPaddingX = 16;
inline constexpr int kPreviewPaddingY = 18;
inline constexpr int kPreviewButtonHeight = 36;
inline constexpr int kPreviewButtonGap = 8;
inline constexpr int kPreviewCardGap = 10;
inline constexpr int kMainPaddingX = 20;
inline constexpr int kMainPaddingTop = 18;
inline constexpr int kMainPaddingBottom = 18;
inline constexpr int kContentMaxWidth = 560;
inline constexpr int kMainMinWidth = 400;
inline constexpr int kDesiredWidth = 1040;
inline constexpr int kDesiredHeight = 640;
inline constexpr int kMinClientHeight = 480;
inline constexpr int kButtonHorizontalPadding = 28;
inline constexpr int kNavGroupCaptionHeight = 18;
inline constexpr int kNavGroupCaptionGap = 2;
inline constexpr int kNavGroupGap = 6;
inline constexpr int kNavSearchHeight = 30;
inline constexpr int kNavSearchGap = 8;

int button_width(int dpi, int measured_at_96, int minimum_dip);
int content_width_for(int dpi, int host_width);
int minimum_client_width(int dpi);
int required_client_height(int dpi, int tab_count);
Size fit_client_size(int dpi, Size requested, Size work_area, Size frame, int tab_count);
Size minimum_window_size(int dpi, Size work_area, Size frame, int tab_count);
int nav_button_height_for(int column_height, int dpi, int tab_count);
int nav_grouped_button_height_for(int column_height, int dpi, int tab_count, int group_count);

// SettingsLayoutMetrics.
inline constexpr int kRowGap = 12;
inline constexpr int kMinRowWidth = 240;
inline constexpr int kMinLabelWidth = 96;
inline constexpr int kMinControlWidth = 140;
inline constexpr int kLabelReserve = 120;
inline constexpr int kFallbackControlWidth = 180;
inline constexpr int kCheckHintInset = 22;
inline constexpr int kFooterPadding = 16;
inline constexpr int kFooterGap = 8;
inline constexpr int kFooterButtonHeight = 34;
inline constexpr int kSliderTrackWidth = 220;
inline constexpr int kSliderReadoutWidth = 68;
inline constexpr int kSliderTrackHeight = 30;
inline constexpr int kSliderReadoutHeight = 24;
inline constexpr int kSliderReadoutOffsetY = 4;
inline constexpr int kSliderGap = 6;
inline constexpr int kComboDropDownExtra = 24;

struct RowPlacement {
  int label_width = 0;
  int control_width = 0;
  int label_x = 0;
  int control_x = 0;
};

RowPlacement row(int dpi, int inner_width, int requested_control_width, bool rtl);

struct CheckHintPlacement {
  int x = 0;
  int width = 0;
};

CheckHintPlacement check_hint(int dpi, int width, bool rtl);

struct FooterPlacement {
  std::vector<int> button_x;
  int status_x = 0;
  int status_width = 0;
};

struct PreviewFooterPlacement {
  std::vector<int> button_x;
  int button_width = 0;
};

// button_widths are in the order they are added (Cancel, Apply, OK).
FooterPlacement footer(int dpi, int footer_width, const std::vector<int>& button_widths,
                       bool rtl);
// Buttons in the preview column: Cancel, Apply, OK with equal widths. In RTL
// Cancel sits on the left and OK on the right; LTR mirrors that.
PreviewFooterPlacement preview_footer(int dpi, int inner_width, int count, bool rtl);

struct SliderPlacement {
  int track_x = 0;
  int readout_x = 0;
  int track_width = 0;
  int readout_width = 0;
};

SliderPlacement slider(int dpi, bool rtl);

int drop_down_width(int combo_width, int widest_item_width, int extra);

// ControlMetrics.
inline constexpr int kIndicatorSize = 18;
inline constexpr int kIndicatorInset = 2;
inline constexpr int kIndicatorRadius = 4;
inline constexpr int kIndicatorBorderWidth = 2;
inline constexpr int kTickWidth = 2;
inline constexpr int kTextInset = 22;
inline constexpr int kRowHeight = 30;
inline constexpr int kFocusRingInset = 2;
inline constexpr int kFocusRingWidth = 2;
inline constexpr int kTogglePillWidth = 40;
inline constexpr int kTogglePillHeight = 22;
inline constexpr int kTogglePillInset = 2;
inline constexpr int kToggleKnobSize = 16;
inline constexpr int kToggleKnobInset = 3;
inline constexpr int kToggleTextGap = 6;
inline constexpr int kToggleTextInset = kTogglePillInset + kTogglePillWidth + kToggleTextGap;
inline constexpr int kRadioRowHeight = 32;
inline constexpr int kRadioGap = 6;
inline constexpr int kRadioDotSize = 8;
inline constexpr int kSwatchSize = 16;
inline constexpr int kSwatchInset = 6;
inline constexpr int kSwatchRadius = 3;
inline constexpr int kSwatchTextInset = 28;
inline constexpr int kButtonHeight = 34;
inline constexpr int kButtonRadius = 6;

Rect indicator(int width, int height, int dpi, bool rtl);
Rect caption_text(int width, int height, int dpi, bool rtl);
Rect toggle_text(int width, int height, int dpi, bool rtl);
Rect swatch_text(int width, int height, int dpi, bool rtl);
Rect toggle_pill(int width, int height, int dpi, bool rtl);
Rect toggle_knob(const Rect& pill, bool on, int dpi, bool rtl);
Rect radio_dot(const Rect& ring, int dpi);
int radio_group_height(int dpi, int count);
Rect radio_row(int index, int width, int dpi);
Rect swatch(int width, int height, int dpi, bool rtl);
Rect focus_ring(const Rect& indicator_bounds, int dpi);
Rect button_focus_ring(const Rect& button, int dpi);

struct Point {
  int x = 0;
  int y = 0;
};

// The three points of the check mark inside a checked box.
void check_tick(const Rect& box, int dpi, Point out_points[3]);

}  // namespace metrics

}  // namespace desktop_clock::ui
