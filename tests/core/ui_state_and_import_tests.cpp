#include "test_framework.hpp"

#include <algorithm>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "desktop_clock/core/settings/default_settings.hpp"
#include "desktop_clock/core/settings/ui_state_store.hpp"
#include "support/temp_dir.hpp"

namespace settings = desktop_clock::core::settings;
using desktop_clock::core::localization::Language;

namespace {

}  // namespace

TEST_CASE(ui_state_missing_file_loads_defaults) {
  test_support::TempDir temp;
  const settings::UiState state = settings::UiStateStore(temp.path()).load();
  CHECK(!state.ui_language.has_value());
  CHECK(!state.window_width.has_value());
  CHECK(!state.window_height.has_value());
  CHECK(!state.window_maximized);
}

TEST_CASE(ui_state_language_round_trips_through_the_file) {
  test_support::TempDir temp;
  settings::UiStateStore store(temp.path());
  settings::UiState state;
  state.ui_language = Language::Persian;
  CHECK(store.save(state));
  CHECK_CONTAINS(test_support::read_file(store.path()), "\"language\": \"fa\"");
  const settings::UiState loaded = store.load();
  CHECK_EQ(loaded.ui_language, std::optional<Language>(Language::Persian));

  state.ui_language = Language::English;
  CHECK(store.save(state));
  CHECK_CONTAINS(test_support::read_file(store.path()), "\"language\": \"en\"");
  CHECK_EQ(store.load().ui_language, std::optional<Language>(Language::English));
}

TEST_CASE(ui_state_stage_one_file_loads_in_english_and_keeps_its_size) {
  test_support::TempDir temp;
  test_support::write_file(temp.path() / settings::UiStateStore::kFileName,
                           "{\"version\": 1, \"windowWidth\": 900, \"windowHeight\": 640}");
  const settings::UiState state = settings::UiStateStore(temp.path()).load();
  CHECK(!state.ui_language.has_value());
  CHECK_EQ(state.window_width, std::optional<int>(900));
  CHECK_EQ(state.window_height, std::optional<int>(640));
}

TEST_CASE(ui_state_unknown_language_is_ignored_and_size_kept) {
  test_support::TempDir temp;
  test_support::write_file(
      temp.path() / settings::UiStateStore::kFileName,
      "{\"version\": 1, \"language\": \"xx\", \"windowWidth\": 900, \"windowHeight\": 640}");
  const settings::UiState state = settings::UiStateStore(temp.path()).load();
  CHECK(!state.ui_language.has_value());
  CHECK_EQ(state.window_width, std::optional<int>(900));
  CHECK_EQ(state.window_height, std::optional<int>(640));
}

TEST_CASE(ui_state_language_and_size_do_not_interfere) {
  {
    test_support::TempDir temp;
    test_support::write_file(
        temp.path() / settings::UiStateStore::kFileName,
        "{\"version\": 1, \"language\": \"fa\", \"windowWidth\": 50, \"windowHeight\": \"tall\"}");
    const settings::UiState state = settings::UiStateStore(temp.path()).load();
    CHECK_EQ(state.ui_language, std::optional<Language>(Language::Persian));
    CHECK(!state.window_width.has_value());
    CHECK(!state.window_height.has_value());
  }
  {
    test_support::TempDir temp;
    test_support::write_file(
        temp.path() / settings::UiStateStore::kFileName,
        "{\"version\": 1, \"language\": 7, \"windowWidth\": 900, \"windowHeight\": 640}");
    const settings::UiState state = settings::UiStateStore(temp.path()).load();
    CHECK(!state.ui_language.has_value());
    CHECK_EQ(state.window_width, std::optional<int>(900));
    CHECK_EQ(state.window_height, std::optional<int>(640));
  }
}

