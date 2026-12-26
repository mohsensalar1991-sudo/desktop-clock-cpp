#include "test_framework.hpp"

#include <cctype>
#include <cmath>
#include <filesystem>
#include <limits>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "desktop_clock/core/settings/color_util.hpp"
#include "desktop_clock/core/settings/default_settings.hpp"
#include "desktop_clock/core/settings/settings_serializer.hpp"
#include "desktop_clock/core/settings/settings_store.hpp"
#include "desktop_clock/core/settings/settings_validator.hpp"
#include "support/temp_dir.hpp"

namespace settings = desktop_clock::core::settings;

namespace {

std::string lower_copy(std::string text) {
  for (char& c : text) {
    c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  }
  return text;
}

bool notes_contain(const std::vector<std::string>& notes, std::string_view needle) {
  for (const std::string& note : notes) {
    if (note.find(needle) != std::string::npos) {
      return true;
    }
  }
  return false;
}

settings::AppearancePreset* find_preset(settings::AppSettings& app, std::string_view name) {
  for (settings::AppearancePreset& preset : app.presets) {
    if (preset.name == name) {
      return &preset;
    }
  }
  return nullptr;
}

const settings::AppearancePreset* find_preset(const settings::AppSettings& app,
                                              std::string_view name) {
  for (const settings::AppearancePreset& preset : app.presets) {
    if (preset.name == name) {
      return &preset;
    }
  }
  return nullptr;
}

int count_tmp_files(const std::filesystem::path& directory) {
  int count = 0;
  std::error_code ec;
  for (const auto& entry : std::filesystem::directory_iterator(directory, ec)) {
    if (entry.is_regular_file() && entry.path().filename().string().ends_with(".tmp")) {
      ++count;
    }
  }
  return count;
}

}  // namespace

TEST_CASE(first_run_writes_defaults) {
  test_support::TempDir temp;
  settings::SettingsStore store(temp.path());
  const settings::SettingsLoadResult result = store.load();

  CHECK(test_support::file_exists(store.settings_path()));
  CHECK(!result.recovered_from_error);
  CHECK(result.settings.clock.show_clock);
  CHECK_EQ(result.settings.schema_version, settings::AppSettings::kCurrentSchemaVersion);
  bool has_classic = false;
  for (const auto& preset : result.settings.presets) {
    has_classic = has_classic || preset.name == settings::kClassicPresetName;
  }
  CHECK(has_classic);
}

TEST_CASE(settings_round_trip_every_value) {
  test_support::TempDir temp;
  settings::AppSettings app = settings::create_default_settings();
  app.clock.font_family = "Consolas";
  app.clock.font_size = 88;
  app.clock.numerals = desktop_clock::core::formatting::NumeralSystem::Persian;
  app.dates.order = settings::StackOrder::GregorianFirst;
  app.appearance.background_opacity = 42;
  app.appearance.show_border = true;
  app.window.hidden_for_processes.push_back("vlc");
  app.monitor.x = -1920;
  app.monitor.y = 120;
  app.monitor.target_device_name = "\\\\.\\DISPLAY2";
  app.hotkeys.toggle_click_through.enabled = true;
  app.hotkeys.toggle_click_through.modifiers = 6;
  app.hotkeys.toggle_click_through.virtual_key = 0x43;
  app.startup.run_at_windows_startup = true;

  settings::SettingsStore store(temp.path());
  CHECK(store.save(app));
  const settings::SettingsLoadResult result = store.load();
  const settings::AppSettings& reloaded = result.settings;

  CHECK_EQ(reloaded.clock.font_family, std::string("Consolas"));
  CHECK_EQ(reloaded.clock.font_size, 88.0);
  CHECK_EQ(reloaded.clock.numerals, desktop_clock::core::formatting::NumeralSystem::Persian);
  CHECK_EQ(reloaded.dates.order, settings::StackOrder::GregorianFirst);
  CHECK_EQ(reloaded.appearance.background_opacity, 42);
  CHECK(reloaded.appearance.show_border);
  CHECK_EQ(reloaded.window.hidden_for_processes.size(), static_cast<std::size_t>(1));
  CHECK_EQ(reloaded.window.hidden_for_processes[0], std::string("vlc"));
  CHECK(reloaded.monitor.x.has_value());
  CHECK_EQ(*reloaded.monitor.x, -1920);
  CHECK(reloaded.monitor.y.has_value());
  CHECK_EQ(*reloaded.monitor.y, 120);
  CHECK_EQ(reloaded.monitor.target_device_name,
           std::optional<std::string>("\\\\.\\DISPLAY2"));
  CHECK(reloaded.hotkeys.toggle_click_through.enabled);
  CHECK_EQ(reloaded.hotkeys.toggle_click_through.virtual_key, 0x43);
  CHECK(reloaded.startup.run_at_windows_startup);
}

