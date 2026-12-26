#include "test_framework.hpp"

#include <array>
#include <string>
#include <vector>

#include "desktop_clock/core/input/hotkey_text.hpp"
#include "desktop_clock/core/settings/appearance_preset.hpp"
#include "desktop_clock/core/settings/color_util.hpp"
#include "desktop_clock/core/settings/default_settings.hpp"
#include "desktop_clock/core/settings/settings.hpp"
#include "desktop_clock/core/settings/settings_validator.hpp"
#include "desktop_clock/core/settings/startup_command.hpp"

namespace settings = desktop_clock::core::settings;
namespace input = desktop_clock::core::input;

TEST_CASE(color_parsing_accepts_supported_forms) {
  struct Case {
    const char* text;
    std::uint32_t expected;
  };
  const std::array<Case, 7> cases = {{
      {"#FFFFFFFF", 0xFFFFFFFFu},
      {"#00000000", 0x00000000u},
      {"#80FF0000", 0x80FF0000u},
      {"FF00FF00", 0xFF00FF00u},
      {"#FFFFFF", 0xFFFFFFFFu},
      {"123456", 0xFF123456u},
      {"#۱۲۳۴۵۶", 0xFF123456u},
  }};
  for (const Case& item : cases) {
    const auto parsed = settings::try_parse_color(item.text);
    CHECK(parsed.has_value());
    CHECK_EQ(*parsed, item.expected);
  }
}

TEST_CASE(color_parsing_rejects_bad_values) {
  for (const char* text : {"", "#", "#12345", "#GGGGGG", "nonsense", "1234567", "123456789"}) {
    CHECK(!settings::try_parse_color(text).has_value());
    CHECK_EQ(settings::parse_color_or(text, 0xFF010203u), 0xFF010203u);
  }
}

TEST_CASE(color_round_trip_and_channels) {
  const std::uint32_t colour = settings::color_from_argb(0x7F, 0x12, 0x34, 0x56);
  CHECK_EQ(settings::color_to_hex(colour), std::string("#7F123456"));
  const auto parsed = settings::try_parse_color(settings::color_to_hex(colour));
  CHECK(parsed.has_value());
  CHECK_EQ(*parsed, colour);

  const std::uint32_t translucent =
      settings::color_with_alpha(settings::color_from_argb(0xFF, 0x10, 0x20, 0x30), 0x80);
  CHECK_EQ(settings::color_alpha(translucent), 0x80);
  CHECK_EQ(settings::color_red(translucent), 0x10);
  CHECK_EQ(settings::color_green(translucent), 0x20);
  CHECK_EQ(settings::color_blue(translucent), 0x30);
}

TEST_CASE(hotkey_text_formats_known_combinations) {
  struct Case {
    int modifiers;
    int key;
    const char* expected;
  };
  const std::array<Case, 7> cases = {{
      {0x03, 0x48, "Ctrl+Alt+H"},
      {0x06, 0x48, "Ctrl+Shift+H"},
      {0x02, 0x43, "Ctrl+C"},
      {0x0F, 0x7B, "Ctrl+Alt+Shift+Win+F12"},
      {0x09, 0x7B, "Alt+Win+F12"},
      {0x00, 0x70, "F1"},
      {0x00, 0x00, ""},
  }};
  for (const Case& item : cases) {
    CHECK_EQ(input::format_hotkey(item.modifiers, item.key), std::string(item.expected));
  }
}

TEST_CASE(hotkey_combinations_are_validated) {
  CHECK(!input::is_usable_combination(0, 0x41));
  CHECK(!input::is_usable_combination(0x02, 0));
  CHECK(!input::is_usable_combination(0x01, 0x41));
  CHECK(!input::is_usable_combination(0x02, 0x0D));
  CHECK(!input::is_usable_combination(0x02, 0x1B));
  CHECK(!input::is_usable_combination(0x02, 0x10));
  CHECK(!input::is_usable_combination(0x02, 0x5B));
  CHECK(input::is_usable_combination(0x06, 0x48));
  CHECK(input::is_usable_combination(0x04, 0x41));
  CHECK(input::is_usable_combination(0x0A, 0x31));
}

TEST_CASE(startup_command_builds_and_matches) {
  const std::string executable = "C:\\Apps\\DesktopClockNative.exe";
  const std::string expected = settings::build_startup_command(executable, "--startup");
  CHECK_EQ(expected, std::string("\"C:\\Apps\\DesktopClockNative.exe\" --startup"));
  CHECK(settings::startup_command_matches(expected, executable, "--startup"));
  CHECK(settings::startup_command_matches("  " + expected + "  ",
                                          "c:\\apps\\desktopclocknative.exe", "--startup"));
  CHECK(!settings::startup_command_matches("\"C:\\Old\\DesktopClockNative.exe\" --startup",
                                           executable, "--startup"));
  CHECK(!settings::startup_command_matches("\"C:\\Apps\\DesktopClockNative.exe\"", executable,
                                           "--startup"));
  CHECK(!settings::startup_command_matches("", executable, "--startup"));
  CHECK(!settings::startup_command_matches("   ", executable, "--startup"));
}

