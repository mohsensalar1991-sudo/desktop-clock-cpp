#include <string>

#include "desktop_clock/core/formatting/clock_text_formatter.hpp"
#include "desktop_clock/core/formatting/numeral_converter.hpp"
#include "desktop_clock/core/settings/analog_settings.hpp"
#include "desktop_clock/core/settings/default_settings.hpp"
#include "support/temp_dir.hpp"
#include "test_framework.hpp"

namespace {

using desktop_clock::core::DateTime;
namespace settings = desktop_clock::core::settings;
namespace formatting = desktop_clock::core::formatting;

}  // namespace

TEST_CASE(analog_settings_store_defaults_and_missing_file) {
  test_support::TempDir dir;
  settings::AnalogSettingsStore store(dir.path());
  CHECK_EQ(store.path().filename().string(), std::string("analog.json"));
  const settings::AnalogClockSettings defaults = store.load();
  CHECK(defaults.display == settings::ClockDisplayMode::Digital);
  CHECK(defaults.face == settings::AnalogFaceDesign::Minimal);
  CHECK(defaults.numbers == settings::AnalogNumberMode::Four);
  CHECK_EQ(defaults.size_px, 220);
  CHECK_EQ(defaults.accent_color, std::string("#FF5B9BFF"));
  CHECK(defaults.show_second_hand);
  CHECK(!test_support::file_exists(store.path()));
}

TEST_CASE(analog_settings_store_round_trips_and_validates) {
  test_support::TempDir dir;
  settings::AnalogSettingsStore store(dir.path());
  settings::AnalogClockSettings settings;
  settings.display = settings::ClockDisplayMode::Analog;
  settings.face = settings::AnalogFaceDesign::Luxury;
  settings.numbers = settings::AnalogNumberMode::Twelve;
  settings.size_px = 320;
  settings.accent_color = "#FFE6D3A3";
  settings.show_second_hand = false;
  CHECK(store.save(settings));
  const settings::AnalogClockSettings loaded = store.load();
  CHECK(loaded.display == settings::ClockDisplayMode::Analog);
  CHECK(loaded.face == settings::AnalogFaceDesign::Luxury);
  CHECK(loaded.numbers == settings::AnalogNumberMode::Twelve);
  CHECK_EQ(loaded.size_px, 320);
  CHECK_EQ(loaded.accent_color, std::string("#FFE6D3A3"));
  CHECK(!loaded.show_second_hand);

  const std::string json = test_support::read_file(store.path());
  CHECK_CONTAINS(json, "\"display\": \"Analog\"");
  CHECK_CONTAINS(json, "\"face\": \"Luxury\"");
  CHECK_CONTAINS(json, "\"numbers\": \"Twelve\"");
  CHECK_CONTAINS(json, "\"sizePx\": 320");
  CHECK_CONTAINS(json, "\"accentColor\": \"#FFE6D3A3\"");
  CHECK_CONTAINS(json, "\"showSecondHand\": false");
}

