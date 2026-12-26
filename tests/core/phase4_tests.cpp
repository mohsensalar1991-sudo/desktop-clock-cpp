#include "test_framework.hpp"

#include <string>
#include <vector>

#include "desktop_clock/core/app_identity.hpp"
#include "desktop_clock/core/app_paths.hpp"
#include "desktop_clock/core/input/shortcut_capture.hpp"
#include "desktop_clock/core/settings/default_settings.hpp"
#include "desktop_clock/core/settings/settings_session.hpp"
#include "desktop_clock/core/window/topmost_backoff.hpp"

namespace core = desktop_clock::core;
namespace input = desktop_clock::core::input;
namespace settings = desktop_clock::core::settings;
namespace window = desktop_clock::core::window;

TEST_CASE(topmost_backoff_covers_three_times_within_ten_seconds) {
  window::TopmostBackoff backoff;
  const std::intptr_t blocker = 1001;
  const window::IntRect place{100, 100, 200, 120};
  const std::int64_t start = 0;

  for (int cover = 1; cover <= window::TopmostBackoff::kCoversBeforeBackoff; ++cover) {
    const std::int64_t now = start + cover * 1000;
    CHECK(backoff.should_attempt(blocker, place, now));
    backoff.record_cover(blocker, place, now);
    CHECK_EQ(backoff.is_backed_off(), cover >= window::TopmostBackoff::kCoversBeforeBackoff);
  }
  CHECK(!backoff.should_attempt(blocker, place, start + 4000));
  CHECK(backoff.has_remembered_window());
  CHECK_EQ(backoff.remembered_window(), blocker);
}

TEST_CASE(topmost_backoff_ages_out_covers_older_than_ten_seconds) {
  window::TopmostBackoff backoff;
  const std::intptr_t blocker = 1002;
  const window::IntRect place{100, 100, 200, 120};
  backoff.record_cover(blocker, place, 0);
  backoff.record_cover(blocker, place, 6000);
  backoff.record_cover(blocker, place, 12000);
  CHECK(!backoff.is_backed_off());
  backoff.record_cover(blocker, place, 14000);
  CHECK(backoff.is_backed_off());
}

TEST_CASE(topmost_backoff_short_gaps_do_not_reset_the_count) {
  window::TopmostBackoff backoff;
  const std::intptr_t blocker = 1003;
  const window::IntRect place{100, 100, 200, 120};
  backoff.record_cover(blocker, place, 0);
  CHECK(backoff.should_attempt(blocker, place, 2000));
  backoff.record_cover(blocker, place, 2000);
  CHECK(backoff.should_attempt(blocker, place, 4000));
  backoff.record_cover(blocker, place, 4000);
  CHECK(backoff.is_backed_off());
}

TEST_CASE(topmost_backoff_moved_window_and_new_window_get_fresh_attempts) {
  window::TopmostBackoff backoff;
  const std::intptr_t blocker = 1004;
  const window::IntRect place{100, 100, 200, 120};
  const window::IntRect moved{140, 100, 200, 120};
  for (int cover = 0; cover < window::TopmostBackoff::kCoversBeforeBackoff; ++cover) {
    backoff.record_cover(blocker, place, cover * 1000);
  }
  CHECK(backoff.is_backed_off());
  CHECK(backoff.should_attempt(blocker, moved, 4000));
  CHECK(!backoff.is_backed_off());
  backoff.record_cover(blocker, moved, 4000);
  CHECK(!backoff.is_backed_off());

  const std::intptr_t other = 1006;
  CHECK(backoff.should_attempt(other, place, 5000));
  CHECK(!backoff.is_backed_off());
  backoff.reset();
  CHECK(!backoff.is_backed_off());
  CHECK(backoff.should_attempt(blocker, place, 20000));
}

TEST_CASE(topmost_backoff_ignores_zero_window) {
  window::TopmostBackoff backoff;
  const window::IntRect place{0, 0, 10, 10};
  CHECK(!backoff.should_attempt(0, place, 0));
  backoff.record_cover(0, place, 0);
  CHECK(!backoff.has_remembered_window());
  CHECK(!backoff.is_backed_off());
}

