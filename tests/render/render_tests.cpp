#include "test_framework.hpp"

#include <windows.h>

#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "desktop_clock/core/calendar/jalali.hpp"
#include "desktop_clock/core/datetime.hpp"
#include "desktop_clock/core/formatting/clock_text_formatter.hpp"
#include "desktop_clock/core/settings/analog_settings.hpp"
#include "desktop_clock/core/settings/color_util.hpp"
#include "desktop_clock/core/settings/default_settings.hpp"
#include "desktop_clock/render/clock_renderer.hpp"
#include "desktop_clock/render/settings_renderer.hpp"
#include "desktop_clock/render/widget_frame.hpp"
#include "desktop_clock/ui/scene.hpp"
#include "support/temp_dir.hpp"

namespace render = desktop_clock::render;
namespace settings = desktop_clock::core::settings;
namespace formatting = desktop_clock::core::formatting;
using desktop_clock::core::DateTime;
using desktop_clock::core::parse_enum;

namespace {

const DateTime kMorning(2026, 12, 17, 7, 5, 1);
const DateTime kEvening(2026, 12, 17, 20, 47, 58);

const render::WidgetLine* find_line(const render::WidgetFrame& frame,
                                     std::string_view text) {
  for (const render::WidgetLine& line : frame.lines) {
    if (line.text == text) {
      return &line;
    }
  }
  return nullptr;
}

}  // namespace

TEST_CASE(renderer_initializes_direct2d_directwrite_and_wic) {
  render::ClockRenderer renderer;
  CHECK(renderer.ready());
  const std::vector<std::string> fonts = renderer.installed_families();
  CHECK(!fonts.empty());
  CHECK_EQ(renderer.resolve_family(""), std::string("Segoe UI"));
  const std::string missing = renderer.resolve_family("DesktopClock Missing Font XYZ");
  CHECK(!missing.empty());
  CHECK(missing != "DesktopClock Missing Font XYZ");
}

TEST_CASE(fixed_background_keeps_its_size_when_the_time_changes) {
  render::ClockRenderer renderer;
  settings::AppSettings app = settings::create_default_settings();
  app.appearance.fixed_size = true;
  const render::WidgetFrame morning = renderer.build(kMorning, app, 1.0f);
  const render::WidgetFrame evening = renderer.build(kEvening, app, 1.0f);
  CHECK_EQ(morning.width, evening.width);
  CHECK_EQ(morning.height, evening.height);
  CHECK(morning.width > 100);
  CHECK(morning.height > 50);
}

TEST_CASE(fixed_background_holds_for_every_day_of_the_week) {
  render::ClockRenderer renderer;
  settings::AppSettings app = settings::create_default_settings();
  app.appearance.fixed_size = true;
  const render::WidgetFrame reference = renderer.build(kMorning, app, 1.0f);
  for (int day = 0; day < 8; ++day) {
    const DateTime other(kMorning.year, kMorning.month, kMorning.day + day, kMorning.hour,
                         kMorning.minute, kMorning.second);
    const render::WidgetFrame frame = renderer.build(other, app, 1.0f);
    CHECK_EQ(frame.width, reference.width);
    CHECK_EQ(frame.height, reference.height);
  }
}

TEST_CASE(fixed_background_holds_with_persian_digits_and_twelve_hour_time) {
  render::ClockRenderer renderer;
  settings::AppSettings app = settings::create_default_settings();
  app.appearance.fixed_size = true;
  app.clock.numerals = formatting::NumeralSystem::Persian;
  app.clock.use_24_hour = false;
  app.clock.designator = settings::TimeDesignatorMode::Persian;
  app.dates.persian.numerals = formatting::NumeralSystem::Persian;
  app.dates.gregorian.numerals = formatting::NumeralSystem::Persian;
  const render::WidgetFrame morning = renderer.build(kMorning, app, 1.0f);
  const render::WidgetFrame evening = renderer.build(kEvening, app, 1.0f);
  CHECK_EQ(morning.width, evening.width);
  CHECK_EQ(morning.height, evening.height);
}

