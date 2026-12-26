#include <windows.h>

#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <string>
#include <utility>
#include <vector>

#include "desktop_clock/core/datetime.hpp"
#include "desktop_clock/core/localization/strings.hpp"
#include "desktop_clock/core/settings/analog_settings.hpp"
#include "desktop_clock/core/settings/default_settings.hpp"
#include "desktop_clock/core/settings/settings_session.hpp"
#include "desktop_clock/core/settings/settings_store.hpp"
#include "desktop_clock/core/settings/settings_validator.hpp"
#include "desktop_clock/core/settings/ui_state_store.hpp"
#include "desktop_clock/platform/settings_window.hpp"
#include "desktop_clock/platform/widget_window.hpp"
#include "desktop_clock/render/clock_renderer.hpp"
#include "desktop_clock/ui/metrics.hpp"
#include "test_framework.hpp"
#include "support/temp_dir.hpp"

namespace {

namespace cs = desktop_clock::core::settings;
using desktop_clock::core::localization::Language;
using desktop_clock::core::settings::AppSettings;
using desktop_clock::platform::SettingsWindow;

struct WindowRecorder {
  std::vector<AppSettings> previews;
  std::vector<AppSettings> applied;
  std::vector<Language> languages;
  int reveals = 0;
  bool closed = false;
};

void pump_messages(int milliseconds) {
  const ULONGLONG end = GetTickCount64() + static_cast<ULONGLONG>(milliseconds);
  MSG message{};
  while (GetTickCount64() < end) {
    while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE) != FALSE) {
      TranslateMessage(&message);
      DispatchMessageW(&message);
    }
    Sleep(2);
  }
}

bool wait_until_closed(SettingsWindow& window, const WindowRecorder& recorder, int timeout_ms) {
  const ULONGLONG end = GetTickCount64() + static_cast<ULONGLONG>(timeout_ms);
  MSG message{};
  while (GetTickCount64() < end) {
    while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE) != FALSE) {
      TranslateMessage(&message);
      DispatchMessageW(&message);
    }
    if (!window.is_open() && recorder.closed) {
      return true;
    }
    Sleep(2);
  }
  return !window.is_open() && recorder.closed;
}

bool find_item(const SettingsWindow& window, const std::string& id,
               desktop_clock::ui::AccessibleItem& out) {
  for (const desktop_clock::ui::AccessibleItem& item : window.accessible_items_snapshot()) {
    if (item.id == id) {
      out = item;
      return true;
    }
  }
  return false;
}

void send_click(HWND window, int x, int y) {
  const LPARAM position = MAKELPARAM(x, y);
  SendMessageW(window, WM_LBUTTONDOWN, MK_LBUTTON, position);
  SendMessageW(window, WM_LBUTTONUP, 0, position);
}

void click_item(SettingsWindow& window, const std::string& id) {
  desktop_clock::ui::AccessibleItem item;
  CHECK(find_item(window, id, item));
  const int x = item.bounds.x + item.bounds.width / 2;
  const int y = item.bounds.y + item.bounds.height / 2;
  send_click(window.handle(), x, y);
  UpdateWindow(window.handle());
}

std::wstring window_title(HWND window) {
  wchar_t title[512] = {};
  GetWindowTextW(window, title, 512);
  return std::wstring(title);
}

}  // namespace