TEST_CASE(settings_session_window_actions_survive_apply_and_cancel) {
  // Regression 3 (core half): tray, hotkey and clock-menu window changes made
  // during live preview survive both Apply and Cancel.
  settings::AppSettings live = settings::create_default_settings();
  settings::SettingsSession session(live);

  settings::AppSettings preview = session.live();
  preview.clock.font_size = 99;
  session.set_preview(preview);
  CHECK(session.has_preview());

  session.set_click_through(true);
  session.set_position_locked(true);
  session.set_always_on_top(false);
  session.set_window_visible(false);
  CHECK(session.live().window.click_through);
  CHECK(session.displayed().window.click_through);
  CHECK(session.live().window.position_locked);
  CHECK(session.displayed().window.position_locked);
  CHECK(!session.live().window.always_on_top);
  CHECK(!session.displayed().window.always_on_top);
  CHECK(!session.live().window.visible);
  CHECK(!session.displayed().window.visible);

  const settings::AppSettings cancelled = session.cancel_preview();
  CHECK(!session.has_preview());
  CHECK_EQ(cancelled.clock.font_size, live.clock.font_size);
  CHECK(cancelled.window.click_through);
  CHECK(cancelled.window.position_locked);
  CHECK(!cancelled.window.always_on_top);
  CHECK(!cancelled.window.visible);

  settings::AppSettings preview2 = session.live();
  preview2.clock.font_size = 88;
  session.set_preview(preview2);
  session.toggle_click_through();
  CHECK(!session.live().window.click_through);
  CHECK(!session.displayed().window.click_through);
  const settings::AppSettings applied = session.apply_preview();
  CHECK(!session.has_preview());
  CHECK_EQ(applied.clock.font_size, 88.0);
  CHECK(!applied.window.click_through);
  CHECK(applied.window.position_locked);
}

TEST_CASE(widget_action_during_displays_preview_only_merges_what_changed) {
  // Regression: a tray/hotkey/clock-menu toggle during an unapplied Displays
  // preview must not copy the previewed monitor section into live settings.
  settings::AppSettings live = settings::create_default_settings();
  settings::AppSettings preview = live;
  preview.monitor.target = settings::MonitorTarget::Specific;
  preview.monitor.target_device_name = "\\\\.\\DISPLAY2";
  preview.monitor.target_friendly_name = "LG UltraGear";
  preview.monitor.default_margin_right = 120;
  preview.monitor.default_margin_top = 80;
  preview.monitor.keep_on_screen = false;

  // The widget is displaying the preview; the user toggles Lock from the
  // clock menu, which mutates only that window flag.
  const settings::AppSettings displayed = preview;
  settings::AppSettings updated = displayed;
  updated.window.position_locked = true;
  settings::AppSettings pending = preview;
  const settings::WidgetChange change =
      settings::merge_widget_change(live, &pending, displayed, updated);
  CHECK_EQ(change.window_fields,
           static_cast<unsigned>(settings::kWindowFieldPositionLocked));
  CHECK(!change.position_changed);
  CHECK(live.window.position_locked);
  CHECK(live.monitor.target == settings::MonitorTarget::Automatic);
  CHECK(!live.monitor.target_device_name.has_value());
  CHECK_EQ(live.monitor.default_margin_right, 48);
  CHECK_EQ(live.monitor.default_margin_top, 48);
  CHECK(live.monitor.keep_on_screen);
  CHECK(pending.window.position_locked);
  CHECK(pending.monitor.target == settings::MonitorTarget::Specific);
  CHECK_EQ(pending.monitor.default_margin_right, 120);
  CHECK(!pending.monitor.keep_on_screen);

  // A real drag only carries x/y and the target device/names, not the
  // previewed target mode, margins or keep-on-screen flag.
  settings::AppSettings live2 = settings::create_default_settings();
  settings::AppSettings preview2 = live2;
  preview2.monitor.target = settings::MonitorTarget::Primary;
  preview2.monitor.default_margin_right = 200;
  preview2.monitor.keep_on_screen = false;
  const settings::AppSettings displayed2 = preview2;
  settings::AppSettings dragged = displayed2;
  dragged.monitor.x = 320;
  dragged.monitor.y = 180;
  dragged.monitor.target_device_name = "\\\\.\\DISPLAY2";
  dragged.monitor.target_friendly_name = "LG UltraGear";
  const settings::WidgetChange drag =
      settings::merge_widget_change(live2, nullptr, displayed2, dragged);
  CHECK_EQ(drag.window_fields, 0u);
  CHECK(drag.position_changed);
  CHECK_EQ(live2.monitor.x, std::optional<int>(320));
  CHECK_EQ(live2.monitor.y, std::optional<int>(180));
  CHECK_EQ(live2.monitor.target_device_name, std::optional<std::string>("\\\\.\\DISPLAY2"));
  CHECK_EQ(live2.monitor.target_friendly_name, std::optional<std::string>("LG UltraGear"));
  CHECK(live2.monitor.target == settings::MonitorTarget::Automatic);
  CHECK_EQ(live2.monitor.default_margin_right, 48);
  CHECK(live2.monitor.keep_on_screen);

  // Nothing changed -> nothing copied.
  const settings::WidgetChange none =
      settings::merge_widget_change(live2, nullptr, dragged, dragged);
  CHECK_EQ(none.window_fields, 0u);
  CHECK(!none.position_changed);
  CHECK_EQ(live2.monitor.x, std::optional<int>(320));
}