TEST_CASE(enums_are_written_by_name_and_read_case_insensitively) {
  settings::AppSettings app = settings::create_default_settings();
  app.dates.persian.format = settings::PersianDateFormat::Numeric;
  const std::string json = settings::serialize_settings(app);
  CHECK_CONTAINS(json, "\"Numeric\"");

  std::string replaced = json;
  const std::string needle = "\"Numeric\"";
  const std::size_t pos = replaced.find(needle);
  CHECK(pos != std::string::npos);
  replaced.replace(pos, needle.size(), "\"daymonth\"");
  std::string error;
  const auto parsed = settings::try_deserialize_settings(replaced, &error);
  CHECK(parsed.has_value());
  CHECK_EQ(parsed->dates.persian.format, settings::PersianDateFormat::DayMonth);
}

TEST_CASE(broken_file_is_quarantined_and_defaults_are_used) {
  test_support::TempDir temp;
  settings::SettingsStore store(temp.path());
  test_support::write_file(store.settings_path(), "{ this is not json ");
  const settings::SettingsLoadResult result = store.load();

  CHECK(result.recovered_from_error);
  CHECK(!result.notes.empty());
  CHECK(test_support::file_exists(store.settings_path()));
  CHECK(test_support::count_files_with_prefix(temp.path(), "settings.invalid-") > 0);
}

TEST_CASE(partially_broken_file_keeps_good_values) {
  test_support::TempDir temp;
  settings::SettingsStore store(temp.path());
  test_support::write_file(store.settings_path(), R"json(
    {
      "schemaVersion": 1,
      "clock": { "fontSize": 120, "showSeconds": false },
      "appearance": { "cornerRadius": 5 }
    }
  )json");
  const settings::SettingsLoadResult result = store.load();

  CHECK(!result.recovered_from_error);
  CHECK_EQ(result.settings.clock.font_size, 120.0);
  CHECK(!result.settings.clock.show_seconds);
  CHECK_EQ(result.settings.appearance.corner_radius, 5);
  CHECK(result.settings.appearance.fixed_size);
  CHECK_EQ(result.settings.schema_version, 2);
}

TEST_CASE(unknown_enum_name_is_skipped_without_losing_other_settings) {
  test_support::TempDir temp;
  settings::SettingsStore store(temp.path());
  test_support::write_file(store.settings_path(), R"json(
    {
      "schemaVersion": 2,
      "clock": { "fontSize": 120, "alignment": "Sideways" },
      "appearance": { "cornerRadius": 7, "backgroundMode": "Glass" }
    }
  )json");
  const settings::SettingsLoadResult result = store.load();

  CHECK(!result.recovered_from_error);
  CHECK_EQ(result.settings.clock.font_size, 120.0);
  CHECK_EQ(result.settings.clock.alignment, settings::TextAlignment::Center);
  CHECK_EQ(result.settings.appearance.corner_radius, 7);
  CHECK_EQ(result.settings.appearance.background_mode, settings::BackgroundMode::SemiTransparent);
  CHECK(notes_contain(result.notes, "clock.alignment"));
  CHECK(notes_contain(result.notes, "appearance.backgroundMode"));
  CHECK_EQ(test_support::count_files_with_prefix(temp.path(), "settings.invalid-"), 0);
}