TEST_CASE(settings_window_opens_paints_and_reports_first_paint_time) {
  test_support::TempDir directory;
  AppSettings settings = desktop_clock::core::settings::create_default_settings();
  WindowRecorder recorder;
  SettingsWindow::Callbacks callbacks;
  callbacks.preview_changed = [&](const AppSettings& edited) { recorder.previews.push_back(edited); };
  callbacks.apply_requested = [&](AppSettings& applied) {
    recorder.applied.push_back(applied);
    return true;
  };
  callbacks.language_changed = [&](Language language) { recorder.languages.push_back(language); };
  callbacks.reveal_clock_requested = [&] { ++recorder.reveals; };
  callbacks.closed = [&] { recorder.closed = true; };

  double first_ms = -1.0;
  {
    SettingsWindow window(GetModuleHandleW(nullptr), directory.path(), settings, Language::English,
                          callbacks);
    CHECK(window.open(desktop_clock::ui::SettingsPage::Appearance));
    CHECK(window.is_open());
    HWND handle = window.handle();
    CHECK(handle != nullptr);
    const LONG_PTR style = GetWindowLongPtrW(handle, GWL_STYLE);
    CHECK((style & WS_OVERLAPPEDWINDOW) == WS_OVERLAPPEDWINDOW);
    CHECK(window_title(handle) == L"Desktop Clock Native settings");
    first_ms = window.first_paint_ms();
    CHECK(first_ms >= 0.0);
    std::printf("SETTINGS_OPEN_MS_FIRST=%.2f\n", first_ms);
    std::fflush(stdout);

    desktop_clock::ui::AccessibleItem footer_ok;
    CHECK(find_item(window, "footer.ok", footer_ok));
    CHECK(footer_ok.name == "OK");
    CHECK(footer_ok.focusable);
    desktop_clock::ui::AccessibleItem fixed_size;
    CHECK(find_item(window, "appearance.background.fixedSize", fixed_size));
    CHECK(fixed_size.focusable);

    // Escape with no changes cancels and closes through the posted close approval.
    SendMessageW(handle, WM_KEYDOWN, VK_ESCAPE, 0);
    CHECK(wait_until_closed(window, recorder, 3000));
    CHECK(recorder.closed);
    CHECK(!recorder.previews.empty());
  }

  // A second window in the same process measures the warm open time.
  recorder.closed = false;
  SettingsWindow warm(GetModuleHandleW(nullptr), directory.path(), settings, Language::English,
                      callbacks);
  CHECK(warm.open(desktop_clock::ui::SettingsPage::General));
  const double warm_ms = warm.first_paint_ms();
  CHECK(warm_ms >= 0.0);
  std::printf("SETTINGS_OPEN_MS_WARM=%.2f\n", warm_ms);
  std::printf("SETTINGS_OPEN_MS_FIRST_TOTAL=%.2f\n", first_ms);
  std::fflush(stdout);
  // Regression guards for the fast-open target (the real target is measured
  // on the user's Windows 11 machine; CI runners are slower 2-vCPU VMs).
  CHECK(warm_ms < 1000.0);
  CHECK(first_ms < 3000.0);
  warm.close();
  pump_messages(50);
  CHECK(recorder.closed);
}

TEST_CASE(settings_window_mouse_edit_preview_unsaved_dialog_and_save) {
  test_support::TempDir directory;
  const AppSettings settings = desktop_clock::core::settings::create_default_settings();
  const desktop_clock::core::settings::SettingsStore store(directory.path());
  bool save_succeeds = true;
  WindowRecorder recorder;
  SettingsWindow::Callbacks callbacks;
  callbacks.preview_changed = [&](const AppSettings& edited) { recorder.previews.push_back(edited); };
  callbacks.apply_requested = [&](AppSettings& applied) {
    recorder.applied.push_back(applied);
    if (!save_succeeds) {
      return false;
    }
    AppSettings copy = applied;
    return store.save(copy);
  };
  callbacks.closed = [&] { recorder.closed = true; };

  auto select_minimal_preset = [](SettingsWindow& target) {
    click_item(target, "appearance.preset");
    SendMessageW(target.handle(), WM_KEYDOWN, VK_UP, 0);
    SendMessageW(target.handle(), WM_KEYDOWN, VK_RETURN, 0);
    UpdateWindow(target.handle());
  };

  SettingsWindow window(GetModuleHandleW(nullptr), directory.path(), settings, Language::English,
                        callbacks);
  CHECK(window.open(desktop_clock::ui::SettingsPage::Appearance));
  select_minimal_preset(window);
  CHECK(!recorder.previews.empty());
  CHECK(recorder.previews.back().active_preset.has_value());
  if (recorder.previews.back().active_preset.has_value()) {
    CHECK(*recorder.previews.back().active_preset == "Minimal");
  }
  desktop_clock::ui::AccessibleItem preset_combo;
  CHECK(find_item(window, "appearance.preset", preset_combo));
  CHECK(preset_combo.focused);

  // Closing with an unsaved edit opens the prompt instead of closing.
  SendMessageW(window.handle(), WM_CLOSE, 0, 0);
  UpdateWindow(window.handle());
  CHECK(window.is_open());
  desktop_clock::ui::AccessibleItem discard;
  CHECK(find_item(window, "dialog.unsaved.discard", discard));
  CHECK(discard.name == "Close without saving");
  click_item(window, "dialog.unsaved.discard");
  CHECK(wait_until_closed(window, recorder, 3000));
  CHECK(recorder.closed);
  CHECK(recorder.applied.empty());
  CHECK(recorder.previews.back().active_preset.has_value());
  if (recorder.previews.back().active_preset.has_value()) {
    CHECK(*recorder.previews.back().active_preset == "Classic");
  }
  pump_messages(30);

  // Save through OK persists the file and closes.
  recorder.closed = false;
  SettingsWindow second(GetModuleHandleW(nullptr), directory.path(), settings, Language::English,
                        callbacks);
  CHECK(second.open(desktop_clock::ui::SettingsPage::Appearance));
  select_minimal_preset(second);
  click_item(second, "footer.ok");
  CHECK(wait_until_closed(second, recorder, 3000));
  CHECK(recorder.closed);
  CHECK_EQ(recorder.applied.size(), 1u);
  CHECK(recorder.applied.back().active_preset.has_value());
  if (recorder.applied.back().active_preset.has_value()) {
    CHECK(*recorder.applied.back().active_preset == "Minimal");
  }
  CHECK(store.load().settings.active_preset.has_value());
  if (store.load().settings.active_preset.has_value()) {
    CHECK(*store.load().settings.active_preset == "Minimal");
  }

  // Save failure leaves the window open (apply callback returning false).
  recorder.closed = false;
  save_succeeds = false;
  SettingsWindow failing(GetModuleHandleW(nullptr), directory.path(), settings, Language::English,
                         callbacks);
  CHECK(failing.open(desktop_clock::ui::SettingsPage::Appearance));
  select_minimal_preset(failing);
  click_item(failing, "footer.ok");
  UpdateWindow(failing.handle());
  CHECK(failing.is_open());
  desktop_clock::ui::AccessibleItem discard_failed;
  CHECK(!find_item(failing, "dialog.unsaved.discard", discard_failed));
  failing.close();
  pump_messages(50);
}