TEST_CASE(fixed_background_holds_at_every_dpi_scale) {
  render::ClockRenderer renderer;
  settings::AppSettings app = settings::create_default_settings();
  app.appearance.fixed_size = true;
  for (float scale : {1.0f, 1.25f, 1.5f, 2.0f}) {
    const render::WidgetFrame morning = renderer.build(kMorning, app, scale);
    const render::WidgetFrame evening = renderer.build(kEvening, app, scale);
    CHECK_EQ(morning.width, evening.width);
    CHECK_EQ(morning.height, evening.height);
    CHECK_EQ(morning.scale, scale);
  }
}

TEST_CASE(dynamic_background_follows_the_text_and_fixed_is_wider) {
  render::ClockRenderer renderer;
  settings::AppSettings dynamic_app = settings::create_default_settings();
  dynamic_app.clock.show_clock = false;
  dynamic_app.dates.gregorian.visible = false;
  dynamic_app.appearance.fixed_size = false;
  dynamic_app.dates.persian.format = settings::PersianDateFormat::DayMonth;

  settings::AppSettings longer = dynamic_app;
  longer.dates.persian.format = settings::PersianDateFormat::WeekdayDayMonthYear;

  const render::WidgetFrame short_frame = renderer.build(kMorning, dynamic_app, 1.0f);
  const render::WidgetFrame long_frame = renderer.build(kMorning, longer, 1.0f);
  CHECK(short_frame.width < long_frame.width);

  dynamic_app.appearance.fixed_size = true;
  longer.appearance.fixed_size = true;
  const render::WidgetFrame fixed_short = renderer.build(kMorning, dynamic_app, 1.0f);
  const render::WidgetFrame fixed_long = renderer.build(kMorning, longer, 1.0f);
  CHECK(fixed_short.width >= short_frame.width);
  CHECK(fixed_long.width >= long_frame.width);
  CHECK_EQ(renderer.build(kEvening, longer, 1.0f).width, fixed_long.width);
  CHECK_EQ(renderer.build(kEvening, longer, 1.0f).height, fixed_long.height);
}

TEST_CASE(card_shadow_and_flat_card_geometry) {
  render::ClockRenderer renderer;
  settings::AppSettings app = settings::create_default_settings();
  CHECK_EQ(app.appearance.card_shadow, 0);
  const render::WidgetFrame flat = renderer.build(kMorning, app, 1.0f);
  CHECK_EQ(flat.card_shadow, 0);
  CHECK_EQ(flat.card_shadow_spread, 0);
  CHECK_EQ(flat.card_bounds.x, 0);
  CHECK_EQ(flat.card_bounds.y, 0);
  CHECK_EQ(flat.card_bounds.width, flat.width);
  CHECK_EQ(flat.card_bounds.height, flat.height);

  app.appearance.card_shadow = 70;
  const render::WidgetFrame shadowed = renderer.build(kMorning, app, 1.0f);
  CHECK(shadowed.card_shadow_spread > 0);
  CHECK_EQ(shadowed.width, flat.width + (shadowed.card_shadow_spread * 2));
  CHECK_EQ(shadowed.height, flat.height + (shadowed.card_shadow_spread * 2));
  CHECK_EQ(shadowed.card_bounds.x, shadowed.card_shadow_spread);
  CHECK_EQ(shadowed.card_bounds.y, shadowed.card_shadow_spread);
  CHECK_EQ(shadowed.card_bounds.width, flat.width);
  CHECK_EQ(shadowed.card_bounds.height, flat.height);
  CHECK(shadowed.signature() != flat.signature());

  CHECK_EQ(flat.lines.size(), shadowed.lines.size());
  for (std::size_t i = 0; i < flat.lines.size(); ++i) {
    CHECK_EQ(shadowed.lines[i].bounds.x, flat.lines[i].bounds.x + shadowed.card_shadow_spread);
    CHECK_EQ(shadowed.lines[i].bounds.y, flat.lines[i].bounds.y + shadowed.card_shadow_spread);
    CHECK_EQ(shadowed.lines[i].bounds.width, flat.lines[i].bounds.width);
    CHECK_EQ(shadowed.lines[i].bounds.height, flat.lines[i].bounds.height);
  }

  app.appearance.card_shadow = 20;
  const render::WidgetFrame light = renderer.build(kMorning, app, 1.0f);
  app.appearance.card_shadow = 80;
  const render::WidgetFrame heavy = renderer.build(kMorning, app, 1.0f);
  CHECK_EQ(light.width, heavy.width);
  CHECK_EQ(light.height, heavy.height);
  CHECK(light.signature() != heavy.signature());
}