TEST_CASE(ui_state_accepts_enum_names) {
  test_support::TempDir temp;
  settings::UiStateStore store(temp.path());
  test_support::write_file(store.path(), "{\"language\": \"Persian\"}");
  CHECK_EQ(store.load().ui_language, std::optional<Language>(Language::Persian));
  test_support::write_file(store.path(), "{\"language\": \"english\"}");
  CHECK_EQ(store.load().ui_language, std::optional<Language>(Language::English));
}

TEST_CASE(ui_state_broken_file_loads_defaults) {
  test_support::TempDir temp;
  test_support::write_file(temp.path() / settings::UiStateStore::kFileName, "}{");
  const settings::UiState state = settings::UiStateStore(temp.path()).load();
  CHECK(!state.ui_language.has_value());
  CHECK(!state.window_width.has_value());
}

TEST_CASE(ui_state_saving_keeps_size_with_language_and_no_temp_file) {
  test_support::TempDir temp;
  settings::UiStateStore store(temp.path());
  settings::UiState state;
  state.ui_language = Language::Persian;
  state.window_width = 880;
  state.window_height = 610;
  CHECK(store.save(state));
  const settings::UiState loaded = store.load();
  CHECK_EQ(loaded.ui_language, std::optional<Language>(Language::Persian));
  CHECK_EQ(loaded.window_width, std::optional<int>(880));
  CHECK_EQ(loaded.window_height, std::optional<int>(610));
  CHECK(!test_support::file_exists(store.path().string() + ".tmp"));
  const std::string contents = test_support::read_file(store.path());
  CHECK_STARTS_WITH(contents, "{\n  \"version\": 1,");
  CHECK_CONTAINS(contents, "\"windowWidth\": 880");
  CHECK_CONTAINS(contents, "\"maximized\": false");
}

TEST_CASE(ui_state_maximized_round_trips) {
  test_support::TempDir temp;
  settings::UiStateStore store(temp.path());
  settings::UiState state;
  state.window_maximized = true;
  CHECK(store.save(state));
  CHECK_CONTAINS(test_support::read_file(store.path()), "\"maximized\": true");
  CHECK(store.load().window_maximized);

  state.window_maximized = false;
  CHECK(store.save(state));
  CHECK_CONTAINS(test_support::read_file(store.path()), "\"maximized\": false");
  CHECK(!store.load().window_maximized);
}

TEST_CASE(ui_state_missing_maximized_opens_normal_and_keeps_its_size) {
  test_support::TempDir temp;
  test_support::write_file(
      temp.path() / settings::UiStateStore::kFileName,
      "{\"version\": 1, \"language\": \"fa\", \"windowWidth\": 900, \"windowHeight\": 640}");
  const settings::UiState state = settings::UiStateStore(temp.path()).load();
  CHECK(!state.window_maximized);
  CHECK_EQ(state.ui_language, std::optional<Language>(Language::Persian));
  CHECK_EQ(state.window_width, std::optional<int>(900));
  CHECK_EQ(state.window_height, std::optional<int>(640));
}

TEST_CASE(ui_state_invalid_maximized_is_ignored_on_its_own) {
  for (const char* invalid : {"\"yes\"", "1", "null"}) {
    test_support::TempDir temp;
    test_support::write_file(
        temp.path() / settings::UiStateStore::kFileName,
        std::string("{\"version\": 1, \"maximized\": ") + invalid +
            ", \"language\": \"fa\", \"windowWidth\": 900, \"windowHeight\": 640}");
    const settings::UiState state = settings::UiStateStore(temp.path()).load();
    CHECK(!state.window_maximized);
    CHECK_EQ(state.ui_language, std::optional<Language>(Language::Persian));
    CHECK_EQ(state.window_width, std::optional<int>(900));
    CHECK_EQ(state.window_height, std::optional<int>(640));
  }
  {
    test_support::TempDir temp;
    test_support::write_file(temp.path() / settings::UiStateStore::kFileName,
                             "{\"version\": 1, \"maximized\": true, \"windowWidth\": \"wide\"}");
    const settings::UiState state = settings::UiStateStore(temp.path()).load();
    CHECK(state.window_maximized);
    CHECK(!state.window_width.has_value());
  }
}