TEST_CASE(settings_window_search_typing_and_jump_focuses_control) {
  test_support::TempDir directory;
  const AppSettings settings = desktop_clock::core::settings::create_default_settings();
  WindowRecorder recorder;
  SettingsWindow::Callbacks callbacks;
  callbacks.closed = [&] { recorder.closed = true; };

  SettingsWindow window(GetModuleHandleW(nullptr), directory.path(), settings, Language::English,
                        callbacks);
  CHECK(window.open(desktop_clock::ui::SettingsPage::General));
  window.focus_control("search.box");
  UpdateWindow(window.handle());
  desktop_clock::ui::AccessibleItem box;
  CHECK(find_item(window, "search.box", box));
  CHECK(box.focused);

  const std::wstring query = L"login";
  for (const wchar_t ch : query) {
    SendMessageW(window.handle(), WM_CHAR, static_cast<WPARAM>(ch), 0);
  }
  UpdateWindow(window.handle());
  desktop_clock::ui::AccessibleItem first;
  CHECK(find_item(window, "search.result.0", first));
  if (find_item(window, "search.result.0", first)) {
    CHECK(first.name.find("Start Desktop Clock") != std::string::npos ||
          first.name.find("Startup") != std::string::npos);
  }
  SendMessageW(window.handle(), WM_KEYDOWN, VK_RETURN, 0);
  UpdateWindow(window.handle());
  desktop_clock::ui::AccessibleItem run_at_login;
  CHECK(find_item(window, "startup.runAtLogin", run_at_login));
  CHECK(run_at_login.focused);
  window.close();
  pump_messages(50);
  CHECK(recorder.closed);
}