TEST_CASE(clock_alignment_reaches_the_clock_line_only) {
  render::ClockRenderer renderer;
  for (settings::TextAlignment alignment :
       {settings::TextAlignment::Left, settings::TextAlignment::Center,
        settings::TextAlignment::Right}) {
    settings::AppSettings app = settings::create_default_settings();
    app.clock.alignment = alignment;
    const render::WidgetFrame frame = renderer.build(kMorning, app, 1.0f);
    const std::string time_text = formatting::format_time(kMorning, app.clock);
    const render::WidgetLine* time_line = find_line(frame, time_text);
    CHECK(time_line != nullptr);
    CHECK_EQ(time_line->alignment, alignment);
    for (const render::WidgetLine& line : frame.lines) {
      if (line.text != time_text) {
        CHECK_EQ(line.alignment, settings::TextAlignment::Center);
      }
    }
  }
}

TEST_CASE(line_order_and_rtl_flags_follow_the_settings) {
  render::ClockRenderer renderer;
  settings::AppSettings app = settings::create_default_settings();
  const formatting::ClockLines lines = formatting::build_clock_lines(kMorning, app);

  app.dates.order = settings::StackOrder::TimeFirst;
  render::WidgetFrame frame = renderer.build(kMorning, app, 1.0f);
  CHECK_EQ(frame.lines.size(), static_cast<std::size_t>(3));
  CHECK_EQ(frame.lines[0].text, *lines.time);
  CHECK_EQ(frame.lines[1].text, *lines.persian_date);
  CHECK_EQ(frame.lines[2].text, *lines.gregorian_date);
  CHECK(!frame.lines[0].right_to_left);
  CHECK(frame.lines[1].right_to_left);
  CHECK(!frame.lines[2].right_to_left);

  app.dates.order = settings::StackOrder::PersianFirst;
  frame = renderer.build(kMorning, app, 1.0f);
  CHECK_EQ(frame.lines[0].text, *lines.persian_date);
  CHECK_EQ(frame.lines[1].text, *lines.time);
  CHECK_EQ(frame.lines[2].text, *lines.gregorian_date);
  CHECK(frame.lines[0].right_to_left);

  app.dates.order = settings::StackOrder::GregorianFirst;
  frame = renderer.build(kMorning, app, 1.0f);
  CHECK_EQ(frame.lines[0].text, *lines.gregorian_date);
  CHECK_EQ(frame.lines[1].text, *lines.time);
  CHECK_EQ(frame.lines[2].text, *lines.persian_date);
}

TEST_CASE(font_weight_mapping_and_italic_strikeout_reach_the_lines) {
  render::ClockRenderer renderer;
  settings::AppSettings app = settings::create_default_settings();
  const std::string time_text = formatting::format_time(kMorning, app.clock);

  for (const int weight : {100, 200, 300, 400, 500, 600, 700, 800, 900}) {
    app.clock.font_weight = weight;
    const render::WidgetLine line = *find_line(renderer.build(kMorning, app, 1.0f), time_text);
    CHECK_EQ(line.font_weight, weight);
  }
  app.clock.font_weight = 650;
  render::WidgetLine custom = *find_line(renderer.build(kMorning, app, 1.0f), time_text);
  CHECK_EQ(custom.font_weight, 650);

  app.clock.font_weight = 700;
  app.clock.italic = true;
  app.clock.strikeout = true;
  const render::WidgetLine line = *find_line(renderer.build(kMorning, app, 1.0f), time_text);
  CHECK(line.italic);
  CHECK(line.strikeout);
  const render::WidgetLine* persian = nullptr;
  for (const render::WidgetLine& item : renderer.build(kMorning, app, 1.0f).lines) {
    if (item.right_to_left) {
      persian = &item;
    }
  }
  CHECK(persian != nullptr);
  if (persian != nullptr) {
    CHECK(!persian->italic);
    CHECK(!persian->strikeout);
    // Classic keeps the Persian date at 600: DirectWrite renders Semi-bold
    // directly.
    CHECK_EQ(persian->font_weight, 600);
  }
}

