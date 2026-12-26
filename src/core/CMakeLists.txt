add_library(desktop_clock_core STATIC
  src/app_identity.cpp
  src/app_paths.cpp
  src/datetime.cpp
  src/calendar/jalali.cpp
  src/formatting/numeral_converter.cpp
  src/formatting/gregorian_names.cpp
  src/formatting/clock_text_formatter.cpp
  src/formatting/clock_samples.cpp
  src/formatting/enum_display.cpp
  src/localization/strings.cpp
  src/input/hotkey_text.cpp
  src/input/shortcut_capture.cpp
  src/logging/file_log.cpp
  src/settings/color_util.cpp
  src/settings/analog_settings.cpp
  src/settings/startup_command.cpp
  src/settings/appearance_preset.cpp
  src/settings/default_settings.cpp
  src/settings/monitor_identity.cpp
  src/settings/settings_session.cpp
  src/settings/settings_validator.cpp
  src/settings/settings_serializer.cpp
  src/settings/settings_store.cpp
  src/settings/ui_state_store.cpp
  src/window/topmost_backoff.cpp
  src/internal/json.cpp
)

target_include_directories(desktop_clock_core
  PUBLIC include
  PRIVATE src
)