TEST_CASE(settings_window_restores_language_and_keyboard_switches_it) {
  test_support::TempDir directory;
  desktop_clock::core::settings::UiState state;
  state.ui_language = Language::Persian;
  state.window_width = 900;
  state.window_height = 650;
  desktop_clock::core::settings::UiStateStore(directory.path()).save(state);

  const AppSettings settings = desktop_clock::core::settings::create_default_settings();
  WindowRecorder recorder;
  SettingsWindow::Callbacks callbacks;
  callbacks.preview_changed = [&](const AppSettings& edited) { recorder.previews.push_back(edited); };
  callbacks.apply_requested = [&](AppSettings& applied) {
    recorder.applied.push_back(applied);
    return true;
  };
  callbacks.language_changed = [&](Language language) { recorder.languages.push_back(language); };
  callbacks.closed = [&] { recorder.closed = true; };

  SettingsWindow window(GetModuleHandleW(nullptr), directory.path(), settings, Language::English,
                        callbacks);
  CHECK(window.open(desktop_clock::ui::SettingsPage::Language));
  HWND handle = window.handle();
  CHECK(window_title(handle) == L"تنظیمات Desktop Clock Native");
  desktop_clock::ui::AccessibleItem ok_item;
  CHECK(find_item(window, "footer.ok", ok_item));
  CHECK(ok_item.name == "تایید");
  RECT client{};
  GetClientRect(handle, &client);
  CHECK(client.right - client.left >= desktop_clock::ui::metrics::minimum_client_width(96) - 2);
  CHECK(client.bottom - client.top >=
        desktop_clock::ui::metrics::required_client_height(96, desktop_clock::ui::kSettingsTabCount) -
            2);

  // Opening the language combo and picking English through the keyboard
  // switches the interface back in place.
  click_item(window, "general.language");
  SendMessageW(handle, WM_KEYDOWN, VK_UP, 0);
  SendMessageW(handle, WM_KEYDOWN, VK_RETURN, 0);
  UpdateWindow(handle);
  CHECK_EQ(recorder.languages.size(), 1u);
  CHECK(recorder.languages[0] == Language::English);
  CHECK(window_title(handle) == L"Desktop Clock Native settings");
  desktop_clock::ui::AccessibleItem ok_english;
  CHECK(find_item(window, "footer.ok", ok_english));
  CHECK(ok_english.name == "OK");
  // The language choice is not a clock setting; closing asks no question.
  SendMessageW(handle, WM_KEYDOWN, VK_ESCAPE, 0);
  CHECK(wait_until_closed(window, recorder, 3000));
  CHECK(recorder.applied.empty());
  pump_messages(30);

  const desktop_clock::core::settings::UiState saved =
      desktop_clock::core::settings::UiStateStore(directory.path()).load();
  CHECK(saved.ui_language.has_value());
  if (saved.ui_language.has_value()) {
    CHECK(*saved.ui_language == Language::English);
  }
  CHECK(saved.window_width.has_value());
  CHECK(saved.window_height.has_value());
  if (saved.window_width.has_value() && saved.window_height.has_value()) {
    CHECK(*saved.window_width >= desktop_clock::core::settings::UiStateStore::kMinSize);
    CHECK(*saved.window_height >= desktop_clock::core::settings::UiStateStore::kMinSize);
  }
}

TEST_CASE(settings_window_captures_shortcut_keys_and_stays_open_on_escape) {
  test_support::TempDir directory;
  const AppSettings settings = desktop_clock::core::settings::create_default_settings();
  WindowRecorder recorder;
  SettingsWindow::Callbacks callbacks;
  callbacks.preview_changed = [&](const AppSettings& edited) { recorder.previews.push_back(edited); };
  callbacks.apply_requested = [&](AppSettings& applied) {
    recorder.applied.push_back(applied);
    return true;
  };
  callbacks.closed = [&] { recorder.closed = true; };

  SettingsWindow window(GetModuleHandleW(nullptr), directory.path(), settings, Language::English,
                        callbacks);
  CHECK(window.open(desktop_clock::ui::SettingsPage::Shortcuts));
  HWND handle = window.handle();
  click_item(window, "shortcuts.showHide");
  desktop_clock::ui::AccessibleItem box;
  CHECK(find_item(window, "shortcuts.showHide", box));
  CHECK(box.focused);

  // The window forwards the keydown to the hotkey box, which records it.
  SendMessageW(handle, WM_KEYDOWN, 'A', 0);
  UpdateWindow(handle);
  CHECK(!recorder.previews.empty());
  CHECK_EQ(recorder.previews.back().hotkeys.show_hide.virtual_key, 'A');
  CHECK(recorder.previews.back().hotkeys.show_hide.enabled);

  // Escape clears the binding without closing the Settings window.
  SendMessageW(handle, WM_KEYDOWN, VK_ESCAPE, 0);
  UpdateWindow(handle);
  CHECK(window.is_open());
  CHECK(recorder.previews.back().hotkeys.show_hide.is_empty());

  // Tab leaves the shortcut box for the next focusable control.
  click_item(window, "shortcuts.showHide");
  SendMessageW(handle, WM_KEYDOWN, VK_TAB, 0);
  UpdateWindow(handle);
  desktop_clock::ui::AccessibleItem moved;
  CHECK(find_item(window, "shortcuts.showHide", moved));
  CHECK(!moved.focused);

  click_item(window, "footer.cancel");
  CHECK(wait_until_closed(window, recorder, 3000));
  CHECK(recorder.closed);
  pump_messages(30);
}