TEST_CASE(text_shadow_opacity_reaches_the_frame_and_signature) {
  render::ClockRenderer renderer;
  settings::AppSettings app = settings::create_default_settings();
  app.appearance.shadow_opacity = 30;
  const render::WidgetFrame light = renderer.build(kMorning, app, 1.0f);
  app.appearance.shadow_opacity = 90;
  const render::WidgetFrame heavy = renderer.build(kMorning, app, 1.0f);
  CHECK_EQ(light.shadow_opacity, 30);
  CHECK_EQ(heavy.shadow_opacity, 90);
  CHECK(light.signature() != heavy.signature());
}

TEST_CASE(single_digit_hour_fits_the_fixed_card) {
  render::ClockRenderer renderer;
  for (bool use_24 : {true, false}) {
    settings::AppSettings dynamic_app = settings::create_default_settings();
    dynamic_app.appearance.fixed_size = false;
    dynamic_app.clock.use_24_hour = use_24;
    dynamic_app.clock.designator =
        use_24 ? settings::TimeDesignatorMode::None : settings::TimeDesignatorMode::Latin;
    settings::AppSettings fixed_app = dynamic_app;
    fixed_app.appearance.fixed_size = true;
    const render::WidgetFrame fixed_frame = renderer.build(kMorning, fixed_app, 1.0f);
    for (int hour : {1, 7, 9, 10, 11, 12, 19, 20, 23}) {
      const DateTime now(2026, 12, 17, hour, 59, 59);
      const render::WidgetFrame frame = renderer.build(now, dynamic_app, 1.0f);
      CHECK(frame.width <= fixed_frame.width);
      CHECK(frame.height <= fixed_frame.height);
    }
  }
}

TEST_CASE(max_width_clamps_the_frame) {
  render::ClockRenderer renderer;
  settings::AppSettings app = settings::create_default_settings();
  app.clock.font_size = 400;
  app.appearance.fixed_size = true;
  const render::WidgetFrame unclamped = renderer.build(kMorning, app, 1.0f);
  const render::WidgetFrame clamped = renderer.build(kMorning, app, 1.0f, 320);
  CHECK(unclamped.width > 320);
  CHECK(clamped.width <= 320);
  CHECK(clamped.width >= 1);
  CHECK(clamped.height >= 1);
  CHECK(clamped.card_bounds.width >= 1);
}

TEST_CASE(background_modes_alpha_and_border) {
  render::ClockRenderer renderer;
  settings::AppSettings app = settings::create_default_settings();
  app.appearance.background_mode = settings::BackgroundMode::Transparent;
  render::WidgetFrame frame = renderer.build(kMorning, app, 1.0f);
  CHECK_EQ(frame.background_argb >> 24, 0u);

  app.appearance.background_mode = settings::BackgroundMode::Solid;
  frame = renderer.build(kMorning, app, 1.0f);
  CHECK_EQ(frame.background_argb >> 24, 255u);

  app.appearance.background_mode = settings::BackgroundMode::SemiTransparent;
  app.appearance.background_opacity = 72;
  frame = renderer.build(kMorning, app, 1.0f);
  CHECK_EQ(frame.background_argb >> 24, 184u);
  CHECK_EQ(frame.background_argb & 0x00FFFFFFu, 0x0016181Du);

  app.appearance.show_border = true;
  app.appearance.border_thickness = 2;
  frame = renderer.build(kMorning, app, 1.0f);
  CHECK(frame.show_border);
  CHECK_EQ(frame.border_thickness, 2);
  CHECK_EQ(frame.border_argb, 0x33FFFFFFu);

  app.appearance.border_thickness = 0;
  frame = renderer.build(kMorning, app, 1.0f);
  CHECK(!frame.show_border);
}

