#include <string>
#include <vector>

#include "desktop_clock/ui/metrics.hpp"
#include "test_framework.hpp"

namespace {

using namespace desktop_clock::ui;

}  // namespace

TEST_CASE(metrics_px_scales_with_round_half_even) {
  CHECK_EQ(metrics::px(10, 96), 10);
  CHECK_EQ(metrics::px(10, 144), 15);
  CHECK_EQ(metrics::px(10, 192), 20);
  CHECK_EQ(metrics::px(1, 144), 2);
  // Math.Round is round-half-to-even.
  CHECK_EQ(metrics::px(5, 48), 2);
  CHECK_EQ(metrics::px(7, 48), 4);
}

TEST_CASE(metrics_window_sizes_follow_the_phase9_layout) {
  CHECK_EQ(metrics::minimum_client_width(96), 870);
  CHECK_EQ(metrics::required_client_height(96, 5), 480);
  CHECK_EQ(metrics::content_width_for(96, 570), 530);
  CHECK_EQ(metrics::content_width_for(96, 400), 360);
  CHECK_EQ(metrics::content_width_for(96, 1000), 560);
  CHECK_EQ(metrics::content_width_for(96, 120), 80);
  CHECK_EQ(metrics::content_width_for(144, 900), 840);

  const Size fitted = metrics::fit_client_size(96, Size{1040, 640}, Size{1200, 800}, Size{16, 39}, 5);
  CHECK_EQ(fitted.width, 1040);
  CHECK_EQ(fitted.height, 640);

  const Size small_area =
      metrics::fit_client_size(96, Size{1040, 640}, Size{500, 300}, Size{16, 39}, 5);
  CHECK_EQ(small_area.width, 484);
  CHECK_EQ(small_area.height, 261);

  const Size minimum = metrics::minimum_window_size(96, Size{1000, 800}, Size{16, 39}, 5);
  CHECK_EQ(minimum.width, 886);
  CHECK_EQ(minimum.height, 519);
  const Size capped = metrics::minimum_window_size(96, Size{500, 300}, Size{16, 39}, 5);
  CHECK_EQ(capped.width, 500);
  CHECK_EQ(capped.height, 300);

  CHECK_EQ(metrics::nav_button_height_for(500, 96, 5), 44);
  CHECK_EQ(metrics::nav_button_height_for(100, 96, 5), 28);
}

TEST_CASE(metrics_phase9_navigation_fits_the_minimum_window) {
  // Minimum client height 480 at 96 DPI leaves 452 px for the navigation
  // column: five 44 px tabs and their gaps fit without shrinking.
  const int column = metrics::required_client_height(96, 5) - metrics::kNavPaddingTop -
                     metrics::kNavPaddingBottom;
  CHECK_EQ(column, 452);
  CHECK_EQ(metrics::nav_button_height_for(column, 96, 5), 44);
  const int buttons = 5 * metrics::kNavButtonHeight;
  const int gaps = 4 * metrics::kNavGap;
  CHECK(buttons + gaps <= column);
  // Navigation, main content and the live preview column add up to the
  // minimum width.
  CHECK_EQ(metrics::kNavWidth + metrics::kMainMinWidth + metrics::kPreviewWidth,
           metrics::minimum_client_width(96));
}

TEST_CASE(metrics_button_width_grows_with_the_caption) {
  CHECK_EQ(metrics::button_width(96, 40, 92), 92);
  CHECK_EQ(metrics::button_width(96, 100, 92), 128);
  CHECK_EQ(metrics::button_width(144, 100, 92), 192);
  CHECK_EQ(metrics::button_width(0, 100, 92), 64);
  CHECK_EQ(metrics::button_width(96, -5, 92), 92);
}