TEST_CASE(shortcut_capture_escape_clears_without_closing_and_tab_leaves) {
  // Regression 6: Escape clears without closing Settings; Tab and Shift+Tab
  // leave the shortcut box.
  settings::HotkeySettings initial;
  initial.enabled = true;
  initial.modifiers = 6;
  initial.virtual_key = 0x48;
  initial.display = "Ctrl+Alt+H";
  input::ShortcutCapture capture(initial);
  CHECK_EQ(capture.display_text(), std::string("Ctrl+Alt+H"));

  CHECK_EQ(capture.on_tab(false), input::ShortcutKeyOutcome::LeaveForward);
  CHECK_EQ(capture.value().virtual_key, 0x48);
  CHECK_EQ(capture.on_tab(true), input::ShortcutKeyOutcome::LeaveBackward);
  CHECK_EQ(capture.value().virtual_key, 0x48);

  CHECK_EQ(capture.on_hotkey(0x06, 0x43), input::ShortcutKeyOutcome::Updated);
  CHECK_EQ(capture.value().modifiers, 0x06);
  CHECK_EQ(capture.value().virtual_key, 0x43);
  CHECK_EQ(capture.display_text(), std::string("Ctrl+Shift+C"));

  const settings::HotkeySettings before = capture.value();
  CHECK_EQ(capture.on_hotkey(0, 0x41), input::ShortcutKeyOutcome::Rejected);
  CHECK_EQ(capture.value().virtual_key, before.virtual_key);
  CHECK_EQ(capture.on_hotkey(0x02, 0x0D), input::ShortcutKeyOutcome::Rejected);

  CHECK_EQ(capture.on_escape(), input::ShortcutKeyOutcome::Cleared);
  CHECK(capture.value().is_empty());
  CHECK(!capture.value().enabled);
  CHECK(capture.display_text().empty());
}

TEST_CASE(app_paths_resolve_installed_and_portable_data_directories) {
  const std::filesystem::path app_folder = "C:/Apps/DesktopClockNative";
  const std::filesystem::path local_app_data = "C:/Users/ali/AppData/Local";
  const std::filesystem::path installed =
      core::resolve_data_directory(app_folder, local_app_data, false, false);
  CHECK_EQ(installed, local_app_data / "DesktopClockNative");
  CHECK_EQ(core::resolve_data_directory(app_folder, local_app_data, true, false), app_folder);
  CHECK_EQ(core::resolve_data_directory(app_folder, local_app_data, false, true), app_folder);
  CHECK(core::resolve_data_directory(app_folder, local_app_data, false, true) != installed);

  CHECK(core::has_command_line_flag({"--portable", "x"}, core::kPortableArgumentFlag));
  CHECK(core::has_command_line_flag({"--STARTUP"}, core::kStartupArgumentFlag));
  CHECK(!core::has_command_line_flag({"--startup=1"}, core::kStartupArgumentFlag));
  CHECK(!core::has_command_line_flag({"startup"}, core::kStartupArgumentFlag));
}

TEST_CASE(installed_and_portable_identities_titles_and_mutexes_differ) {
  // Regression 10: installed and portable copies never signal each other.
  const std::u16string installed_dir = u"C:\\Users\\ali\\AppData\\Local\\DesktopClockNative";
  const std::u16string portable_dir = u"E:\\Tools\\DesktopClockNative";
  const std::string installed_title = core::widget_title_for_data_directory(installed_dir);
  const std::string portable_title = core::widget_title_for_data_directory(portable_dir);
  CHECK(installed_title != portable_title);
  CHECK(installed_title.starts_with("Desktop Clock Native [DesktopClockNative."));
  CHECK(installed_title.ends_with("]"));
  CHECK(installed_title.find('\\') == std::string::npos);
  CHECK(installed_title.find('/') == std::string::npos);
  CHECK_EQ(core::widget_title_for_data_directory(u"c:\\users\\ali\\appdata\\local\\desktopclocknative\\"),
           installed_title);

  const std::string installed_mutex = core::mutex_name_for_data_directory(installed_dir);
  const std::string portable_mutex = core::mutex_name_for_data_directory(portable_dir);
  CHECK(installed_mutex != portable_mutex);
  CHECK(installed_mutex.starts_with("Local\\DesktopClockNative."));
  CHECK(installed_mutex.find('/') == std::string::npos);

  CHECK_EQ(core::widget_title_for_data_directory(u""),
           std::string("Desktop Clock Native [DesktopClockNative.default]"));
  CHECK_EQ(core::mutex_name_for_data_directory(u""),
           std::string("Local\\DesktopClockNative.default"));
}