TEST_CASE(settings_window_widget_preview_callback_and_release) {
  test_support::TempDir directory;
  const AppSettings settings = desktop_clock::core::settings::create_default_settings();
  WindowRecorder recorder;
  SettingsWindow::Callbacks callbacks;
  callbacks.closed = [&] { recorder.closed = true; };
  int renders = 0;
  AppSettings last_settings;
  std::weak_ptr<const desktop_clock::ui::SceneImage> weak_image;
  callbacks.widget_preview_renderer =
      [&](const AppSettings& edited, const cs::AnalogClockSettings&, int dpi)
      -> std::shared_ptr<const desktop_clock::ui::SceneImage> {
    ++renders;
    last_settings = edited;
    CHECK(dpi >= 96);
    auto image = std::make_shared<desktop_clock::ui::SceneImage>();
    image->width = 2;
    image->height = 2;
    image->pixels.assign(16, 0xFF);
    weak_image = image;
    return image;
  };

  SettingsWindow window(GetModuleHandleW(nullptr), directory.path(), settings, Language::English,
                        callbacks);
  CHECK(window.open(desktop_clock::ui::SettingsPage::Appearance));
  UpdateWindow(window.handle());
  CHECK_EQ(renders, 1);
  click_item(window, "appearance.preset");
  SendMessageW(window.handle(), WM_KEYDOWN, VK_UP, 0);
  SendMessageW(window.handle(), WM_KEYDOWN, VK_RETURN, 0);
  UpdateWindow(window.handle());
  CHECK_EQ(renders, 2);
  CHECK(last_settings.active_preset.has_value());
  if (last_settings.active_preset.has_value()) {
    CHECK(*last_settings.active_preset == "Minimal");
  }
  desktop_clock::ui::AccessibleItem preview_toggle;
  CHECK(find_item(window, "appearance.preview", preview_toggle));
  CHECK(!weak_image.expired());
  window.close();
  pump_messages(50);
  CHECK(recorder.closed);
  CHECK(weak_image.expired());
}