TEST_CASE(paint_produces_transparent_corners_card_pixels_and_png) {
  render::ClockRenderer renderer;
  settings::AppSettings app = settings::create_default_settings();
  const render::WidgetFrame frame = renderer.build(kMorning, app, 1.0f);
  render::RenderSurface surface;
  CHECK(renderer.paint(frame, surface));
  CHECK_EQ(surface.width(), frame.width);
  CHECK_EQ(surface.height(), frame.height);
  CHECK_EQ(surface.pixels().size(),
           static_cast<std::size_t>(frame.width) * frame.height * 4);

  const auto alpha_at = [&](int x, int y) {
    return surface.pixels()[(static_cast<std::size_t>(y) * frame.width + x) * 4 + 3];
  };
  CHECK_EQ(alpha_at(0, 0), 0);
  CHECK_EQ(alpha_at(frame.width - 1, frame.height - 1), 0);
  CHECK(alpha_at(frame.width / 2, frame.height / 2) > 0);

  test_support::TempDir temp;
  const std::filesystem::path png = temp.path() / "frame.png";
  CHECK(surface.save_png(png));
  CHECK(test_support::file_exists(png));
  const std::string bytes = test_support::read_file(png);
  CHECK(bytes.size() > 8);
  CHECK_EQ(bytes.substr(0, 8), std::string("\x89PNG\r\n\x1a\n", 8));
}

TEST_CASE(analog_faces_build_numbers_colors_and_dates_at_every_scale) {
  render::ClockRenderer renderer;
  settings::AppSettings app = settings::create_default_settings();
  settings::AnalogClockSettings analog;
  analog.display = settings::ClockDisplayMode::Analog;
  analog.face = settings::AnalogFaceDesign::Minimal;
  analog.numbers = settings::AnalogNumberMode::Four;
  analog.size_px = 220;
  analog.show_second_hand = true;
  app.appearance.fixed_size = false;

  const formatting::ClockLines expected = formatting::build_clock_lines(kEvening, app);
  for (float scale : {1.0f, 1.25f, 1.5f, 2.0f}) {
    for (settings::AnalogFaceDesign face :
         {settings::AnalogFaceDesign::Minimal, settings::AnalogFaceDesign::Classic,
          settings::AnalogFaceDesign::Luxury}) {
      analog.face = face;
      const render::WidgetFrame frame = renderer.build(kEvening, app, analog, scale);
      CHECK(frame.analog.visible);
      CHECK_EQ(frame.scale, scale);
      const int expected_face = static_cast<int>(std::nearbyint(220.0 * scale));
      CHECK_EQ(frame.analog.bounds.width, expected_face);
      CHECK_EQ(frame.analog.bounds.height, expected_face);
      CHECK(frame.width >= frame.analog.bounds.width);
      CHECK(frame.height >= frame.analog.bounds.height);
      CHECK_EQ(frame.analog.design, face);
      CHECK_EQ(frame.analog.numbers, settings::AnalogNumberMode::Four);
      CHECK(frame.analog.show_second_hand);
      const settings::AnalogFacePalette palette = settings::analog_face_palette(analog);
      CHECK_EQ(frame.analog.face_argb, palette.face_argb);
      CHECK_EQ(frame.analog.hand_argb, palette.hand_argb);
      CHECK_EQ(frame.analog.accent_argb, palette.accent_argb);
      CHECK(find_line(frame, *expected.persian_date) != nullptr);
      CHECK(find_line(frame, *expected.gregorian_date) != nullptr);
      // Analog mode shows the face instead of the digital time line.
      CHECK(find_line(frame, *expected.time) == nullptr);
      int numerals = 0;
      for (const render::WidgetLine& line : frame.lines) {
        for (int hour : settings::analog_numeral_hours(analog.numbers)) {
          if (line.text == settings::analog_numeral_text(hour, app.clock.numerals)) {
            ++numerals;
          }
        }
      }
      CHECK_EQ(numerals, 4);
    }
  }
}