TEST_CASE(ui_state_save_clamps_sizes) {
  test_support::TempDir temp;
  settings::UiStateStore store(temp.path());
  settings::UiState state;
  state.window_width = 50;
  state.window_height = 20000;
  CHECK(store.save(state));
  const settings::UiState loaded = store.load();
  CHECK_EQ(loaded.window_width, std::optional<int>(settings::UiStateStore::kMinSize));
  CHECK_EQ(loaded.window_height, std::optional<int>(settings::UiStateStore::kMaxSize));
}

TEST_CASE(ui_state_recent_colors_round_trip_and_are_validated) {
  test_support::TempDir temp;
  settings::UiStateStore store(temp.path());
  settings::UiState state;
  state.recent_colors = {"#80ff0000", "bogus", "#FF4C9AFF", "#80FF0000"};
  CHECK(store.save(state));
  CHECK_CONTAINS(test_support::read_file(store.path()), "\"recentColors\"");
  const settings::UiState loaded = store.load();
  CHECK_EQ(loaded.recent_colors.size(), static_cast<std::size_t>(2));
  CHECK_EQ(loaded.recent_colors[0], std::string("#80FF0000"));
  CHECK_EQ(loaded.recent_colors[1], std::string("#FF4C9AFF"));

  std::string json = "{\"version\": 1, \"recentColors\": [\"oops\"";
  for (int i = 0; i < 10; ++i) {
    json += ", \"#FF00000" + std::to_string(i) + "\"";
  }
  json += "]}";
  test_support::write_file(store.path(), json);
  const settings::UiState capped = store.load();
  CHECK_EQ(capped.recent_colors.size(), static_cast<std::size_t>(8));
  CHECK_EQ(capped.recent_colors[0], std::string("#FF000000"));
  CHECK_EQ(capped.recent_colors[7], std::string("#FF000007"));

  const settings::UiState fresh;
  CHECK(store.save(fresh));
  CHECK(test_support::read_file(store.path()).find("recentColors") == std::string::npos);
  CHECK(store.load().recent_colors.empty());
}


TEST_CASE(ui_state_theme_round_trips_and_defaults_to_dark) {
  test_support::TempDir temp;
  settings::UiStateStore store(temp.path());
  CHECK(store.load().theme == settings::SettingsTheme::Dark);

  settings::UiState state;
  state.theme = settings::SettingsTheme::Light;
  CHECK(store.save(state));
  CHECK_CONTAINS(test_support::read_file(store.path()), "\"theme\": \"light\"");
  CHECK(store.load().theme == settings::SettingsTheme::Light);

  state.theme = settings::SettingsTheme::System;
  CHECK(store.save(state));
  CHECK_CONTAINS(test_support::read_file(store.path()), "\"theme\": \"system\"");
  CHECK(store.load().theme == settings::SettingsTheme::System);

  test_support::write_file(store.path(), "{\"version\": 1, \"theme\": \"LIGHT\"}");
  CHECK(store.load().theme == settings::SettingsTheme::Light);
  test_support::write_file(store.path(), "{\"version\": 1, \"theme\": \"neon\"}");
  CHECK(store.load().theme == settings::SettingsTheme::Dark);
  test_support::write_file(store.path(), "{\"version\": 1, \"theme\": 2}");
  CHECK(store.load().theme == settings::SettingsTheme::Dark);

  state.theme = settings::SettingsTheme::Dark;
  state.ui_language = Language::English;
  CHECK(store.save(state));
  CHECK(test_support::read_file(store.path()).find("\"theme\"") == std::string::npos);
  CHECK(store.load().theme == settings::SettingsTheme::Dark);
  CHECK_EQ(store.load().ui_language, std::optional<Language>(Language::English));
}