TEST_CASE(settings_preview_displays_edits_are_not_saved_by_a_clock_menu_toggle) {
  test_support::TempDir directory;
  AppSettings live = cs::create_default_settings();
  const int original_margin = live.monitor.default_margin_right;
  const bool original_keep_on_screen = live.monitor.keep_on_screen;
  const cs::SettingsStore store(directory.path());
  {
    AppSettings initial = live;
    CHECK(store.save(initial));
  }

  desktop_clock::render::ClockRenderer renderer;
  CHECK(renderer.ready());
  desktop_clock::platform::WidgetWindow widget(
      GetModuleHandleW(nullptr), renderer, live);
  widget.set_layered_applier(
      [](HWND, const desktop_clock::render::RenderSurface&, int, int, std::uint8_t) {
        return true;
      });
  widget.set_now_provider_for_test(
      [] { return desktop_clock::core::DateTime(2026, 12, 17, 12, 45, 32); });
  CHECK(widget.initialize());

  WindowRecorder recorder;
  SettingsWindow* window_ptr = nullptr;
  AppSettings displayed = live;
  widget.set_save_callback([&](AppSettings& value) {
    const cs::WidgetChange change =
        cs::merge_widget_change(live, nullptr, displayed, value);
    displayed = value;
    const bool saved = store.save(live);
    if (window_ptr != nullptr) {
      if (change.window_fields != 0) {
        window_ptr->sync_window_from_live(live, change.window_fields);
      }
      if (change.position_changed) {
        window_ptr->sync_position_from_live(live);
      }
    }
    return saved;
  });

  SettingsWindow::Callbacks callbacks;
  callbacks.preview_changed = [&](const AppSettings& edited) {
    recorder.previews.push_back(edited);
    displayed = edited;
    widget.apply_displayed_settings(edited);
  };
  callbacks.apply_requested = [&](AppSettings& applied) {
    recorder.applied.push_back(applied);
    live = applied;
    displayed = applied;
    widget.apply_displayed_settings(live);
    return store.save(live);
  };
  callbacks.closed = [&] { recorder.closed = true; };

  SettingsWindow window(GetModuleHandleW(nullptr), directory.path(), live, Language::English,
                        callbacks);
  window_ptr = &window;
  CHECK(window.open(desktop_clock::ui::SettingsPage::Displays));
  HWND handle = window.handle();
  UpdateWindow(handle);

  auto focus_control = [&](const std::string& id) {
    window.focus_control(id);
    UpdateWindow(handle);
    desktop_clock::ui::AccessibleItem item;
    CHECK(find_item(window, id, item));
    CHECK(item.focused);
  };

  // Preview: choose the primary display, push the right margin to its
  // maximum and turn keep-on-screen off; none of this is applied yet.
  focus_control("displays.placeOn");
  SendMessageW(handle, WM_KEYDOWN, VK_DOWN, 0);
  UpdateWindow(handle);
  CHECK(!recorder.previews.empty());
  CHECK(recorder.previews.back().monitor.target == cs::MonitorTarget::Primary);
  CHECK(live.monitor.target == cs::MonitorTarget::Automatic);

  focus_control("displays.marginRight");
  SendMessageW(handle, WM_KEYDOWN, VK_END, 0);
  UpdateWindow(handle);
  CHECK_EQ(recorder.previews.back().monitor.default_margin_right, cs::kMaxMargin);
  CHECK_EQ(live.monitor.default_margin_right, original_margin);

  focus_control("displays.keepOnScreen");
  SendMessageW(handle, WM_KEYDOWN, VK_SPACE, 0);
  UpdateWindow(handle);
  CHECK(!recorder.previews.back().monitor.keep_on_screen);
  CHECK(live.monitor.keep_on_screen);
  CHECK(widget.settings().monitor.target == cs::MonitorTarget::Primary);
  CHECK_EQ(widget.settings().monitor.default_margin_right, cs::kMaxMargin);
  CHECK(!widget.settings().monitor.keep_on_screen);

  // The widget is displaying the preview now. Toggle Lock the way the clock
  // menu, tray menu or hotkey does while Settings is open.
  widget.set_position_locked(true);
  CHECK(widget.settings().window.position_locked);
  CHECK(live.window.position_locked);
  CHECK(live.monitor.target == cs::MonitorTarget::Automatic);
  CHECK_EQ(live.monitor.default_margin_right, original_margin);
  CHECK_EQ(live.monitor.keep_on_screen, original_keep_on_screen);
  const AppSettings after_toggle = store.load().settings;
  CHECK(after_toggle.window.position_locked);
  CHECK(after_toggle.monitor.target == cs::MonitorTarget::Automatic);
  CHECK_EQ(after_toggle.monitor.default_margin_right, original_margin);
  CHECK_EQ(after_toggle.monitor.keep_on_screen, original_keep_on_screen);

  // Cancel throws the unapplied Displays preview away; live settings, the
  // displayed widget and the config file keep the old monitor values and
  // only the lock toggle survives.
  UpdateWindow(handle);
  click_item(window, "footer.cancel");
  CHECK(wait_until_closed(window, recorder, 3000));
  CHECK(recorder.closed);
  window_ptr = nullptr;
  CHECK(recorder.applied.empty());
  CHECK(live.monitor.target == cs::MonitorTarget::Automatic);
  CHECK_EQ(live.monitor.default_margin_right, original_margin);
  CHECK_EQ(live.monitor.keep_on_screen, original_keep_on_screen);
  CHECK(live.window.position_locked);
  CHECK(widget.settings().monitor.target == cs::MonitorTarget::Automatic);
  CHECK_EQ(widget.settings().monitor.default_margin_right, original_margin);
  CHECK_EQ(widget.settings().monitor.keep_on_screen, original_keep_on_screen);
  CHECK(widget.settings().window.position_locked);
  const AppSettings final_file = store.load().settings;
  CHECK(final_file.monitor.target == cs::MonitorTarget::Automatic);
  CHECK_EQ(final_file.monitor.default_margin_right, original_margin);
  CHECK_EQ(final_file.monitor.keep_on_screen, original_keep_on_screen);
  CHECK(final_file.window.position_locked);
  widget.destroy();
  pump_messages(30);
}