TEST_CASE(metrics_row_footer_and_slider_placement_mirror_in_rtl) {
  const metrics::RowPlacement ltr = metrics::row(96, 600, 320, false);
  CHECK_EQ(ltr.control_width, 320);
  CHECK_EQ(ltr.label_width, 268);
  CHECK_EQ(ltr.label_x, 0);
  CHECK_EQ(ltr.control_x, 280);

  const metrics::RowPlacement rtl = metrics::row(96, 600, 320, true);
  CHECK_EQ(rtl.control_width, 320);
  CHECK_EQ(rtl.label_width, 268);
  CHECK_EQ(rtl.control_x, 0);
  CHECK_EQ(rtl.label_x, 332);

  const metrics::RowPlacement fallback = metrics::row(96, 600, 0, false);
  CHECK_EQ(fallback.control_width, 180);
  CHECK_EQ(fallback.label_width, 408);

  const std::vector<int> widths = {92, 92, 92};
  const metrics::FooterPlacement footer_ltr = metrics::footer(96, 980, widths, false);
  CHECK_EQ(footer_ltr.button_x[0], 672);
  CHECK_EQ(footer_ltr.button_x[1], 772);
  CHECK_EQ(footer_ltr.button_x[2], 872);
  CHECK_EQ(footer_ltr.status_x, 16);
  CHECK_EQ(footer_ltr.status_width, 640);

  const metrics::FooterPlacement footer_rtl = metrics::footer(96, 980, widths, true);
  CHECK_EQ(footer_rtl.button_x[2], 16);
  CHECK_EQ(footer_rtl.button_x[1], 116);
  CHECK_EQ(footer_rtl.button_x[0], 216);
  CHECK_EQ(footer_rtl.status_x, 324);
  CHECK_EQ(footer_rtl.status_width, 640);

  const metrics::PreviewFooterPlacement preview_rtl = metrics::preview_footer(96, 268, 3, true);
  CHECK_EQ(preview_rtl.button_width, 84);
  CHECK_EQ(preview_rtl.button_x[0], 0);
  CHECK_EQ(preview_rtl.button_x[1], 92);
  CHECK_EQ(preview_rtl.button_x[2], 184);
  const metrics::PreviewFooterPlacement preview_ltr = metrics::preview_footer(96, 268, 3, false);
  CHECK_EQ(preview_ltr.button_width, 84);
  CHECK_EQ(preview_ltr.button_x[2], 0);
  CHECK_EQ(preview_ltr.button_x[1], 92);
  CHECK_EQ(preview_ltr.button_x[0], 184);

  const metrics::SliderPlacement slider_ltr = metrics::slider(96, false);
  CHECK_EQ(slider_ltr.track_x, 0);
  CHECK_EQ(slider_ltr.track_width, 220);
  CHECK_EQ(slider_ltr.readout_x, 226);
  CHECK_EQ(slider_ltr.readout_width, 68);
  const metrics::SliderPlacement slider_rtl = metrics::slider(96, true);
  CHECK_EQ(slider_rtl.track_x, 74);
  CHECK_EQ(slider_rtl.readout_x, 0);

  CHECK_EQ(metrics::drop_down_width(320, 450, 24), 474);
  CHECK_EQ(metrics::drop_down_width(320, 200, 24), 320);
}

TEST_CASE(metrics_control_geometry_matches_expected_numbers) {
  const Rect indicator = metrics::indicator(100, 30, 96, false);
  CHECK_EQ(indicator.x, 2);
  CHECK_EQ(indicator.y, 6);
  CHECK_EQ(indicator.width, 18);
  CHECK_EQ(indicator.height, 18);
  const Rect indicator_rtl = metrics::indicator(100, 30, 96, true);
  CHECK_EQ(indicator_rtl.x, 80);

  const Rect toggle = metrics::toggle_pill(200, 30, 96, false);
  CHECK_EQ(toggle.x, 2);
  CHECK_EQ(toggle.width, 40);
  CHECK_EQ(toggle.height, 22);
  const Rect knob_on = metrics::toggle_knob(toggle, true, 96, false);
  CHECK_EQ(knob_on.x, toggle.right() - 3 - 16);
  const Rect knob_on_rtl = metrics::toggle_knob(toggle, true, 96, true);
  CHECK_EQ(knob_on_rtl.x, toggle.x + 3);

  const Rect caption = metrics::caption_text(200, 30, 96, false);
  CHECK_EQ(caption.x, 22);
  CHECK_EQ(caption.width, 178);
  const Rect caption_rtl = metrics::caption_text(200, 30, 96, true);
  CHECK_EQ(caption_rtl.x, 0);
  CHECK_EQ(caption_rtl.width, 178);
  const Rect toggle_caption = metrics::toggle_text(200, 30, 96, false);
  CHECK_EQ(toggle_caption.x, 48);
  const Rect swatch_caption = metrics::swatch_text(150, 30, 96, false);
  CHECK_EQ(swatch_caption.x, 28);

  CHECK_EQ(metrics::radio_group_height(96, 3), 108);
  const Rect radio_row = metrics::radio_row(2, 200, 96);
  CHECK_EQ(radio_row.y, 76);
  CHECK_EQ(radio_row.height, 32);

  const Rect swatch = metrics::swatch(150, 30, 96, true);
  CHECK_EQ(swatch.x, 150 - 6 - 16);

  const Rect ring = metrics::focus_ring(Rect{0, 5, 18, 18}, 96);
  CHECK_EQ(ring.x, -2);
  CHECK_EQ(ring.y, 3);
  CHECK_EQ(ring.width, 22);
  const Rect button_ring = metrics::button_focus_ring(Rect{10, 10, 100, 34}, 96);
  CHECK_EQ(button_ring.x, 12);
  CHECK_EQ(button_ring.width, 96);

  metrics::Point tick[3];
  metrics::check_tick(Rect{10, 20, 18, 18}, 96, tick);
  CHECK_EQ(tick[0].x, 14);
  CHECK_EQ(tick[0].y, 29);
  CHECK_EQ(tick[1].x, 17);
  CHECK_EQ(tick[1].y, 32);
  CHECK_EQ(tick[2].x, 24);
  CHECK_EQ(tick[2].y, 25);
  CHECK_EQ(metrics::px(0, 96), 0);
  CHECK_EQ(metrics::px(0, 144), 0);
}