TEST_CASE(wrong_type_value_is_skipped_and_the_rest_is_kept) {
  test_support::TempDir temp;
  settings::SettingsStore store(temp.path());
  test_support::write_file(store.settings_path(), R"json(
    {
      "schemaVersion": 2,
      "clock": { "fontSize": "120", "fontFamily": "Consolas" },
      "appearance": { "cornerRadius": 9 },
      "window": { "autoHideEnabled": true, "hiddenForProcesses": ["vlc", 42, "mpv"] }
    }
  )json");
  const settings::SettingsLoadResult result = store.load();

  CHECK(!result.recovered_from_error);
  CHECK_EQ(result.settings.clock.font_size, 64.0);
  CHECK_EQ(result.settings.clock.font_family, std::string("Consolas"));
  CHECK_EQ(result.settings.appearance.corner_radius, 9);
  CHECK(result.settings.window.auto_hide_enabled);
  CHECK_EQ(result.settings.window.hidden_for_processes.size(), static_cast<std::size_t>(2));
  CHECK_EQ(result.settings.window.hidden_for_processes[0], std::string("vlc"));
  CHECK_EQ(result.settings.window.hidden_for_processes[1], std::string("mpv"));
  CHECK(notes_contain(result.notes, "clock.fontSize"));
  CHECK(notes_contain(result.notes, "window.hiddenForProcesses[1]"));
  CHECK_EQ(test_support::count_files_with_prefix(temp.path(), "settings.invalid-"), 0);
}

TEST_CASE(null_hotkey_in_partially_invalid_file_is_cleared) {
  test_support::TempDir temp;
  settings::SettingsStore store(temp.path());
  test_support::write_file(store.settings_path(), R"json(
    {
      "schemaVersion": 2,
      "clock": { "alignment": "Sideways", "fontSize": 77 },
      "appearance": { "cornerRadius": 11 },
      "hotkeys": {
        "showHide": null,
        "toggleClickThrough": { "enabled": true, "modifiers": 3, "virtualKey": 74 }
      }
    }
  )json");
  const settings::SettingsLoadResult result = store.load();

  CHECK(!result.recovered_from_error);
  CHECK_EQ(result.settings.clock.font_size, 77.0);
  CHECK_EQ(result.settings.appearance.corner_radius, 11);
  CHECK(!result.settings.hotkeys.show_hide.enabled);
  CHECK(result.settings.hotkeys.show_hide.is_empty());
  CHECK(!result.settings.hotkeys.show_hide.display.has_value());
  CHECK(notes_contain(result.notes, "hotkeys.showHide"));

  CHECK(result.settings.hotkeys.toggle_click_through.enabled);
  CHECK_EQ(result.settings.hotkeys.toggle_click_through.modifiers, 3);
  CHECK_EQ(result.settings.hotkeys.toggle_click_through.virtual_key, 74);
  CHECK(!result.settings.hotkeys.toggle_click_through.display.has_value());
  CHECK_EQ(test_support::count_files_with_prefix(temp.path(), "settings.invalid-"), 0);
}

TEST_CASE(null_number_is_skipped_without_losing_the_rest) {
  test_support::TempDir temp;
  settings::SettingsStore store(temp.path());
  test_support::write_file(store.settings_path(), R"json(
    {
      "schemaVersion": 2,
      "clock": { "fontWeight": null, "fontSize": 77 }
    }
  )json");
  const settings::SettingsLoadResult result = store.load();

  CHECK(!result.recovered_from_error);
  CHECK_EQ(result.settings.clock.font_weight, 700);
  CHECK_EQ(result.settings.clock.font_size, 77.0);
  CHECK(notes_contain(result.notes, "clock.fontWeight"));
  CHECK_EQ(test_support::count_files_with_prefix(temp.path(), "settings.invalid-"), 0);
}