TEST_CASE(presets_apply_every_look_value) {
  settings::AppSettings app = settings::create_default_settings();
  for (const settings::AppearancePreset& preset : settings::create_built_in_presets()) {
    preset.apply_to(app);
    CHECK_EQ(app.appearance.background_mode, preset.background_mode);
    CHECK_EQ(app.appearance.background_color, preset.background_color);
    CHECK_EQ(app.appearance.corner_radius, preset.corner_radius);
    CHECK_EQ(app.clock.color, preset.clock_color);
    CHECK_EQ(app.clock.font_size, preset.clock_font_size);
    CHECK_EQ(app.dates.persian.color, preset.persian_date_color);
    CHECK_EQ(app.dates.gregorian.color, preset.gregorian_date_color);
    CHECK_EQ(app.appearance.shadow_opacity, preset.shadow_opacity);
    CHECK_EQ(app.appearance.card_shadow, preset.card_shadow);
    CHECK_EQ(app.clock.alignment, preset.clock_alignment);
    CHECK_EQ(app.dates.persian.font_weight, preset.font_weights.persian);
    CHECK_EQ(app.dates.gregorian.font_weight, preset.font_weights.gregorian);
    CHECK_EQ(app.active_preset, std::optional<std::string>(preset.name));
  }
}

TEST_CASE(preset_shadow_and_alignment_travel_with_the_preset) {
  settings::AppSettings app = settings::create_default_settings();
  app.clock.alignment = settings::TextAlignment::Left;
  app.appearance.card_shadow = 60;
  app.appearance.shadow_opacity = 15;
  const settings::AppearancePreset preset =
      settings::AppearancePreset::from_settings("Shadowed", app);
  settings::AppSettings restored = settings::create_default_settings();
  preset.apply_to(restored);
  CHECK_EQ(restored.clock.alignment, settings::TextAlignment::Left);
  CHECK_EQ(restored.appearance.card_shadow, 60);
  CHECK_EQ(restored.appearance.shadow_opacity, 15);
  CHECK_EQ(preset.clock_alignment, settings::TextAlignment::Left);
  CHECK_EQ(preset.card_shadow, 60);
  CHECK_EQ(preset.shadow_opacity, 15);
}

TEST_CASE(presets_keep_separate_persian_and_gregorian_date_fonts) {
  // Regression 4: presets keep separate Persian and Gregorian date fonts.
  settings::AppSettings app = settings::create_default_settings();
  app.dates.persian.font_family = "B Nazanin";
  app.dates.gregorian.font_family = "Consolas";
  const settings::AppearancePreset preset =
      settings::AppearancePreset::from_settings("Two date fonts", app);
  CHECK_EQ(preset.persian_font_family, std::optional<std::string>("B Nazanin"));
  CHECK_EQ(preset.gregorian_font_family, std::optional<std::string>("Consolas"));
  CHECK_EQ(preset.date_font_family, std::string("B Nazanin"));

  settings::AppSettings restored = settings::create_default_settings();
  restored.dates.persian.font_family = "Arial";
  restored.dates.gregorian.font_family = "Arial";
  preset.apply_to(restored);
  CHECK_EQ(restored.dates.persian.font_family, std::string("B Nazanin"));
  CHECK_EQ(restored.dates.gregorian.font_family, std::string("Consolas"));
}

TEST_CASE(old_preset_with_only_date_font_applies_to_both_dates) {
  settings::AppearancePreset preset;
  preset.name = "Old look";
  preset.date_font_family = "Tahoma";
  settings::AppSettings restored = settings::create_default_settings();
  restored.dates.persian.font_family = "Arial";
  restored.dates.gregorian.font_family = "Arial";
  preset.apply_to(restored);
  CHECK_EQ(restored.dates.persian.font_family, std::string("Tahoma"));
  CHECK_EQ(restored.dates.gregorian.font_family, std::string("Tahoma"));
}

TEST_CASE(minimal_preset_is_genuinely_transparent) {
  settings::AppSettings app = settings::create_default_settings();
  bool found = false;
  for (const settings::AppearancePreset& preset : settings::create_built_in_presets()) {
    if (preset.name == settings::kMinimalPresetName) {
      found = true;
      preset.apply_to(app);
    }
  }
  CHECK(found);
  CHECK_EQ(app.appearance.background_mode, settings::BackgroundMode::Transparent);
  CHECK(!app.appearance.show_border);
  CHECK_EQ(app.appearance.corner_radius, 0);
}

TEST_CASE(building_a_preset_from_settings_captures_the_look) {
  settings::AppSettings app = settings::create_default_settings();
  app.clock.color = "#FF00FF00";
  app.appearance.padding = 7;
  const settings::AppearancePreset preset =
      settings::AppearancePreset::from_settings("Mine", app);
  CHECK_EQ(preset.clock_color, std::string("#FF00FF00"));
  CHECK_EQ(preset.padding, 7);
  CHECK(!preset.is_built_in);
  CHECK_EQ(preset.font_weights.clock, app.clock.font_weight);
}

TEST_CASE(restoring_defaults_is_complete) {
  settings::AppSettings app = settings::create_default_settings();
  app.clock.show_seconds = false;
  app.appearance.padding = 3;
  app.window.click_through = true;
  settings::restore_defaults(app);
  CHECK(app.clock.show_seconds);
  CHECK(app.appearance.padding != 3);
  CHECK(!app.window.click_through);
}

TEST_CASE(enum_traits_parse_names_and_reject_unknown_values) {
  const auto alignment = desktop_clock::core::parse_enum<settings::TextAlignment>("left");
  CHECK(alignment.has_value());
  CHECK_EQ(*alignment, settings::TextAlignment::Left);
  CHECK(!desktop_clock::core::parse_enum<settings::TextAlignment>("Sideways").has_value());
  CHECK_EQ(desktop_clock::core::enum_to_string(settings::TextAlignment::Right),
           std::string("Right"));
  CHECK(desktop_clock::core::is_defined_enum(settings::StackOrder::GregorianFirst));
  CHECK(!desktop_clock::core::is_defined_enum(static_cast<settings::StackOrder>(99)));
}