TEST_CASE(analog_numerals_follow_count_and_persian_or_latin_script) {
  render::ClockRenderer renderer;
  settings::AppSettings app = settings::create_default_settings();
  settings::AnalogClockSettings analog;
  analog.display = settings::ClockDisplayMode::Analog;
  analog.size_px = 240;
  auto count_numerals = [&](const render::WidgetFrame& frame, settings::AnalogNumberMode mode) {
    int found = 0;
    for (int hour : settings::analog_numeral_hours(mode)) {
      const std::string persian = settings::analog_numeral_text(
          hour, formatting::NumeralSystem::Persian);
      const std::string latin = settings::analog_numeral_text(hour, formatting::NumeralSystem::Latin);
      for (const render::WidgetLine& line : frame.lines) {
        if (line.text == persian || line.text == latin) {
          ++found;
        }
      }
    }
    return found;
  };
  for (settings::AnalogNumberMode mode :
       {settings::AnalogNumberMode::None, settings::AnalogNumberMode::Four,
        settings::AnalogNumberMode::Twelve}) {
    analog.numbers = mode;
    app.clock.numerals = formatting::NumeralSystem::Persian;
    const render::WidgetFrame persian = renderer.build(kMorning, app, analog, 1.0f);
    CHECK(persian.analog.persian_numerals);
    const std::size_t expected =
        mode == settings::AnalogNumberMode::None
            ? 0u
            : (mode == settings::AnalogNumberMode::Four ? 4u : 12u);
    CHECK_EQ(static_cast<std::size_t>(count_numerals(persian, mode)), expected);
    app.clock.numerals = formatting::NumeralSystem::Latin;
    const render::WidgetFrame latin = renderer.build(kMorning, app, analog, 1.0f);
    CHECK(!latin.analog.persian_numerals);
    if (mode != settings::AnalogNumberMode::None) {
      CHECK(find_line(latin, "12") != nullptr || find_line(latin, "1") != nullptr);
      CHECK(find_line(latin, "۱۲") == nullptr);
    }
  }
}

TEST_CASE(analog_face_can_be_hidden_leaving_dates_only) {
  render::ClockRenderer renderer;
  settings::AppSettings app = settings::create_default_settings();
  settings::AnalogClockSettings analog;
  analog.display = settings::ClockDisplayMode::Analog;
  app.clock.show_clock = false;
  const render::WidgetFrame frame = renderer.build(kMorning, app, analog, 1.0f);
  CHECK(!frame.analog.visible);
  const formatting::ClockLines expected = formatting::build_clock_lines(kMorning, app);
  CHECK(find_line(frame, *expected.persian_date) != nullptr);
  CHECK(find_line(frame, *expected.gregorian_date) != nullptr);
  CHECK(find_line(frame, formatting::format_time(kMorning, app.clock)) == nullptr);
}

TEST_CASE(analog_signature_includes_hand_positions_and_respects_second_hand) {
  render::ClockRenderer renderer;
  settings::AppSettings app = settings::create_default_settings();
  settings::AnalogClockSettings analog;
  analog.display = settings::ClockDisplayMode::Analog;
  analog.show_second_hand = true;
  const render::WidgetFrame first =
      renderer.build(DateTime(2026, 3, 21, 15, 4, 5), app, analog, 1.0f);
  const render::WidgetFrame same =
      renderer.build(DateTime(2026, 3, 21, 15, 4, 5), app, analog, 1.0f);
  const render::WidgetFrame next_second =
      renderer.build(DateTime(2026, 3, 21, 15, 4, 6), app, analog, 1.0f);
  CHECK_EQ(first.signature(), same.signature());
  CHECK(first.signature() != next_second.signature());
  CHECK_EQ(first.analog.second_angle_deg, 30.0);
  CHECK_EQ(next_second.analog.second_angle_deg, 36.0);

  analog.show_second_hand = false;
  const render::WidgetFrame no_second_a =
      renderer.build(DateTime(2026, 3, 21, 15, 4, 1), app, analog, 1.0f);
  const render::WidgetFrame no_second_b =
      renderer.build(DateTime(2026, 3, 21, 15, 4, 59), app, analog, 1.0f);
  const render::WidgetFrame next_minute =
      renderer.build(DateTime(2026, 3, 21, 15, 5, 0), app, analog, 1.0f);
  CHECK_EQ(no_second_a.signature(), no_second_b.signature());
  CHECK(no_second_a.signature() != next_minute.signature());

  analog.show_second_hand = true;
  analog.face = settings::AnalogFaceDesign::Luxury;
  const render::WidgetFrame luxury =
      renderer.build(DateTime(2026, 3, 21, 15, 4, 5), app, analog, 1.0f);
  CHECK(first.signature() != luxury.signature());
}