TEST_CASE(invalid_numbers_are_repaired) {
  const std::vector<double> sizes = {-5.0, 0.0, 100000.0,
                                     std::numeric_limits<double>::quiet_NaN()};
  for (double value : sizes) {
    settings::AppSettings app = settings::create_default_settings();
    app.clock.font_size = value;
    const std::vector<std::string> notes = settings::normalize_settings(app);
    CHECK(app.clock.font_size >= settings::kMinFontSize);
    CHECK(app.clock.font_size <= settings::kMaxFontSize);
    CHECK(!notes.empty());
  }
  settings::AppSettings large = settings::create_default_settings();
  large.clock.font_size = 100000.0;
  const std::vector<std::string> large_notes = settings::normalize_settings(large);
  CHECK(notes_contain(large_notes, "Clock font size 100000 out of range; using 64."));
}

TEST_CASE(invalid_colors_are_repaired) {
  settings::AppSettings app = settings::create_default_settings();
  app.clock.color = "not a colour";
  app.dates.persian.color = "#12";
  app.appearance.background_color = "#GGGGGG";
  settings::normalize_settings(app);

  CHECK(settings::try_parse_color(app.clock.color).has_value());
  CHECK(settings::try_parse_color(app.dates.persian.color).has_value());
  CHECK(settings::try_parse_color(app.appearance.background_color).has_value());
  CHECK_EQ(app.clock.color, std::string("#FFFFFFFF"));
  CHECK_EQ(app.dates.persian.color, std::string("#FFE9E9E9"));
  CHECK_EQ(app.appearance.background_color, std::string("#FF16181D"));
}

TEST_CASE(opacity_is_clamped_to_the_usable_range) {
  settings::AppSettings app = settings::create_default_settings();
  app.appearance.window_opacity = 0;
  app.appearance.background_opacity = 500;
  settings::normalize_settings(app);
  CHECK(app.appearance.window_opacity >= settings::kMinWindowOpacity);
  CHECK(app.appearance.window_opacity <= settings::kMaxWindowOpacity);
  CHECK(app.appearance.background_opacity >= settings::kMinBackgroundOpacity);
  CHECK(app.appearance.background_opacity <= settings::kMaxBackgroundOpacity);
  CHECK_EQ(app.appearance.window_opacity, 20);
  CHECK_EQ(app.appearance.background_opacity, 100);
}

TEST_CASE(built_in_presets_always_exist_even_when_the_file_omits_them) {
  settings::AppSettings app = settings::create_default_settings();
  app.presets.clear();
  settings::normalize_settings(app);
  CHECK(find_preset(app, settings::kMinimalPresetName) != nullptr);
  CHECK(find_preset(app, settings::kClassicPresetName) != nullptr);
  CHECK(find_preset(app, settings::kCinemaPresetName) != nullptr);
}

TEST_CASE(specific_monitor_without_a_device_falls_back_to_automatic) {
  settings::AppSettings app = settings::create_default_settings();
  app.monitor.target = settings::MonitorTarget::Specific;
  app.monitor.target_device_name = "  ";
  settings::normalize_settings(app);
  CHECK_EQ(app.monitor.target, settings::MonitorTarget::Automatic);
}

TEST_CASE(save_is_atomic_and_leaves_no_temporary_file) {
  test_support::TempDir temp;
  settings::SettingsStore store(temp.path());
  settings::AppSettings app = settings::create_default_settings();
  CHECK(store.save(app));
  CHECK(store.save(app));
  CHECK_EQ(count_tmp_files(temp.path()), 0);
  CHECK_EQ(test_support::count_files_with_prefix(temp.path(), "settings.json"), 1);
}

TEST_CASE(failed_save_is_reported_as_false) {
  // Regression 5: a failed save must never be reported as saved.
  test_support::TempDir temp;
  const std::filesystem::path blocker = temp.path() / "blocker";
  CHECK(test_support::write_file(blocker, "not a directory"));
  settings::SettingsStore store(blocker / "child");
  settings::AppSettings app = settings::create_default_settings();
  CHECK(!store.save(app));

  const std::filesystem::path directory_case = temp.path() / "busy";
  std::error_code ec;
  std::filesystem::create_directories(directory_case / "settings.json" / "nested", ec);
  settings::SettingsStore busy_store(directory_case);
  CHECK(!busy_store.save(app));
}