TEST_CASE(analog_settings_store_tolerates_bad_fields_and_clamps) {
  test_support::TempDir dir;
  settings::AnalogSettingsStore store(dir.path());
  test_support::write_file(
      store.path(),
      R"json({"schemaVersion": 99, "display": "Sideways", "face": "Luxury", "numbers": 2, "sizePx": 999, "accentColor": "not-a-colour", "showSecondHand": "yes"})json");
  const settings::AnalogClockSettings loaded = store.load();
  CHECK(loaded.display == settings::ClockDisplayMode::Digital);
  CHECK(loaded.face == settings::AnalogFaceDesign::Luxury);
  CHECK(loaded.numbers == settings::AnalogNumberMode::Twelve);
  CHECK_EQ(loaded.size_px, settings::kMaxAnalogSize);
  CHECK_EQ(loaded.accent_color, std::string(settings::kDefaultAnalogAccent));
  CHECK(loaded.show_second_hand);

  test_support::write_file(store.path(), R"json({"sizePx": 10, "accentColor": "#80ff0000"})json");
  const settings::AnalogClockSettings tiny = store.load();
  CHECK_EQ(tiny.size_px, settings::kMinAnalogSize);
  CHECK_EQ(tiny.accent_color, std::string("#80FF0000"));

  test_support::write_file(store.path(), "not json at all");
  const settings::AnalogClockSettings broken = store.load();
  CHECK(broken == settings::AnalogClockSettings{});
}

TEST_CASE(analog_settings_store_leaves_settings_json_untouched) {
  test_support::TempDir dir;
  const std::string original = R"json({"schemaVersion": 2, "clock": {"fontSize": 66}})json";
  test_support::write_file(dir.path() / "settings.json", original);
  settings::AnalogSettingsStore store(dir.path());
  settings::AnalogClockSettings settings;
  settings.display = settings::ClockDisplayMode::Analog;
  CHECK(store.save(settings));
  CHECK_EQ(test_support::read_file(dir.path() / "settings.json"), original);
  CHECK_EQ(test_support::count_files_with_prefix(dir.path(), ""), static_cast<std::size_t>(2));
}

TEST_CASE(analog_hand_angles_are_discrete_and_clockwise) {
  settings::AnalogHandAngles angles = settings::analog_hand_angles(DateTime(2026, 3, 21, 12, 0, 0));
  CHECK_EQ(angles.hour_degrees, 0.0);
  CHECK_EQ(angles.minute_degrees, 0.0);
  CHECK_EQ(angles.second_degrees, 0.0);

  angles = settings::analog_hand_angles(DateTime(2026, 3, 21, 3, 30, 15));
  CHECK_EQ(angles.hour_degrees, 105.0);
  CHECK_EQ(angles.minute_degrees, 180.0);
  CHECK_EQ(angles.second_degrees, 90.0);

  angles = settings::analog_hand_angles(DateTime(2026, 3, 21, 15, 45, 59));
  CHECK_EQ(angles.hour_degrees, 112.5);
  CHECK_EQ(angles.minute_degrees, 270.0);
  CHECK_EQ(angles.second_degrees, 354.0);

  // Seconds do not move the hour or minute hand.
  const settings::AnalogHandAngles early =
      settings::analog_hand_angles(DateTime(2026, 3, 21, 15, 45, 1));
  CHECK_EQ(early.hour_degrees, angles.hour_degrees);
  CHECK_EQ(early.minute_degrees, angles.minute_degrees);
  CHECK(early.second_degrees != angles.second_degrees);
}

TEST_CASE(analog_numerals_follow_count_and_script) {
  CHECK(settings::analog_numeral_hours(settings::AnalogNumberMode::None).empty());
  const auto four = settings::analog_numeral_hours(settings::AnalogNumberMode::Four);
  CHECK_EQ(four.size(), static_cast<std::size_t>(4));
  CHECK_EQ(four[0], 12);
  CHECK_EQ(four[1], 3);
  CHECK_EQ(four[2], 6);
  CHECK_EQ(four[3], 9);
  const auto twelve = settings::analog_numeral_hours(settings::AnalogNumberMode::Twelve);
  CHECK_EQ(twelve.size(), static_cast<std::size_t>(12));
  CHECK_EQ(twelve[0], 1);
  CHECK_EQ(twelve[11], 12);

  CHECK_EQ(settings::analog_numeral_text(12, formatting::NumeralSystem::Latin),
           std::string("12"));
  CHECK_EQ(settings::analog_numeral_text(12, formatting::NumeralSystem::Persian),
           std::string("۱۲"));
  CHECK_EQ(settings::analog_numeral_text(3, formatting::NumeralSystem::Persian),
           std::string("۳"));
}

TEST_CASE(analog_face_palettes_follow_design_and_accent) {
  settings::AnalogClockSettings settings;
  settings.face = settings::AnalogFaceDesign::Minimal;
  settings.accent_color = "#FFC62828";
  settings::AnalogFacePalette palette = settings::analog_face_palette(settings);
  CHECK_EQ(palette.face_argb, 0xFF1C1F24u);
  CHECK_EQ(palette.hand_argb, 0xFFF2F4F8u);
  CHECK_EQ(palette.accent_argb, 0xFFC62828u);

  settings.face = settings::AnalogFaceDesign::Classic;
  settings.accent_color = "bad";
  palette = settings::analog_face_palette(settings);
  CHECK_EQ(palette.face_argb, 0xFFFFFFFFu);
  CHECK_EQ(palette.hand_argb, 0xFF15171Au);
  CHECK_EQ(palette.accent_argb, 0xFF5B9BFFu);

  settings.face = settings::AnalogFaceDesign::Luxury;
  palette = settings::analog_face_palette(settings);
  CHECK_EQ(palette.face_argb, 0xFF121A2Bu);
  CHECK_EQ(palette.hand_argb, 0xFFE6D3A3u);
  CHECK_EQ(palette.numeral_argb, 0xFFE6D3A3u);

  const auto& choices = settings::analog_accent_colors();
  CHECK(choices.size() >= static_cast<std::size_t>(5));
  CHECK_EQ(choices[0].hex, std::string("#FF5B9BFF"));
  CHECK_EQ(settings::normalize_analog_accent("#80ff0000"), std::string("#80FF0000"));
  CHECK_EQ(settings::normalize_analog_accent("nope"),
           std::string(settings::kDefaultAnalogAccent));
}

TEST_CASE(analog_next_update_delay_ticks_by_mode_and_second_hand) {
  settings::AppSettings app = settings::create_default_settings();
  settings::AnalogClockSettings analog;
  analog.display = settings::ClockDisplayMode::Analog;
  analog.show_second_hand = true;
  app.clock.show_clock = true;

  int delay = formatting::next_update_delay(DateTime(2026, 3, 21, 15, 4, 30, 250), app, analog);
  CHECK(delay >= 700 && delay <= 800);

  analog.show_second_hand = false;
  delay = formatting::next_update_delay(DateTime(2026, 3, 21, 15, 4, 30, 250), app, analog);
  CHECK(delay >= 29000 && delay <= 31000);

  analog.show_second_hand = true;
  app.clock.show_clock = false;
  delay = formatting::next_update_delay(DateTime(2026, 3, 21, 15, 4, 30, 250), app, analog);
  CHECK(delay >= 29000 && delay <= 31000);

  analog.display = settings::ClockDisplayMode::Digital;
  app.clock.show_clock = true;
  app.clock.show_seconds = true;
  delay = formatting::next_update_delay(DateTime(2026, 3, 21, 15, 4, 30, 250), app, analog);
  CHECK(delay >= 700 && delay <= 800);
}