TEST_CASE(analog_paint_keeps_transparent_corners_and_scales_with_dpi) {
  render::ClockRenderer renderer;
  settings::AppSettings app = settings::create_default_settings();
  app.appearance.background_mode = settings::BackgroundMode::Transparent;
  app.appearance.show_border = false;
  settings::AnalogClockSettings analog;
  analog.display = settings::ClockDisplayMode::Analog;
  analog.size_px = 220;
  for (float scale : {1.0f, 1.25f, 1.5f, 2.0f}) {
    const render::WidgetFrame frame = renderer.build(kMorning, app, analog, scale);
    render::RenderSurface surface;
    CHECK(renderer.paint(frame, surface));
    CHECK_EQ(surface.width(), frame.width);
    CHECK_EQ(surface.height(), frame.height);
    const auto alpha_at = [&](int x, int y) {
      return surface.pixels()[(static_cast<std::size_t>(y) * frame.width + x) * 4 + 3];
    };
    CHECK_EQ(alpha_at(0, 0), 0);
    CHECK_EQ(alpha_at(frame.width - 1, frame.height - 1), 0);
    const int cx = frame.analog.bounds.x + frame.analog.bounds.width / 2;
    const int cy = frame.analog.bounds.y + frame.analog.bounds.height / 2;
    CHECK(alpha_at(cx, cy) > 0);
  }

  const render::WidgetFrame clamped = renderer.build(kMorning, app, analog, 1.0f, 160);
  CHECK(clamped.width <= 160);
  CHECK(clamped.analog.bounds.width <= clamped.width);
}

TEST_CASE(settings_renderer_draws_scene_images) {
  render::SettingsRenderer renderer;
  CHECK(renderer.ready());
  test_support::TempDir temp;
  auto image = std::make_shared<desktop_clock::ui::SceneImage>();
  image->width = 2;
  image->height = 2;
  image->pixels.assign(16, 0);
  for (std::size_t i = 0; i < image->pixels.size(); i += 4) {
    image->pixels[i + 0] = 0;
    image->pixels[i + 1] = 0;
    image->pixels[i + 2] = 255;
    image->pixels[i + 3] = 255;
  }
  desktop_clock::ui::Scene with_image;
  with_image.fill_rect(desktop_clock::ui::Rect{0, 0, 64, 64}, 0xFF202020u);
  with_image.image(desktop_clock::ui::Rect{8, 8, 48, 48}, image);
  desktop_clock::ui::Scene without_image;
  without_image.fill_rect(desktop_clock::ui::Rect{0, 0, 64, 64}, 0xFF202020u);
  const std::filesystem::path first = temp.path() / "with-image.png";
  const std::filesystem::path second = temp.path() / "without-image.png";
  CHECK(renderer.paint_to_png(with_image, 64, 64, 96, first));
  CHECK(renderer.paint_to_png(without_image, 64, 64, 96, second));
  const std::string first_bytes = test_support::read_file(first);
  const std::string second_bytes = test_support::read_file(second);
  CHECK(!first_bytes.empty());
  CHECK(!second_bytes.empty());
  CHECK(first_bytes != second_bytes);

  // A zero-sized or empty image command is ignored without failing the paint.
  desktop_clock::ui::Scene invalid;
  invalid.image(desktop_clock::ui::Rect{0, 0, 10, 10}, nullptr);
  auto empty = std::make_shared<desktop_clock::ui::SceneImage>();
  invalid.image(desktop_clock::ui::Rect{0, 0, 10, 10}, empty);
  empty->width = 2;
  empty->height = 2;
  invalid.image(desktop_clock::ui::Rect{0, 0, 10, 10}, empty);
  const std::filesystem::path third = temp.path() / "invalid.png";
  CHECK(renderer.paint_to_png(invalid, 16, 16, 96, third));
  CHECK(test_support::file_exists(third));
}