TEST_CASE(export_and_import_round_trip) {
  test_support::TempDir temp;
  settings::SettingsStore store(temp.path());
  settings::AppSettings app = settings::create_default_settings();
  app.clock.font_size = 101;
  const std::filesystem::path export_path = temp.path() / "exported.json";
  CHECK(store.export_to(app, export_path));
  CHECK(test_support::file_exists(export_path));

  std::string error;
  std::vector<std::string> notes;
  const auto imported = store.import_from_file(export_path, &error, &notes);
  CHECK(error.empty());
  CHECK(imported.has_value());
  CHECK_EQ(imported->clock.font_size, 101.0);
}

TEST_CASE(exported_persian_text_stays_readable) {
  settings::AppSettings app = settings::create_default_settings();
  app.presets.push_back(settings::AppearancePreset::from_settings("دفتر", app));
  const std::string json = settings::serialize_settings(app);
  CHECK_CONTAINS(json, "دفتر");
  CHECK_NOT_CONTAINS(lower_copy(json), "\\u06");
}

TEST_CASE(import_rejects_garbage_and_non_object_roots) {
  test_support::TempDir temp;
  settings::SettingsStore store(temp.path());
  const std::filesystem::path garbage = temp.path() / "garbage.json";
  test_support::write_file(garbage, "][");
  std::string error;
  const auto imported = store.import_from_file(garbage, &error);
  CHECK(!imported.has_value());
  CHECK(!error.empty());

  for (const char* text : {"null", "[]", "\"text\"", "123", "true"}) {
    const std::filesystem::path file = temp.path() / "bad-root.json";
    test_support::write_file(file, text);
    std::string root_error;
    const auto root_import = store.import_from_file(file, &root_error);
    CHECK(!root_import.has_value());
    CHECK(!root_error.empty());
  }
}

TEST_CASE(non_object_root_is_quarantined_on_load) {
  for (const char* text : {"null", "[]", "\"text\"", "123", "true"}) {
    test_support::TempDir temp;
    settings::SettingsStore store(temp.path());
    test_support::write_file(store.settings_path(), text);
    const settings::SettingsLoadResult result = store.load();
    CHECK(result.recovered_from_error);
    CHECK_EQ(result.settings.schema_version, settings::AppSettings::kCurrentSchemaVersion);
    CHECK(test_support::file_exists(store.settings_path()));
    CHECK(test_support::count_files_with_prefix(temp.path(), "settings.invalid-") > 0);
  }
}

TEST_CASE(deserialize_rejects_a_null_root) {
  std::string error;
  const auto parsed = settings::try_deserialize_settings("null", &error);
  CHECK(!parsed.has_value());
  CHECK(!error.empty());
  CHECK_THROWS(settings::deserialize_settings("null"));
}

TEST_CASE(newer_schema_is_accepted_with_a_warning) {
  test_support::TempDir temp;
  settings::SettingsStore store(temp.path());
  test_support::write_file(store.settings_path(), R"json({ "schemaVersion": 99, "clock": { "fontSize": 50 } })json");
  const settings::SettingsLoadResult result = store.load();
  CHECK_EQ(result.settings.schema_version, settings::AppSettings::kCurrentSchemaVersion);
  CHECK_EQ(result.settings.clock.font_size, 50.0);
  CHECK(notes_contain(result.notes, "newer version"));
}

TEST_CASE(schema_one_upgrades_to_a_fixed_background) {
  test_support::TempDir temp;
  settings::SettingsStore store(temp.path());
  test_support::write_file(store.settings_path(), R"json(
    {
      "schemaVersion": 1,
      "appearance": { "backgroundOpacity": 80, "fixedSize": false }
    }
  )json");
  const settings::SettingsLoadResult result = store.load();
  CHECK(result.settings.appearance.fixed_size);
  CHECK_EQ(result.settings.schema_version, settings::AppSettings::kCurrentSchemaVersion);
  CHECK_EQ(result.settings.appearance.background_opacity, 80);
  CHECK(notes_contain(result.notes, "schema 2"));
}