TEST_CASE(settings_window_analog_controls_preview_and_native_apply) {
  test_support::TempDir directory;
  const AppSettings settings = desktop_clock::core::settings::create_default_settings();
  cs::AnalogClockSettings live_analog;
  live_analog.display = cs::ClockDisplayMode::Analog;
  live_analog.face = cs::AnalogFaceDesign::Minimal;
  live_analog.numbers = cs::AnalogNumberMode::Four;
  live_analog.size_px = 220;

  std::vector<cs::AnalogClockSettings> previews;
  std::vector<cs::AnalogClockSettings> applied;
  WindowRecorder recorder;
  SettingsWindow::Callbacks callbacks;
  callbacks.native_preview_changed = [&](const AppSettings&, const cs::AnalogClockSettings& analog) {
    previews.push_back(analog);
  };
  callbacks.native_apply_requested = [&](AppSettings&, cs::AnalogClockSettings& analog) {
    applied.push_back(analog);
    return true;
  };
  callbacks.closed = [&] { recorder.closed = true; };

  SettingsWindow window(GetModuleHandleW(nullptr), directory.path(), settings, Language::English,
                        callbacks, false, live_analog);
  CHECK(window.open(desktop_clock::ui::SettingsPage::General));
  desktop_clock::ui::AccessibleItem face_luxury;
  CHECK(find_item(window, "clock.analog.face.luxury", face_luxury));
  desktop_clock::ui::AccessibleItem display_analog;
  CHECK(find_item(window, "clock.display.analog", display_analog));
  click_item(window, "clock.analog.face.luxury");
  UpdateWindow(window.handle());
  CHECK(!previews.empty());
  CHECK(previews.back().face == cs::AnalogFaceDesign::Luxury);
  click_item(window, "footer.ok");
  CHECK(wait_until_closed(window, recorder, 3000));
  CHECK(recorder.closed);
  CHECK_EQ(applied.size(), static_cast<std::size_t>(1));
  if (!applied.empty()) {
    CHECK(applied.back().face == cs::AnalogFaceDesign::Luxury);
    CHECK(applied.back().display == cs::ClockDisplayMode::Analog);
  }
  pump_messages(30);
}


TEST_CASE(settings_window_theme_default_light_switch_and_persistence) {
  test_support::TempDir directory;
  const AppSettings settings = desktop_clock::core::settings::create_default_settings();
  WindowRecorder recorder;
  SettingsWindow::Callbacks callbacks;
  callbacks.closed = [&] { recorder.closed = true; };

  {
    SettingsWindow window(GetModuleHandleW(nullptr), directory.path(), settings, Language::English,
                          callbacks);
    CHECK(window.open(desktop_clock::ui::SettingsPage::General));
    HWND handle = window.handle();
    UpdateWindow(handle);
    CHECK(!window.light_theme());
    window.focus_control("general.theme");
    UpdateWindow(handle);
    SendMessageW(handle, WM_KEYDOWN, VK_RETURN, 0);
    UpdateWindow(handle);
    SendMessageW(handle, WM_KEYDOWN, VK_DOWN, 0);
    SendMessageW(handle, WM_KEYDOWN, VK_RETURN, 0);
    UpdateWindow(handle);
    CHECK(window.light_theme());
    // The theme is a window preference, not a clock setting: Escape closes
    // without an unsaved-changes question.
    SendMessageW(handle, WM_KEYDOWN, VK_ESCAPE, 0);
    CHECK(wait_until_closed(window, recorder, 3000));
  }
  pump_messages(30);
  const cs::UiState saved = cs::UiStateStore(directory.path()).load();
  CHECK(saved.theme == cs::SettingsTheme::Light);

  // The saved theme is restored on the next open.
  recorder.closed = false;
  SettingsWindow second(GetModuleHandleW(nullptr), directory.path(), settings, Language::English,
                        callbacks);
  CHECK(second.open(desktop_clock::ui::SettingsPage::General));
  CHECK(second.light_theme());
  HWND handle = second.handle();
  UpdateWindow(handle);
  second.focus_control("general.theme");
  UpdateWindow(handle);
  SendMessageW(handle, WM_KEYDOWN, VK_RETURN, 0);
  UpdateWindow(handle);
  SendMessageW(handle, WM_KEYDOWN, VK_DOWN, 0);
  SendMessageW(handle, WM_KEYDOWN, VK_RETURN, 0);
  UpdateWindow(handle);
  // "Follow Windows" follows the Windows app theme flag unless high contrast
  // takes precedence.
  DWORD system_light = 0;
  DWORD size = sizeof(system_light);
  const LSTATUS status = RegGetValueW(
      HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
      L"AppsUseLightTheme", RRF_RT_REG_DWORD, nullptr, &system_light, &size);
  HIGHCONTRASTW hc{};
  hc.cbSize = sizeof(hc);
  const bool high_contrast =
      SystemParametersInfoW(SPI_GETHIGHCONTRAST, sizeof(hc), &hc, 0) != FALSE &&
      (hc.dwFlags & HCF_HIGHCONTRASTON) != 0;
  if (!high_contrast) {
    CHECK_EQ(second.light_theme(), status == ERROR_SUCCESS && system_light != 0);
  }
  SendMessageW(handle, WM_KEYDOWN, VK_ESCAPE, 0);
  CHECK(wait_until_closed(second, recorder, 3000));
  pump_messages(30);
  CHECK(cs::UiStateStore(directory.path()).load().theme == cs::SettingsTheme::System);
}