TEST_CASE(schema_two_keeps_the_stored_fixed_size_choice) {
  test_support::TempDir temp;
  settings::SettingsStore store(temp.path());
  test_support::write_file(store.settings_path(), R"json(
    {
      "schemaVersion": 2,
      "appearance": { "fixedSize": false, "cardShadow": 40 },
      "clock": { "alignment": "Left" }
    }
  )json");
  const settings::SettingsLoadResult result = store.load();
  CHECK(!result.settings.appearance.fixed_size);
  CHECK_EQ(result.settings.appearance.card_shadow, 40);
  CHECK_EQ(result.settings.clock.alignment, settings::TextAlignment::Left);
  CHECK(!notes_contain(result.notes, "schema 2"));
}

TEST_CASE(fixed_size_is_on_by_default) {
  const settings::AppearanceSettings appearance;
  CHECK(appearance.fixed_size);
  CHECK(settings::create_default_settings().appearance.fixed_size);
  CHECK_EQ(settings::create_default_settings().schema_version,
           settings::AppSettings::kCurrentSchemaVersion);
}

TEST_CASE(card_shadow_and_alignment_are_validated) {
  settings::AppSettings app = settings::create_default_settings();
  app.appearance.card_shadow = 500;
  app.clock.alignment = static_cast<settings::TextAlignment>(42);
  std::vector<std::string> notes = settings::normalize_settings(app);
  CHECK(app.appearance.card_shadow >= 0 && app.appearance.card_shadow <= 100);
  CHECK_EQ(app.clock.alignment, settings::TextAlignment::Center);
  CHECK(!notes.empty());

  app.appearance.card_shadow = -5;
  notes = settings::normalize_settings(app);
  CHECK(!notes.empty());
  CHECK(app.appearance.card_shadow >= 0 && app.appearance.card_shadow <= 100);
}

TEST_CASE(built_in_and_custom_presets_are_normalized) {
  settings::AppSettings app = settings::create_default_settings();
  settings::AppearancePreset* classic = find_preset(app, settings::kClassicPresetName);
  CHECK(classic != nullptr);
  classic->clock_alignment = static_cast<settings::TextAlignment>(7);
  classic->clock_font_size = 100000;
  classic->background_color = "bad";

  settings::AppearancePreset office;
  office.name = "Office";
  office.is_built_in = true;
  office.clock_alignment = static_cast<settings::TextAlignment>(9);
  office.clock_font_size = 100000;
  app.presets.push_back(office);

  const std::vector<std::string> notes = settings::normalize_settings(app);

  classic = find_preset(app, settings::kClassicPresetName);
  CHECK(classic != nullptr);
  CHECK_EQ(classic->clock_alignment, settings::TextAlignment::Center);
  CHECK(classic->clock_font_size >= settings::kMinFontSize);
  CHECK(classic->clock_font_size <= settings::kMaxFontSize);
  CHECK(classic->background_color != "bad");
  CHECK(settings::try_parse_color(classic->background_color).has_value());

  settings::AppearancePreset* normalized_office = find_preset(app, "Office");
  CHECK(normalized_office != nullptr);
  CHECK(!normalized_office->is_built_in);
  CHECK_EQ(normalized_office->clock_alignment, settings::TextAlignment::Center);
  CHECK(normalized_office->clock_font_size >= settings::kMinFontSize);
  CHECK(normalized_office->clock_font_size <= settings::kMaxFontSize);
  CHECK(!notes.empty());
}

TEST_CASE(presets_keep_separate_date_fonts_through_save_and_reload) {
  test_support::TempDir temp;
  settings::AppSettings app = settings::create_default_settings();
  app.dates.persian.font_family = "B Nazanin";
  app.dates.gregorian.font_family = "Consolas";
  app.presets.push_back(settings::AppearancePreset::from_settings("Office", app));

  settings::SettingsStore store(temp.path());
  CHECK(store.save(app));
  const settings::AppSettings reloaded = store.load().settings;
  const settings::AppearancePreset* office = nullptr;
  for (const auto& preset : reloaded.presets) {
    if (preset.name == "Office") {
      office = &preset;
    }
  }
  CHECK(office != nullptr);
  CHECK_EQ(office->persian_font_family, std::optional<std::string>("B Nazanin"));
  CHECK_EQ(office->gregorian_font_family, std::optional<std::string>("Consolas"));

  settings::AppSettings applied = reloaded;
  office->apply_to(applied);
  CHECK_EQ(applied.dates.persian.font_family, std::string("B Nazanin"));
  CHECK_EQ(applied.dates.gregorian.font_family, std::string("Consolas"));
}

TEST_CASE(old_preset_with_only_date_font_family_still_loads) {
  test_support::TempDir temp;
  settings::SettingsStore store(temp.path());
  test_support::write_file(store.settings_path(), R"json(
    {
      "schemaVersion": 2,
      "presets": [
        { "name": "Old", "dateFontFamily": "Tahoma" }
      ]
    }
  )json");
  const settings::SettingsLoadResult result = store.load();
  CHECK(!result.recovered_from_error);
  const settings::AppearancePreset* old = nullptr;
  for (const auto& preset : result.settings.presets) {
    if (preset.name == "Old") {
      old = &preset;
    }
  }
  CHECK(old != nullptr);
  CHECK_EQ(old->persian_font_family, std::optional<std::string>("Tahoma"));
  CHECK_EQ(old->gregorian_font_family, std::optional<std::string>("Tahoma"));

  settings::AppSettings applied = result.settings;
  old->apply_to(applied);
  CHECK_EQ(applied.dates.persian.font_family, std::string("Tahoma"));
  CHECK_EQ(applied.dates.gregorian.font_family, std::string("Tahoma"));
}

TEST_CASE(unknown_numeric_enums_are_repaired) {
  settings::AppSettings app = settings::create_default_settings();
  app.dates.order = static_cast<settings::StackOrder>(99);
  app.appearance.background_mode = static_cast<settings::BackgroundMode>(99);
  app.monitor.target = static_cast<settings::MonitorTarget>(99);
  const std::vector<std::string> notes = settings::normalize_settings(app);
  CHECK_EQ(app.dates.order, settings::StackOrder::TimeFirst);
  CHECK_EQ(app.appearance.background_mode, settings::BackgroundMode::SemiTransparent);
  CHECK_EQ(app.monitor.target, settings::MonitorTarget::Automatic);
  CHECK(!notes.empty());
}

TEST_CASE(null_hotkeys_and_preset_entries_are_repaired) {
  test_support::TempDir temp;
  settings::SettingsStore store(temp.path());
  test_support::write_file(store.settings_path(), R"json(
    {
      "schemaVersion": 2,
      "hotkeys": { "showHide": null, "toggleClickThrough": null },
      "presets": [ null, { "name": "Custom" } ]
    }
  )json");
  const settings::SettingsLoadResult result = store.load();
  CHECK(!result.recovered_from_error);
  CHECK(result.settings.hotkeys.show_hide.is_empty());
  CHECK(result.settings.hotkeys.toggle_click_through.is_empty());
  CHECK(find_preset(result.settings, "Custom") != nullptr);
  CHECK(!result.notes.empty());
}

TEST_CASE(duplicate_hotkeys_are_reported) {
  settings::AppSettings app = settings::create_default_settings();
  app.hotkeys.toggle_click_through = settings::HotkeySettings{
      true, app.hotkeys.show_hide.modifiers, app.hotkeys.show_hide.virtual_key, std::nullopt};
  const std::vector<std::string> conflicts = settings::find_hotkey_conflicts(app);
  CHECK_EQ(conflicts.size(), static_cast<std::size_t>(1));
}