TEST_CASE(settings_window_accessible_action_patterns) {
  test_support::TempDir directory;
  const AppSettings settings = desktop_clock::core::settings::create_default_settings();
  WindowRecorder recorder;
  SettingsWindow::Callbacks callbacks;
  callbacks.preview_changed = [&](const AppSettings& edited) { recorder.previews.push_back(edited); };
  callbacks.apply_requested = [&](AppSettings& applied) {
    recorder.applied.push_back(applied);
    return true;
  };
  callbacks.closed = [&] { recorder.closed = true; };

  SettingsWindow window(GetModuleHandleW(nullptr), directory.path(), settings, Language::English,
                        callbacks);
  CHECK(window.open(desktop_clock::ui::SettingsPage::Appearance));
  UpdateWindow(window.handle());

  desktop_clock::ui::AccessibleItem apply_button;
  CHECK(find_item(window, "footer.apply", apply_button));
  CHECK(apply_button.invokable);
  desktop_clock::ui::AccessibleItem fixed_size;
  CHECK(find_item(window, "appearance.background.fixedSize", fixed_size));
  CHECK(fixed_size.togglable);
  CHECK(fixed_size.toggle_on);
  desktop_clock::ui::AccessibleItem opacity;
  CHECK(find_item(window, "appearance.background.windowOpacity", opacity));
  CHECK(opacity.range_supported);
  CHECK(!opacity.range_read_only);
  const double window_opacity_max = opacity.range_max;
  desktop_clock::ui::AccessibleItem rename_button;
  CHECK(find_item(window, "appearance.preset.rename", rename_button));
  CHECK(rename_button.invokable);
  CHECK(!rename_button.enabled);

  CHECK(!window.invoke_control("appearance.preset.rename"));
  CHECK(!window.invoke_control("missing.control"));
  CHECK(!window.toggle_control("footer.apply"));
  CHECK(!window.set_control_range_value("missing.control", 5.0));

  CHECK(window.toggle_control("appearance.background.fixedSize"));
  CHECK(!recorder.previews.empty());
  if (!recorder.previews.empty()) {
    CHECK(!recorder.previews.back().appearance.fixed_size);
  }
  CHECK(find_item(window, "appearance.background.fixedSize", fixed_size));
  CHECK(!fixed_size.toggle_on);

  CHECK(window.set_control_range_value("appearance.background.windowOpacity", 55.0));
  CHECK(!recorder.previews.empty());
  if (!recorder.previews.empty()) {
    CHECK_EQ(recorder.previews.back().appearance.window_opacity, 55);
  }
  CHECK(find_item(window, "appearance.background.windowOpacity", opacity));
  CHECK_EQ(opacity.range_value, 55.0);
  CHECK(window.set_control_range_value("appearance.background.windowOpacity", 100000.0));
  CHECK(find_item(window, "appearance.background.windowOpacity", opacity));
  CHECK_EQ(opacity.range_value, window_opacity_max);

  CHECK(window.invoke_control("footer.apply"));
  CHECK_EQ(recorder.applied.size(), static_cast<std::size_t>(1));
  if (!recorder.applied.empty()) {
    CHECK(!recorder.applied.back().appearance.fixed_size);
    CHECK_EQ(recorder.applied.back().appearance.window_opacity,
             static_cast<int>(window_opacity_max));
  }
  window.close();
  pump_messages(50);
}