TEST_CASE(cloning_settings_is_deep) {
  settings::AppSettings app = settings::create_default_settings();
  settings::AppSettings clone = app;
  clone.clock.font_size = 12;
  clone.window.hidden_for_processes.push_back("mpv");
  CHECK(app.clock.font_size != 12);
  CHECK(app.window.hidden_for_processes.empty());
}

TEST_CASE(restore_defaults_keeps_presets_and_resets_values) {
  settings::AppSettings app = settings::create_default_settings();
  app.clock.font_size = 200;
  app.presets.push_back(settings::AppearancePreset::from_settings("Office", app));
  const std::string first_preset_name = app.presets[0].name;
  settings::restore_defaults(app);
  CHECK(app.clock.font_size != 200);
  CHECK(find_preset(app, first_preset_name) != nullptr);
  const settings::AppearancePreset* office = find_preset(app, "Office");
  CHECK(office != nullptr);
  CHECK(!office->is_built_in);
}

TEST_CASE(repair_notes_are_returned_for_the_host_to_log_once) {
  test_support::TempDir temp;
  settings::SettingsStore store(temp.path());
  test_support::write_file(store.settings_path(), R"json(
    {
      "schemaVersion": 2,
      "clock": { "fontSize": 77, "alignment": "Sideways" },
      "appearance": { "backgroundMode": "Glass" }
    }
  )json");
  const settings::SettingsLoadResult result = store.load();
  CHECK(!result.notes.empty());
  CHECK(notes_contain(result.notes, "clock.alignment"));
}

TEST_CASE(serializer_shape_matches_schema_version_two) {
  const std::string json = settings::serialize_settings(settings::create_default_settings());
  CHECK_STARTS_WITH(json, "{\n  \"schemaVersion\": 2,");
  CHECK_CONTAINS(json, "\"backgroundMode\": \"SemiTransparent\"");
  CHECK_CONTAINS(json, "\"presets\": [");
  CHECK_CONTAINS(json, "\"name\": \"Classic\"");
  CHECK_CONTAINS(json, "\"hideFromTaskSwitcher\": true");
  CHECK_CONTAINS(json, "\"isEmpty\": false");
  CHECK_CONTAINS(json, "\"isEmpty\": true");
  CHECK_NOT_CONTAINS(json, ": null");
  CHECK_NOT_CONTAINS(json, "\\u06");
}

TEST_CASE(default_settings_values_match_the_classic_preset) {
  const settings::AppSettings app = settings::create_default_settings();
  CHECK_EQ(app.clock.font_size, 66.0);
  CHECK_EQ(app.clock.font_weight, 700);
  CHECK_EQ(app.clock.color, std::string("#FFFFFFFF"));
  CHECK_EQ(app.dates.persian.font_size, 20.0);
  CHECK_EQ(app.dates.persian.font_weight, 600);
  CHECK_EQ(app.dates.persian.color, std::string("#FFE9E9E9"));
  CHECK_EQ(app.dates.gregorian.font_size, 18.0);
  CHECK_EQ(app.dates.gregorian.font_weight, 400);
  CHECK_EQ(app.dates.gregorian.color, std::string("#FFB8BCC6"));
  CHECK_EQ(app.appearance.background_color, std::string("#FF16181D"));
  CHECK_EQ(app.appearance.background_opacity, 72);
  CHECK_EQ(app.appearance.padding, 26);
  CHECK(app.appearance.show_border);
  CHECK_EQ(app.appearance.line_gap, 6.0);
  CHECK_EQ(app.appearance.shadow_opacity, 55);
  CHECK_EQ(app.dates.order, settings::StackOrder::TimeFirst);
  CHECK_EQ(app.hotkeys.show_hide.modifiers, 6);
  CHECK_EQ(app.hotkeys.show_hide.virtual_key, 0x48);
  CHECK(app.hotkeys.show_hide.enabled);
  CHECK_EQ(app.startup.startup_delay_seconds, 3);
  CHECK(app.startup.raise_over_fullscreen);
  CHECK_EQ(app.active_preset, std::optional<std::string>("Classic"));
}
