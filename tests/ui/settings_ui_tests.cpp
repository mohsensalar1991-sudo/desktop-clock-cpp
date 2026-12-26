#include <algorithm>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <limits>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "desktop_clock/core/formatting/clock_text_formatter.hpp"
#include "desktop_clock/core/formatting/enum_display.hpp"
#include "desktop_clock/core/input/hotkey_text.hpp"
#include "desktop_clock/core/localization/strings.hpp"
#include "desktop_clock/core/settings/analog_settings.hpp"
#include "desktop_clock/core/settings/default_settings.hpp"
#include "desktop_clock/core/settings/settings_store.hpp"
#include "desktop_clock/core/settings/settings_validator.hpp"
#include "desktop_clock/ui/settings_ui.hpp"
#include "desktop_clock/ui/text_measurer.hpp"
#include "support/temp_dir.hpp"
#include "test_framework.hpp"

namespace {

namespace core = desktop_clock::core;
using core::localization::Language;
using core::settings::AppSettings;
namespace ui = desktop_clock::ui;

double relative_luminance(std::uint32_t argb) {
  auto linear = [](std::uint32_t channel) {
    const double value = static_cast<double>(channel & 0xFFu) / 255.0;
    return value <= 0.03928 ? value / 12.92 : std::pow((value + 0.055) / 1.055, 2.4);
  };
  const double r = linear((argb >> 16) & 0xFFu);
  const double g = linear((argb >> 8) & 0xFFu);
  const double b = linear(argb & 0xFFu);
  return 0.2126 * r + 0.7152 * g + 0.0722 * b;
}

double contrast_ratio(std::uint32_t a, std::uint32_t b) {
  const double la = relative_luminance(a);
  const double lb = relative_luminance(b);
  return (std::max(la, lb) + 0.05) / (std::min(la, lb) + 0.05);
}

struct Recorder {
  std::vector<AppSettings> previews;
  std::vector<AppSettings> applied;
  std::vector<core::settings::AnalogClockSettings> analog_previews;
  std::vector<core::settings::AnalogClockSettings> analog_applied;
  bool apply_result = true;
  int apply_count = 0;
  std::vector<Language> languages;
  std::vector<core::settings::SettingsTheme> themes;
  int reveal_count = 0;
  std::vector<std::string> recent_colors;
  std::vector<std::string> fonts = {"Arial", "Segoe UI", "Tahoma", "Georgia"};
  int fonts_calls = 0;
  int close_count = 0;
  std::string time = "12:34:56";
  std::vector<ui::MonitorChoiceInfo> monitors;
  std::vector<std::string> processes = {"explorer", "vlc", "chrome"};
  std::vector<std::pair<int, int>> hotkey_probes;
  bool hotkey_available = true;
  bool portable = false;
  std::string data_directory = "C:/Users/Test/AppData/Local/DesktopClockNative";
  std::string executable_path = "C:/Apps/DesktopClockNative.exe";
  bool startup_registered = false;
  std::optional<std::string> export_path;
  std::optional<std::string> import_path;
  std::string canonical_from;
  std::string canonical_to;
  std::vector<std::string> opened_folders;
  int position_applied_count = 0;
  core::DateTime now{2026, 3, 21, 15, 4, 5};
  std::function<std::shared_ptr<const ui::SceneImage>(
      const AppSettings&, const core::settings::AnalogClockSettings&, int)>
      widget_preview_provider;
  int widget_preview_calls = 0;
  int widget_preview_last_dpi = 0;
  AppSettings widget_preview_last_settings;
  core::settings::AnalogClockSettings widget_preview_last_analog;
  ui::Size clock_size{0, 0};
};

class Harness {
 public:
  explicit Harness(Language language = Language::English, int dpi = 96, int width = 1040,
                   int height = 4000, std::function<void(AppSettings&)> customize_live = {},
                   const core::settings::AnalogClockSettings& analog_live = {},
                   std::function<std::shared_ptr<const ui::SceneImage>(
                       const AppSettings&, const core::settings::AnalogClockSettings&, int)>
                       widget_preview = {},
                   core::settings::SettingsTheme theme = core::settings::SettingsTheme::Dark)
      : width_(width), height_(height) {
    AppSettings live = core::settings::create_default_settings();
    if (customize_live) {
      customize_live(live);
    }
    initial_ = live;
    initial_analog_ = analog_live;
    ui::MonitorChoiceInfo primary;
    primary.device_name = "\\\\.\\DISPLAY1";
    primary.friendly_name = "DELL U2720Q";
    primary.ordinal = 1;
    primary.bounds_left = 0;
    primary.bounds_top = 0;
    primary.bounds_width = 3840;
    primary.bounds_height = 2160;
    primary.work_left = 0;
    primary.work_top = 0;
    primary.work_right = 3840;
    primary.work_bottom = 2120;
    primary.scale = 1.5;
    primary.is_primary = true;
    ui::MonitorChoiceInfo secondary;
    secondary.device_name = "\\\\.\\DISPLAY2";
    secondary.friendly_name = "LG UltraGear";
    secondary.ordinal = 2;
    secondary.bounds_left = 3840;
    secondary.bounds_top = 0;
    secondary.bounds_width = 2560;
    secondary.bounds_height = 1440;
    secondary.work_left = 3840;
    secondary.work_top = 0;
    secondary.work_right = 6400;
    secondary.work_bottom = 1400;
    secondary.scale = 1.0;
    secondary.is_primary = false;
    rec.monitors = {primary, secondary};
    ui::SettingsUiCallbacks callbacks;
    callbacks.native_preview_changed = [this](const AppSettings& edited,
                                              const core::settings::AnalogClockSettings& analog) {
      rec.previews.push_back(edited);
      rec.analog_previews.push_back(analog);
    };
    callbacks.native_apply_requested = [this](AppSettings& applied,
                                              core::settings::AnalogClockSettings& analog) {
      ++rec.apply_count;
      if (rec.apply_result) {
        rec.applied.push_back(applied);
        rec.analog_applied.push_back(analog);
      }
      return rec.apply_result;
    };
    callbacks.language_changed = [this](Language value) { rec.languages.push_back(value); };
    callbacks.theme = theme;
    callbacks.theme_changed = [this](core::settings::SettingsTheme value) {
      rec.themes.push_back(value);
    };
    callbacks.reveal_clock_requested = [this] { ++rec.reveal_count; };
    callbacks.installed_fonts_provider = [this] {
      ++rec.fonts_calls;
      return rec.fonts;
    };
    callbacks.recent_colors = rec.recent_colors;
    callbacks.recent_colors_changed = [this](const std::vector<std::string>& colors) {
      rec.recent_colors = colors;
    };
    callbacks.close_requested = [this] { ++rec.close_count; };
    callbacks.time_provider = [this] { return rec.time; };
    callbacks.monitors_provider = [this] { return rec.monitors; };
    callbacks.canonical_monitor_device_name = [this](const std::string& name) {
      if (!rec.canonical_from.empty() && name == rec.canonical_from) {
        return rec.canonical_to;
      }
      return std::string();
    };
    callbacks.running_processes_provider = [this] { return rec.processes; };
    callbacks.hotkey_availability_probe = [this](int modifiers, int virtual_key) {
      rec.hotkey_probes.emplace_back(modifiers, virtual_key);
      return rec.hotkey_available;
    };
    callbacks.is_portable_provider = [this] { return rec.portable; };
    callbacks.data_directory_provider = [this] { return rec.data_directory; };
    callbacks.executable_path_provider = [this] { return rec.executable_path; };
    callbacks.startup_registered_provider = [this] { return rec.startup_registered; };
    callbacks.choose_export_path = [this]() -> std::optional<std::string> {
      return rec.export_path;
    };
    callbacks.choose_import_path = [this]() -> std::optional<std::string> {
      return rec.import_path;
    };
    callbacks.open_folder_requested = [this](const std::string& path) {
      rec.opened_folders.push_back(path);
    };
    callbacks.position_applied = [this] { ++rec.position_applied_count; };
    callbacks.now_provider = [this] { return rec.now; };
    callbacks.clock_size_provider = [this] { return rec.clock_size; };
    if (widget_preview) {
      rec.widget_preview_provider = std::move(widget_preview);
      callbacks.widget_preview_renderer =
          [this](const AppSettings& settings,
                 const core::settings::AnalogClockSettings& analog,
                 int dpi_value) -> std::shared_ptr<const ui::SceneImage> {
        ++rec.widget_preview_calls;
        rec.widget_preview_last_dpi = dpi_value;
        rec.widget_preview_last_settings = settings;
        rec.widget_preview_last_analog = analog;
        if (rec.widget_preview_provider) {
          return rec.widget_preview_provider(settings, analog, dpi_value);
        }
        return nullptr;
      };
    }
    ui_ = std::make_unique<ui::SettingsUi>(live, language, dpi, false, measurer_,
                                           std::move(callbacks), analog_live);
    ui_->build(width_, height_);
  }

  Recorder rec;
  AppSettings initial_;
  core::settings::AnalogClockSettings initial_analog_;

  ui::SettingsUi& ui() { return *ui_; }
  const ui::SettingsUi& ui() const { return *ui_; }

  void resize(int width, int height) {
    width_ = width;
    height_ = height;
    build();
  }

  void build() { ui_->build(width_, height_); }

  const ui::AccessibleItem* item(const std::string& id) const {
    for (const ui::AccessibleItem& entry : ui_->accessible_items()) {
      if (entry.id == id) {
        return &entry;
      }
    }
    return nullptr;
  }

  ui::Rect bounds(const std::string& id) const {
    const ui::AccessibleItem* found = item(id);
    CHECK(found != nullptr);
    return found == nullptr ? ui::Rect{} : found->bounds;
  }

  void click(const std::string& id) {
    const ui::AccessibleItem* found = item(id);
    CHECK(found != nullptr);
    if (found == nullptr) {
      return;
    }
    const int x = found->bounds.x + found->bounds.width / 2;
    const int y = found->bounds.y + found->bounds.height / 2;
    ui_->mouse_down(x, y);
    ui_->mouse_up(x, y);
    build();
  }

  void click_at(int x, int y) {
    ui_->mouse_down(x, y);
    ui_->mouse_up(x, y);
    build();
  }

  void key(ui::UiKey key, bool ctrl = false, bool shift = false, bool alt = false) {
    ui_->key_down(key, ctrl, shift, alt);
    build();
  }

  void type(const std::string& text) {
    ui_->char_input(text);
    build();
  }

  void wheel(int notches, int x, int y) {
    ui_->mouse_wheel(notches, x, y);
    build();
  }

  void show_page(ui::SettingsPage page) {
    ui_->show_page(page);
    build();
  }

  void close_request() {
    ui_->request_close();
    build();
  }

  void set_color(const std::string& id, const std::string& hex) {
    ui_->set_color_value(id, hex);
    build();
  }

  void sync_window(const AppSettings& live,
                   unsigned window_fields = core::settings::kAllWindowFields) {
    ui_->sync_window_from_live(live, window_fields);
    build();
  }

  void sync_position(const AppSettings& live) {
    ui_->sync_position_from_live(live);
    build();
  }

  void hotkey_down(int virtual_key, int modifiers, bool modifier_key) {
    ui_->hotkey_key_down(virtual_key, modifiers, modifier_key, modifiers != 0);
    build();
  }

  void hotkey_up(int virtual_key, int modifiers, bool win_down) {
    ui_->hotkey_key_up(virtual_key, modifiers, win_down);
    build();
  }

  void report_startup(bool succeeded) {
    ui_->report_startup_registration(succeeded);
    build();
  }

  bool has_text(std::string_view text) const {
    for (const ui::SceneCommand& command : ui_->scene().commands()) {
      if (command.type == ui::SceneCommandType::Text && command.text == text) {
        return true;
      }
    }
    return false;
  }

  bool has_text_containing(std::string_view needle) const {
    for (const ui::SceneCommand& command : ui_->scene().commands()) {
      if (command.type == ui::SceneCommandType::Text &&
          std::string_view(command.text).find(needle) != std::string_view::npos) {
        return true;
      }
    }
    return false;
  }

  const ui::SceneCommand* find_text(std::string_view text) const {
    for (const ui::SceneCommand& command : ui_->scene().commands()) {
      if (command.type == ui::SceneCommandType::Text && command.text == text) {
        return &command;
      }
    }
    return nullptr;
  }

  const ui::SceneCommand* find_image() const {
    for (const ui::SceneCommand& command : ui_->scene().commands()) {
      if (command.type == ui::SceneCommandType::Image) {
        return &command;
      }
    }
    return nullptr;
  }

  int scroll_y() const { return ui_->scroll_y(); }
  int max_scroll() const { return ui_->max_scroll(); }
  int width() const { return width_; }
  int height() const { return height_; }

 private:
  ui::ApproximateTextMeasurer measurer_;
  std::unique_ptr<ui::SettingsUi> ui_;
  int width_;
  int height_;
};

}  // namespace

TEST_CASE(ui_general_page_builds_with_expected_controls_and_names) {
  Harness h;
  CHECK(h.ui().page() == ui::SettingsPage::General);
  CHECK(h.ui().language() == Language::English);
  CHECK(!h.ui().rtl());
  CHECK(h.has_text("Clock"));
  CHECK(h.has_text("Live preview"));
  CHECK(h.has_text("15:04:05"));
  CHECK(h.has_text("Changes are previewed on the clock as you make them."));
  for (const char* id :
       {"general.showClock", "general.alwaysOnTop", "general.raiseOverFullscreen",
        "general.clickThrough", "general.lockPosition", "general.showClockNow",
        "footer.cancel", "footer.apply", "footer.ok"}) {
    CHECK(h.item(id) != nullptr);
  }
  CHECK(h.item("general.language") == nullptr);
  CHECK(h.item("footer.ok")->name == "OK");
  CHECK(h.item("footer.cancel")->name == "Cancel");
  CHECK(h.item("general.alwaysOnTop")->role == ui::AccessibleRole::CheckBox);
  CHECK(h.item("general.showClockNow")->role == ui::AccessibleRole::Button);
  CHECK(h.ui().focused_id() == "nav.clock");
  int nav_count = 0;
  for (const ui::AccessibleItem& entry : h.ui().accessible_items()) {
    if (entry.id.rfind("nav.", 0) == 0) {
      ++nav_count;
      CHECK(!entry.name.empty());
      CHECK(entry.focusable);
    }
    if (entry.focusable) {
      CHECK(!entry.name.empty());
    }
  }
  CHECK_EQ(nav_count, 5);
}

TEST_CASE(ui_language_page_has_the_interface_language_combo) {
  Harness h;
  h.show_page(ui::SettingsPage::Language);
  CHECK(h.has_text("Language"));
  CHECK(h.item("general.language") != nullptr);
  CHECK(h.item("general.language")->role == ui::AccessibleRole::ComboBox);
  CHECK(h.ui().focused_id() == "nav.system");
  CHECK(h.item("system.tab.language") != nullptr);
  CHECK(h.item("system.tab.language")->focused ||
        h.item("system.tab.language")->role == ui::AccessibleRole::RadioButton);
}

TEST_CASE(ui_rtl_layout_mirrors_navigation_footer_and_text) {
  Harness english(Language::English, 96, 1040, 640);
  const ui::Rect en_nav = english.bounds("nav.clock");
  const ui::Rect en_ok = english.bounds("footer.ok");
  const ui::Rect en_apply = english.bounds("footer.apply");
  const ui::Rect en_cancel = english.bounds("footer.cancel");
  CHECK_EQ(en_nav.x, 10);
  CHECK_EQ(en_nav.width, 150);
  CHECK(en_ok.x >= 1040 - 300);
  CHECK(en_ok.x < en_apply.x);
  CHECK(en_apply.x < en_cancel.x);
  CHECK(en_cancel.right() <= 1040 - 16);

  Harness persian(Language::Persian, 96, 1040, 640);
  const ui::Rect fa_nav = persian.bounds("nav.clock");
  const ui::Rect fa_ok = persian.bounds("footer.ok");
  const ui::Rect fa_apply = persian.bounds("footer.apply");
  const ui::Rect fa_cancel = persian.bounds("footer.cancel");
  CHECK_EQ(fa_nav.x, 1040 - 170 + 10);
  CHECK_EQ(fa_cancel.x, 16);
  CHECK(fa_apply.x > fa_cancel.x);
  CHECK(fa_ok.x > fa_apply.x);
  CHECK(fa_ok.right() <= 300 - 16);
  CHECK(persian.item("footer.ok")->name == "تایید");
  CHECK(persian.item("footer.cancel")->name == "لغو");
  CHECK(persian.has_text("پیش‌نمایش زنده"));
  CHECK(persian.has_text("ساعت"));
  const ui::SceneCommand* ok_text = persian.find_text("تایید");
  CHECK(ok_text != nullptr);
  if (ok_text != nullptr) {
    CHECK(ok_text->rtl);
    CHECK(ok_text->align == ui::TextAlign::Center);
  }
  persian.show_page(ui::SettingsPage::Language);
  const ui::SceneCommand* label = persian.find_text("زبان رابط");
  CHECK(label != nullptr);
  if (label != nullptr) {
    CHECK(label->rtl);
    CHECK(label->align == ui::TextAlign::Right);
  }
  const ui::SceneCommand* combo_caption = persian.find_text("فارسی");
  CHECK(combo_caption != nullptr);
  if (combo_caption != nullptr) {
    CHECK(combo_caption->rtl);
    CHECK(combo_caption->align == ui::TextAlign::Right);
  }
}

TEST_CASE(ui_tab_order_visits_page_and_footer_and_shift_tab_wraps) {
  Harness h;
  h.key(ui::UiKey::Tab, false, true);  // Shift+Tab from nav.clock lands on the search box.
  CHECK(h.ui().focused_id() == "search.box");
  h.key(ui::UiKey::Tab, false, true);  // Shift+Tab from the search box wraps to the last control.
  CHECK(h.ui().focused_id() == "footer.ok");
  h.key(ui::UiKey::Tab);
  CHECK(h.ui().focused_id() == "search.box");
  h.key(ui::UiKey::Tab);
  CHECK(h.ui().focused_id() == "nav.clock");
  std::vector<std::string> visited;
  for (int i = 0; i < 40; ++i) {
    h.key(ui::UiKey::Tab);
    visited.push_back(h.ui().focused_id());
  }
  auto contains = [&](const std::string& id) {
    return std::find(visited.begin(), visited.end(), id) != visited.end();
  };
  CHECK(contains("nav.appearance"));
  CHECK(contains("general.showClock"));
  CHECK(contains("general.showClockNow"));
  CHECK(contains("footer.cancel"));
  CHECK(contains("footer.apply"));
  CHECK(contains("footer.ok"));
  bool returned = false;
  for (int i = 0; i < 100; ++i) {
    h.key(ui::UiKey::Tab);
    if (h.ui().focused_id() == "nav.clock") {
      returned = true;
      break;
    }
  }
  CHECK(returned);
}

TEST_CASE(ui_language_combo_switches_the_interface_to_persian_and_back) {
  Harness h(Language::English, 96, 1040, 640);
  h.show_page(ui::SettingsPage::Language);
  h.click("general.language");
  h.key(ui::UiKey::Down);
  h.key(ui::UiKey::Enter);
  CHECK(h.ui().language() == Language::Persian);
  CHECK(h.ui().rtl());
  CHECK_EQ(h.rec.languages.size(), 1u);
  CHECK(h.rec.languages[0] == Language::Persian);
  CHECK(h.has_text("ساعت"));
  CHECK(h.item("footer.ok")->name == "تایید");
  CHECK_EQ(h.bounds("nav.clock").x, 1040 - 170 + 10);
  // Switch back to English through the same combo.
  h.click("general.language");
  h.key(ui::UiKey::Up);
  h.key(ui::UiKey::Enter);
  CHECK(h.ui().language() == Language::English);
  CHECK_EQ(h.rec.languages.size(), 2u);
  CHECK(h.rec.languages[1] == Language::English);
  CHECK(h.has_text("Clock"));
  CHECK_EQ(h.bounds("nav.clock").x, 10);
  CHECK_EQ(h.rec.previews.size(), 0u);  // A language switch touches no clock setting.
}

TEST_CASE(ui_appearance_toggles_sliders_and_apply_cancel) {
  Harness h;
  h.show_page(ui::SettingsPage::Appearance);
  CHECK(h.has_text("Appearance"));
  CHECK(h.item("appearance.background.fixedSize") != nullptr);

  h.click("appearance.background.fixedSize");
  CHECK(!h.ui().edit_settings().appearance.fixed_size);
  CHECK(!h.rec.previews.empty());
  CHECK(!h.rec.previews.back().appearance.fixed_size);
  CHECK(h.ui().footer_state() == ui::FooterState::Previewing);
  CHECK(h.ui().has_unsaved_changes());
  CHECK(h.has_text_containing("Previewing unsaved changes"));

  // Background mode dependencies: colour is disabled when transparent and
  // opacity only applies to semi-transparent.
  h.click("appearance.background.mode.transparent");
  CHECK(h.ui().edit_settings().appearance.background_mode ==
        core::settings::BackgroundMode::Transparent);
  CHECK(!h.item("appearance.background.colour")->enabled);
  CHECK(!h.item("appearance.background.opacity")->enabled);
  h.click("appearance.background.mode.semiTransparent");
  CHECK(h.ui().edit_settings().appearance.background_mode ==
        core::settings::BackgroundMode::SemiTransparent);
  CHECK(h.item("appearance.background.colour")->enabled);
  CHECK(h.item("appearance.background.opacity")->enabled);

  // Clicking the left end of the corner-radius slider sets its minimum; a
  // drag to the right end sets its maximum.
  h.click("appearance.advanced");
  const ui::Rect slider = h.bounds("appearance.layout.cornerRadius");
  h.click_at(slider.x, slider.y + slider.height / 2);
  CHECK_EQ(h.ui().edit_settings().appearance.corner_radius, 0);
  h.ui().mouse_down(slider.x + 20, slider.y + slider.height / 2);
  h.ui().mouse_move(slider.x + slider.width, slider.y + slider.height / 2);
  h.ui().mouse_up(slider.x + slider.width, slider.y + slider.height / 2);
  h.build();
  CHECK_EQ(h.ui().edit_settings().appearance.corner_radius, 120);
  CHECK(h.rec.previews.back().appearance.corner_radius == 120);

  // Apply keeps the window open and persists the edit clone.
  h.click("footer.apply");
  CHECK_EQ(h.rec.apply_count, 1);
  CHECK_EQ(h.rec.close_count, 0);
  CHECK(h.ui().footer_state() == ui::FooterState::Saved);
  CHECK(!h.ui().has_unsaved_changes());
  CHECK(h.has_text("Saved at 12:34:56."));
  CHECK(h.rec.applied.back().appearance.corner_radius == 120);
  CHECK(!h.rec.applied.back().appearance.fixed_size);

  // Border colour follows Show border (the Classic default shows a border).
  CHECK(h.ui().edit_settings().appearance.show_border);
  CHECK(h.item("appearance.layout.border.colour")->enabled);
  h.click("appearance.layout.showBorder");
  CHECK(!h.ui().edit_settings().appearance.show_border);
  CHECK(!h.item("appearance.layout.border.colour")->enabled);
  h.click("footer.ok");
  CHECK_EQ(h.rec.apply_count, 2);
  CHECK_EQ(h.rec.close_count, 1);
  CHECK(h.ui().close_approved());
  CHECK(!h.rec.applied.back().appearance.show_border);
}

TEST_CASE(ui_cancel_restores_the_live_settings_and_closes) {
  Harness h;
  h.show_page(ui::SettingsPage::Appearance);
  h.click("appearance.background.fixedSize");
  CHECK(h.ui().has_unsaved_changes());
  h.click("footer.cancel");
  CHECK_EQ(h.rec.close_count, 1);
  CHECK(h.ui().close_approved());
  CHECK(!h.rec.previews.empty());
  CHECK(h.rec.previews.back().appearance.fixed_size);
  CHECK(h.ui().edit_settings().appearance.fixed_size);
  CHECK_EQ(h.rec.apply_count, 0);
}

TEST_CASE(ui_radio_group_arrows_and_space_keyboard) {
  Harness h;
  h.show_page(ui::SettingsPage::Appearance);
  CHECK(h.item("appearance.background.mode.semiTransparent")->focusable);
  CHECK(!h.item("appearance.background.mode.solid")->focusable);
  // Selecting an option focuses it and moves the single tab stop.
  h.click("appearance.background.mode.solid");
  CHECK(h.ui().edit_settings().appearance.background_mode ==
        core::settings::BackgroundMode::Solid);
  CHECK(h.item("appearance.background.mode.solid")->focused);
  CHECK(h.item("appearance.background.mode.solid")->focusable);
  CHECK(!h.item("appearance.background.mode.semiTransparent")->focusable);
  // Up moves to the previous option (transparent) and selects it.
  h.key(ui::UiKey::Up);
  CHECK(h.ui().edit_settings().appearance.background_mode ==
        core::settings::BackgroundMode::Transparent);
  CHECK(h.ui().focused_id() == "appearance.background.mode.transparent");
  h.key(ui::UiKey::Down);
  CHECK(h.ui().edit_settings().appearance.background_mode ==
        core::settings::BackgroundMode::Solid);

  // Space toggles a check box (show border, on by default in Classic).
  h.click("appearance.advanced");
  {
    const ui::Rect border_toggle = h.bounds("appearance.layout.showBorder");
    CHECK_EQ(h.ui().hit_id_at(border_toggle.x + border_toggle.width / 2,
                              border_toggle.y + border_toggle.height / 2),
             std::string("appearance.layout.showBorder"));
  }
  CHECK(h.ui().edit_settings().appearance.show_border);
  h.click("appearance.layout.showBorder");
  CHECK(!h.ui().edit_settings().appearance.show_border);
  CHECK(h.ui().focused_id() == "appearance.layout.showBorder");
  h.key(ui::UiKey::Space);
  CHECK(h.ui().edit_settings().appearance.show_border);
  CHECK(h.item("appearance.layout.border.colour")->enabled);
  h.key(ui::UiKey::Enter);
  CHECK(!h.ui().edit_settings().appearance.show_border);
  CHECK(!h.item("appearance.layout.border.colour")->enabled);
}

TEST_CASE(ui_slider_keyboard_and_disabled_state) {
  Harness h;
  h.show_page(ui::SettingsPage::Appearance);
  h.click("appearance.advanced");
  h.click("appearance.layout.padding");
  const int original = h.ui().edit_settings().appearance.padding;
  h.key(ui::UiKey::Right);
  CHECK_EQ(h.ui().edit_settings().appearance.padding, original + 1);
  h.key(ui::UiKey::Left);
  CHECK_EQ(h.ui().edit_settings().appearance.padding, original);
  h.key(ui::UiKey::End);
  CHECK_EQ(h.ui().edit_settings().appearance.padding, 160);
  h.key(ui::UiKey::Home);
  CHECK_EQ(h.ui().edit_settings().appearance.padding, 0);
  h.key(ui::UiKey::PageUp);
  CHECK_EQ(h.ui().edit_settings().appearance.padding, 16);
  h.key(ui::UiKey::PageDown);
  CHECK_EQ(h.ui().edit_settings().appearance.padding, 0);
  // The readout shows the current value with its suffix.
  CHECK(h.has_text("0 px"));
}

TEST_CASE(ui_color_swatch_accepts_direct_values_and_ignores_bad_ones) {
  Harness h;
  h.show_page(ui::SettingsPage::Appearance);
  h.set_color("appearance.clock.colour", "#80ff0000");
  CHECK(h.ui().edit_settings().clock.color == "#80FF0000");
  CHECK(!h.rec.previews.empty());
  CHECK(h.rec.previews.back().clock.color == "#80FF0000");
  const std::size_t preview_count = h.rec.previews.size();
  h.set_color("appearance.clock.colour", "not-a-colour");
  h.set_color("unknown.control", "#FF00FF00");
  CHECK_EQ(h.rec.previews.size(), preview_count);
  CHECK(h.ui().edit_settings().clock.color == "#80FF0000");
  CHECK(h.has_text("#80FF0000"));
}

TEST_CASE(ui_color_dialog_validates_hex_and_saves_recent_colours) {
  Harness h;
  h.show_page(ui::SettingsPage::Appearance);
  h.click("appearance.clock.colour");
  CHECK(h.ui().dialog() == ui::SettingsDialog::Color);
  CHECK(h.ui().focused_id() == "dialog.color.hex");
  CHECK(h.item("dialog.color.hex")->role == ui::AccessibleRole::Edit);
  CHECK(h.item("dialog.color.sv")->role == ui::AccessibleRole::Slider);
  CHECK(h.item("dialog.color.hue")->role == ui::AccessibleRole::Slider);
  CHECK(h.item("dialog.color.alpha")->role == ui::AccessibleRole::Slider);
  CHECK(h.item("dialog.color.ok")->enabled);
  CHECK(h.item("dialog.color.cancel") != nullptr);

  // Clearing the hex field invalidates the dialog until a colour is typed.
  h.key(ui::UiKey::Delete);
  CHECK(!h.item("dialog.color.ok")->enabled);
  CHECK(h.has_text(core::localization::get_string(Language::English, "dialog.color.invalid")));
  h.type("nope");
  CHECK(!h.item("dialog.color.ok")->enabled);
  h.type("#80FF0000");
  CHECK(h.item("dialog.color.ok")->enabled);
  h.click("dialog.color.ok");
  CHECK(h.ui().dialog() == ui::SettingsDialog::None);
  CHECK(h.ui().edit_settings().clock.color == "#80FF0000");
  CHECK(!h.rec.previews.empty());
  CHECK(h.rec.previews.back().clock.color == "#80FF0000");
  CHECK_EQ(h.rec.recent_colors.size(), static_cast<std::size_t>(1));
  CHECK_EQ(h.rec.recent_colors[0], std::string("#80FF0000"));
  CHECK(h.ui().focused_id() == "appearance.clock.colour");
}

TEST_CASE(ui_color_dialog_cancel_and_recent_colours_are_bounded) {
  Harness h;
  h.show_page(ui::SettingsPage::Appearance);
  auto apply_color = [&](const std::string& hex) {
    h.click("appearance.clock.colour");
    CHECK(h.ui().dialog() == ui::SettingsDialog::Color);
    h.key(ui::UiKey::Delete);
    h.type(hex);
    CHECK(h.item("dialog.color.ok")->enabled);
    h.click("dialog.color.ok");
    CHECK(h.ui().dialog() == ui::SettingsDialog::None);
  };
  for (int i = 1; i <= 9; ++i) {
    apply_color("#FF00000" + std::to_string(i));
  }
  CHECK_EQ(h.rec.recent_colors.size(), static_cast<std::size_t>(8));
  CHECK_EQ(h.rec.recent_colors[0], std::string("#FF000009"));
  CHECK_EQ(h.rec.recent_colors[7], std::string("#FF000002"));
  CHECK(h.ui().edit_settings().clock.color == "#FF000009");

  // An existing recent colour moves to the front without duplicating.
  apply_color("#FF000005");
  CHECK_EQ(h.rec.recent_colors.size(), static_cast<std::size_t>(8));
  CHECK_EQ(h.rec.recent_colors[0], std::string("#FF000005"));
  CHECK_EQ(h.rec.recent_colors[1], std::string("#FF000009"));

  // Cancel and Escape drop the edit and leave the recent list alone.
  h.click("appearance.clock.colour");
  h.key(ui::UiKey::Delete);
  h.type("#FF00FF00");
  h.click("dialog.color.cancel");
  CHECK(h.ui().dialog() == ui::SettingsDialog::None);
  CHECK(h.ui().edit_settings().clock.color == "#FF000005");
  CHECK_EQ(h.rec.recent_colors.size(), static_cast<std::size_t>(8));
  CHECK_EQ(h.rec.recent_colors[0], std::string("#FF000005"));
  h.click("appearance.clock.colour");
  h.key(ui::UiKey::Escape);
  CHECK(h.ui().dialog() == ui::SettingsDialog::None);
  CHECK(h.ui().edit_settings().clock.color == "#FF000005");
}

TEST_CASE(ui_color_dialog_square_alpha_keys_and_recent_click) {
  Harness h;
  h.show_page(ui::SettingsPage::Appearance);

  // Saturation/value square: clicking near the top-right turns white into a
  // nearly pure red while keeping the alpha at 255.
  h.click("appearance.clock.colour");
  const ui::Rect sv = h.bounds("dialog.color.sv");
  h.click_at(sv.right() - 2, sv.y + 2);
  CHECK(h.ui().dialog() == ui::SettingsDialog::Color);
  h.click("dialog.color.ok");
  const std::string square_color = h.ui().edit_settings().clock.color;
  CHECK(square_color != "#FFFFFFFF");
  CHECK(square_color.rfind("#FF", 0) == 0);

  // Clicking the left end of the alpha track sets alpha to 0.
  h.click("appearance.clock.colour");
  const ui::Rect alpha = h.bounds("dialog.color.alpha");
  h.click_at(alpha.x, alpha.y + alpha.height / 2);
  h.click("dialog.color.ok");
  const std::string alpha_color = h.ui().edit_settings().clock.color;
  CHECK(alpha_color.rfind("#00", 0) == 0);
  CHECK(alpha_color.size() == 9);
  CHECK(alpha_color.substr(3) == square_color.substr(3));

  // Keyboard alpha control: Home -> 0, two Right steps -> 2.
  h.click("appearance.clock.colour");
  CHECK(h.ui().focus_control("dialog.color.alpha"));
  h.build();
  h.key(ui::UiKey::Left);
  h.key(ui::UiKey::Home);
  h.key(ui::UiKey::Right);
  h.key(ui::UiKey::Right);
  h.click("dialog.color.ok");
  CHECK(h.ui().edit_settings().clock.color.rfind("#02", 0) == 0);

  // Clicking a recent colour updates the dialog and OK commits it.
  CHECK(h.rec.recent_colors.size() >= static_cast<std::size_t>(2));
  const std::string previous = h.rec.recent_colors[1];
  h.click("appearance.clock.colour");
  h.click("dialog.color.recent.1");
  h.click("dialog.color.ok");
  CHECK(h.ui().edit_settings().clock.color == previous);
}

TEST_CASE(ui_preset_combo_applies_a_builtin_preset_and_marks_it_active) {
  Harness h;
  h.show_page(ui::SettingsPage::Appearance);
  CHECK(!h.item("appearance.preset.rename")->enabled);
  CHECK(!h.item("appearance.preset.delete")->enabled);
  h.click("appearance.preset");
  h.key(ui::UiKey::Up);
  h.key(ui::UiKey::Enter);
  const AppSettings& edit = h.ui().edit_settings();
  CHECK(edit.active_preset.has_value());
  if (edit.active_preset.has_value()) {
    CHECK(*edit.active_preset == "Minimal");
  }
  CHECK(edit.appearance.background_mode == core::settings::BackgroundMode::Transparent);
  CHECK_EQ(edit.appearance.corner_radius, 0);
  CHECK(!h.rec.previews.empty());
  CHECK(h.ui().has_unsaved_changes());
}

TEST_CASE(ui_preset_save_rename_delete_and_name_validation) {
  Harness h;
  h.show_page(ui::SettingsPage::Appearance);
  CHECK(h.item("appearance.preset.save")->enabled);

  // Save a new preset: the dialog starts with a suggested unique name.
  h.click("appearance.preset.save");
  CHECK(h.ui().dialog() == ui::SettingsDialog::PresetName);
  CHECK(h.item("dialog.preset.input") != nullptr);
  CHECK(h.item("dialog.preset.ok")->enabled);
  CHECK(h.has_text("Preset name"));
  CHECK(h.has_text("Custom 1"));
  h.type(" Night");
  CHECK(h.has_text("Custom 1 Night"));
  h.key(ui::UiKey::Enter);
  CHECK(h.ui().dialog() == ui::SettingsDialog::None);
  CHECK_EQ(h.ui().edit_settings().presets.size(), 4u);
  CHECK(h.ui().edit_settings().active_preset.has_value());
  if (h.ui().edit_settings().active_preset.has_value()) {
    CHECK(*h.ui().edit_settings().active_preset == "Custom 1 Night");
  }
  CHECK(h.item("appearance.preset.rename")->enabled);
  CHECK(h.item("appearance.preset.delete")->enabled);

  // Rename the custom preset after trimming the suffix with Backspace.
  h.click("appearance.preset.rename");
  CHECK(h.ui().dialog() == ui::SettingsDialog::PresetName);
  CHECK(h.has_text("Rename preset"));
  for (int i = 0; i < 6; ++i) {
    h.key(ui::UiKey::Backspace);
  }
  CHECK(h.has_text("Custom 1"));
  h.type("A");
  h.key(ui::UiKey::Enter);
  CHECK(h.ui().dialog() == ui::SettingsDialog::None);
  bool renamed = false;
  for (const auto& preset : h.ui().edit_settings().presets) {
    if (preset.name == "Custom 1A") {
      renamed = true;
    }
  }
  CHECK(renamed);
  CHECK(h.ui().edit_settings().active_preset.has_value());
  if (h.ui().edit_settings().active_preset.has_value()) {
    CHECK(*h.ui().edit_settings().active_preset == "Custom 1A");
  }

  // Delete it through the confirm dialog.
  h.click("appearance.preset.delete");
  CHECK(h.ui().dialog() == ui::SettingsDialog::ConfirmRemovePreset);
  CHECK(h.has_text("Remove preset"));
  CHECK(h.has_text_containing("Custom 1A"));
  h.click("dialog.confirm.ok");
  CHECK(h.ui().dialog() == ui::SettingsDialog::None);
  CHECK_EQ(h.ui().edit_settings().presets.size(), 3u);
  CHECK(!h.ui().edit_settings().active_preset.has_value());

  // Name validation: empty and built-in names keep OK disabled; Escape
  // cancels without adding a preset.
  h.click("appearance.preset.save");
  CHECK(h.ui().dialog() == ui::SettingsDialog::PresetName);
  for (int i = 0; i < 8; ++i) {
    h.key(ui::UiKey::Backspace);
  }
  CHECK(!h.item("dialog.preset.ok")->enabled);
  CHECK(h.has_text_containing("Enter a name that is not empty"));
  h.key(ui::UiKey::Enter);
  CHECK(h.ui().dialog() == ui::SettingsDialog::PresetName);
  h.type("Minimal");
  CHECK(!h.item("dialog.preset.ok")->enabled);
  h.type("X");
  CHECK(h.item("dialog.preset.ok")->enabled);
  h.key(ui::UiKey::Escape);
  CHECK(h.ui().dialog() == ui::SettingsDialog::None);
  CHECK_EQ(h.ui().edit_settings().presets.size(), 3u);
}

TEST_CASE(ui_default_settings_button_resets_appearance_but_keeps_custom_presets) {
  Harness h;
  h.show_page(ui::SettingsPage::Appearance);
  h.click("appearance.preset");
  h.key(ui::UiKey::Up);
  h.key(ui::UiKey::Enter);
  CHECK(h.ui().edit_settings().active_preset.has_value());
  // Save a custom preset, then change a value and press Default settings.
  h.click("appearance.preset.save");
  h.key(ui::UiKey::Enter);
  CHECK_EQ(h.ui().edit_settings().presets.size(), 4u);
  h.click("appearance.advanced");
  h.click("appearance.layout.cornerRadius");
  h.key(ui::UiKey::End);
  CHECK_EQ(h.ui().edit_settings().appearance.corner_radius, 120);
  h.click("appearance.preset.default");
  CHECK_EQ(h.ui().edit_settings().appearance.corner_radius, 18);
  CHECK_EQ(h.ui().edit_settings().presets.size(), 4u);
  CHECK(h.ui().edit_settings().active_preset.has_value());
  if (h.ui().edit_settings().active_preset.has_value()) {
    CHECK(*h.ui().edit_settings().active_preset == "Classic");
  }
}

TEST_CASE(ui_unsaved_changes_dialog_save_discard_and_back) {
  Harness h;
  h.show_page(ui::SettingsPage::Appearance);
  h.click("appearance.background.fixedSize");
  h.close_request();
  CHECK(h.ui().dialog() == ui::SettingsDialog::UnsavedChanges);
  CHECK(h.item("dialog.unsaved.save") != nullptr);
  CHECK(h.item("dialog.unsaved.discard") != nullptr);
  CHECK(h.item("dialog.unsaved.back") != nullptr);
  CHECK(h.item("dialog.unsaved.save")->name == "Save changes");
  CHECK(h.item("dialog.unsaved.discard")->name == "Close without saving");
  CHECK(h.item("dialog.unsaved.back")->name == "Back to settings");
  h.key(ui::UiKey::Tab);
  h.key(ui::UiKey::Tab);
  h.key(ui::UiKey::Tab);
  h.click("dialog.unsaved.back");
  CHECK(h.ui().dialog() == ui::SettingsDialog::None);
  CHECK_EQ(h.rec.close_count, 0);
  CHECK(h.ui().has_unsaved_changes());

  // Escape on the close prompt acts as Back to settings.
  h.close_request();
  CHECK(h.ui().dialog() == ui::SettingsDialog::UnsavedChanges);
  h.key(ui::UiKey::Escape);
  CHECK(h.ui().dialog() == ui::SettingsDialog::None);
  CHECK_EQ(h.rec.close_count, 0);

  // Close without saving drops the preview and closes.
  h.close_request();
  h.click("dialog.unsaved.discard");
  CHECK(h.ui().dialog() == ui::SettingsDialog::None);
  CHECK_EQ(h.rec.close_count, 1);
  CHECK(h.ui().close_approved());
  CHECK(h.ui().edit_settings().appearance.fixed_size);
  CHECK(h.rec.previews.back().appearance.fixed_size);
  CHECK_EQ(h.rec.apply_count, 0);

  // Save changes applies and closes.
  Harness save_harness;
  save_harness.show_page(ui::SettingsPage::Appearance);
  save_harness.click("appearance.background.fixedSize");
  save_harness.close_request();
  save_harness.click("dialog.unsaved.save");
  CHECK_EQ(save_harness.rec.apply_count, 1);
  CHECK_EQ(save_harness.rec.close_count, 1);
  CHECK(save_harness.ui().close_approved());
  CHECK(!save_harness.rec.applied.back().appearance.fixed_size);

  // Closing without edits closes immediately and restores the live settings.
  Harness clean;
  clean.close_request();
  CHECK(clean.ui().dialog() == ui::SettingsDialog::None);
  CHECK_EQ(clean.rec.close_count, 1);
  CHECK(clean.ui().close_approved());
  CHECK(!clean.rec.previews.empty());
  CHECK(clean.rec.previews.back().appearance.fixed_size);
}

TEST_CASE(ui_save_failure_is_shown_and_never_reported_as_saved) {
  Harness h;
  h.rec.apply_result = false;
  h.show_page(ui::SettingsPage::Appearance);
  h.click("appearance.background.fixedSize");
  h.click("footer.ok");
  CHECK_EQ(h.rec.apply_count, 1);
  CHECK_EQ(h.rec.close_count, 0);
  CHECK(h.ui().footer_state() == ui::FooterState::SaveFailed);
  CHECK(!h.has_text("Saved at 12:34:56."));
  CHECK(h.has_text("Could not save the settings. The changes are in memory only."));
  CHECK(h.ui().has_unsaved_changes());
  CHECK(!h.ui().close_approved());
  h.rec.apply_result = true;
  h.click("footer.apply");
  CHECK(h.ui().footer_state() == ui::FooterState::Saved);
  CHECK(!h.ui().has_unsaved_changes());
}

TEST_CASE(ui_small_window_scrolls_the_page_with_the_wheel) {
  Harness h(Language::English, 96, 1040, 640);
  h.show_page(ui::SettingsPage::Appearance);
  CHECK(h.max_scroll() > 0);
  CHECK_EQ(h.scroll_y(), 0);
  h.wheel(-3, 500, 300);
  CHECK(h.scroll_y() > 0);
  const int scrolled = h.scroll_y();
  h.wheel(1, 500, 300);
  CHECK(h.scroll_y() < scrolled);
  h.wheel(1, 500, 300);
  h.wheel(1, 500, 300);
  CHECK_EQ(h.scroll_y(), 0);
  h.wheel(-50, 500, 300);
  CHECK_EQ(h.scroll_y(), h.max_scroll());
  // The nav column is outside the page host, so wheeling over it does nothing.
  const int bottom = h.scroll_y();
  h.wheel(1, 40, 300);
  CHECK_EQ(h.scroll_y(), bottom);
  // Switching pages resets the scroll position.
  h.click("nav.clock");
  CHECK(h.ui().page() == ui::SettingsPage::General);
  CHECK_EQ(h.scroll_y(), 0);
}

TEST_CASE(ui_font_combo_loads_installed_fonts_lazily_and_selects_one) {
  Harness h;
  h.show_page(ui::SettingsPage::Appearance);
  CHECK_EQ(h.rec.fonts_calls, 0);
  h.click("appearance.clock.font");
  CHECK_EQ(h.rec.fonts_calls, 1);
  h.key(ui::UiKey::Down);
  h.key(ui::UiKey::Enter);
  CHECK(h.ui().edit_settings().clock.font_family == "Arial");
  CHECK(h.rec.previews.back().clock.font_family == "Arial");
  // A second font combo reuses the loaded list.
  h.click("appearance.text.section.persian");
  h.click("appearance.persian.font");
  CHECK_EQ(h.rec.fonts_calls, 1);
  h.key(ui::UiKey::Down);
  h.key(ui::UiKey::Enter);
  CHECK(h.ui().edit_settings().dates.persian.font_family != "Segoe UI");
  CHECK_EQ(h.rec.fonts_calls, 1);
}

TEST_CASE(ui_weight_combo_keeps_custom_weight_and_localizes_captions) {
  Harness h;
  h.show_page(ui::SettingsPage::Appearance);
  h.click("appearance.clock.weight");
  h.key(ui::UiKey::Up);
  h.key(ui::UiKey::Enter);
  CHECK(h.ui().edit_settings().clock.font_weight == 600);
  CHECK(h.rec.previews.back().clock.font_weight == 600);
  Harness persian(Language::Persian);
  persian.show_page(ui::SettingsPage::Appearance);
  persian.click("appearance.clock.weight");
  CHECK(persian.has_text("نیمه‌ضخیم (600)"));
}

TEST_CASE(ui_weight_combo_offers_true_weights_100_to_900) {
  Harness h;
  h.show_page(ui::SettingsPage::Appearance);
  h.click("appearance.clock.weight");
  for (const char* caption :
       {"Thin (100)", "Extra-light (200)", "Light (300)", "Regular (400)", "Medium (500)",
        "Semi-bold (600)", "Bold (700)", "Extra-bold (800)", "Black (900)"}) {
    CHECK(h.has_text(caption));
  }
  h.key(ui::UiKey::Home);
  h.key(ui::UiKey::Enter);
  CHECK_EQ(h.ui().edit_settings().clock.font_weight, 100);
  CHECK_EQ(h.rec.previews.back().clock.font_weight, 100);
  h.click("appearance.clock.weight");
  h.key(ui::UiKey::End);
  h.key(ui::UiKey::Enter);
  CHECK_EQ(h.ui().edit_settings().clock.font_weight, 900);
  CHECK_EQ(h.rec.previews.back().clock.font_weight, 900);

  Harness persian(Language::Persian);
  persian.show_page(ui::SettingsPage::Appearance);
  persian.click("appearance.clock.weight");
  CHECK(persian.has_text("نیمه‌ضخیم (600)"));
  CHECK(persian.has_text("سیاه (900)"));
  CHECK(persian.has_text("باریک (100)"));
}

TEST_CASE(ui_external_window_and_position_sync_keep_the_edit_coherent) {
  Harness h;
  h.show_page(ui::SettingsPage::Appearance);
  h.click("appearance.background.fixedSize");
  CHECK(h.ui().has_unsaved_changes());
  AppSettings live = core::settings::create_default_settings();
  live.window.click_through = true;
  live.window.position_locked = true;
  h.sync_window(live);
  CHECK(h.ui().edit_settings().window.click_through);
  CHECK(h.ui().edit_settings().window.position_locked);
  CHECK(h.ui().has_unsaved_changes());  // existing edits survive the sync
  h.click("footer.apply");
  CHECK(h.rec.applied.back().window.click_through);
  CHECK(h.rec.applied.back().window.position_locked);
  CHECK(!h.rec.applied.back().appearance.fixed_size);

  Harness fresh;
  fresh.sync_window(live);
  CHECK(!fresh.ui().has_unsaved_changes());
  fresh.sync_position(live);
  CHECK(!fresh.ui().has_unsaved_changes());

  Harness general;
  AppSettings positioned = core::settings::create_default_settings();
  positioned.monitor.x = 120;
  positioned.monitor.y = 240;
  positioned.monitor.target_friendly_name = "DELL U2720Q";
  general.sync_position(positioned);
  CHECK(general.has_text_containing("X = 120, Y = 240"));
  CHECK(general.has_text_containing("DELL U2720Q"));
  CHECK(!general.ui().has_unsaved_changes());
}

TEST_CASE(ui_reveal_button_and_completed_pages) {
  Harness h;
  h.click("general.showClockNow");
  CHECK_EQ(h.rec.reveal_count, 1);
  h.show_page(ui::SettingsPage::Shortcuts);
  CHECK(h.has_text("Shortcuts"));
  CHECK(h.item("shortcuts.showHide") != nullptr);
  CHECK(h.item("shortcuts.toggleClickThrough") != nullptr);
  CHECK(h.item("shortcuts.openSettings") != nullptr);
  CHECK(h.ui().focused_id() == "nav.system");
  h.show_page(ui::SettingsPage::About);
  CHECK(h.has_text("Desktop Clock"));
  CHECK(h.item("about.restore") != nullptr);
  CHECK(h.item("about.openLog") != nullptr);
}

TEST_CASE(ui_every_page_builds_in_both_languages_and_scales) {
  for (const Language language : {Language::English, Language::Persian}) {
    for (const int dpi : {96, 144}) {
      Harness h(language, dpi, 1040, 640);
      for (int page = 0; page < ui::kSettingsPageCount; ++page) {
        h.show_page(static_cast<ui::SettingsPage>(page));
        CHECK(h.item("footer.ok") != nullptr);
        CHECK(h.item("footer.cancel") != nullptr);
        int focusables = 0;
        for (const ui::AccessibleItem& entry : h.ui().accessible_items()) {
          CHECK(!entry.name.empty());
          if (entry.focusable) {
            ++focusables;
          }
        }
        CHECK(focusables > 0);
      }
    }
  }
}

TEST_CASE(ui_high_contrast_uses_the_system_palette) {
  Harness h;
  h.ui().set_high_contrast_colors(ui::HighContrastColors{0xFF000000, 0xFF0000FF, 0xFF00FF00,
                                                         0xFFFF0000, 0xFF101010, 0xFF00FF00,
                                                         0xFF808080, 0xFF00FFFF});
  h.ui().set_high_contrast(true);
  h.build();
  CHECK(!h.ui().scene().commands().empty());
  if (!h.ui().scene().commands().empty()) {
    const ui::SceneCommand& background = h.ui().scene().commands().front();
    CHECK(background.type == ui::SceneCommandType::FillRect);
    CHECK_EQ(background.color, 0xFF000000u);
  }
  const ui::SceneCommand* heading = h.find_text("Clock");
  CHECK(heading != nullptr);
  if (heading != nullptr) {
    CHECK_EQ(heading->color, 0xFF0000FFu);
  }
  h.ui().set_high_contrast(false);
  h.build();
  const ui::SceneCommand* normal_heading = h.find_text("Clock");
  CHECK(normal_heading != nullptr);
  if (normal_heading != nullptr) {
    CHECK_EQ(normal_heading->color, 0xFFEBECEFu);
  }
}

TEST_CASE(ui_escape_and_ctrl_s_shortcuts) {
  Harness h;
  h.show_page(ui::SettingsPage::Appearance);
  h.click("appearance.background.fixedSize");
  h.key(ui::UiKey::S, true);
  CHECK_EQ(h.rec.apply_count, 1);
  CHECK_EQ(h.rec.close_count, 0);
  CHECK(h.ui().footer_state() == ui::FooterState::Saved);
  CHECK(!h.ui().has_unsaved_changes());
  CHECK(h.ui().dialog() == ui::SettingsDialog::None);
  h.key(ui::UiKey::Escape);
  CHECK_EQ(h.rec.close_count, 1);
  CHECK(h.ui().close_approved());
}

TEST_CASE(ui_datetime_page_shows_today_and_edits_time_and_dates) {
  Harness h;
  h.show_page(ui::SettingsPage::DateTime);
  CHECK(h.has_text("Date"));
  const AppSettings& initial = h.ui().edit_settings();
  const std::string expected_today =
      core::formatting::format_persian_date(h.rec.now, initial.dates.persian) + "  /  " +
      core::formatting::format_gregorian_date(h.rec.now, initial.dates.gregorian);
  CHECK(h.has_text_containing(expected_today));
  // Long date-format captions widen the combo instead of being cut off.
  {
    ui::ApproximateTextMeasurer measurer;
    int widest_persian = 0;
    for (const core::settings::PersianDateFormat value :
         {core::settings::PersianDateFormat::WeekdayDayMonthYear,
          core::settings::PersianDateFormat::DayMonthYear,
          core::settings::PersianDateFormat::DayMonth,
          core::settings::PersianDateFormat::Numeric}) {
      widest_persian =
          std::max(widest_persian,
                   measurer.measure(core::formatting::describe(value, Language::English),
                                    ui::body_font(), 96, 0, false)
                       .width);
    }
    int widest_gregorian = 0;
    for (const core::settings::GregorianDateFormat value :
         {core::settings::GregorianDateFormat::WeekdayMonthDayYear,
          core::settings::GregorianDateFormat::MonthDayYear,
          core::settings::GregorianDateFormat::DayMonthWeekday,
          core::settings::GregorianDateFormat::DayMonth,
          core::settings::GregorianDateFormat::Numeric,
          core::settings::GregorianDateFormat::Iso}) {
      widest_gregorian =
          std::max(widest_gregorian,
                   measurer.measure(core::formatting::describe(value, Language::English),
                                    ui::body_font(), 96, 0, false)
                       .width);
    }
    const int inner = 498;
    const int gap = 12;
    const int label_natural = measurer.measure(
        core::localization::get_string(Language::English, "persian.format"), ui::body_font(), 96,
        0, false)
                                  .width;
    const int label_preferred = std::clamp(label_natural, 44, std::max(44, inner / 2));
    const int max_control = std::max(140, inner - gap - label_preferred);
    CHECK_EQ(h.bounds("datetime.persian.format").width,
             std::min(std::max(190, widest_persian + 44), max_control));
    CHECK_EQ(h.bounds("datetime.gregorian.format").width,
             std::min(std::max(190, widest_gregorian + 44), max_control));
    CHECK(h.bounds("datetime.persian.format").width > 320);
    CHECK(h.bounds("datetime.gregorian.format").width > 320);
  }

  CHECK(h.item("datetime.format") != nullptr);
  CHECK(h.item("datetime.showSeconds") != nullptr);
  CHECK(h.item("datetime.colonBlink") != nullptr);
  CHECK(h.item("datetime.clockDigits") == nullptr);
  CHECK(h.item("datetime.digits.latin") != nullptr);
  CHECK(!h.item("datetime.designator.persian")->enabled);
  CHECK(h.item("datetime.persian.language.latin")->enabled);

  // 24-hour to 12-hour enables the AM/PM marker options.
  h.click("datetime.format");
  h.key(ui::UiKey::Down);
  h.key(ui::UiKey::Enter);
  CHECK(!h.ui().edit_settings().clock.use_24_hour);
  CHECK(h.item("datetime.designator.persian")->enabled);
  h.click("datetime.designator.persian");
  CHECK(h.ui().edit_settings().clock.designator == core::settings::TimeDesignatorMode::Persian);
  CHECK(!h.rec.previews.empty());
  CHECK(h.rec.previews.back().clock.designator ==
        core::settings::TimeDesignatorMode::Persian);

  h.click("datetime.showSeconds");
  CHECK(!h.ui().edit_settings().clock.show_seconds);
  h.click("datetime.colonBlink");
  CHECK(h.ui().edit_settings().clock.colon_blink);

  // Persian date settings: visibility gates the format and digit controls.
  h.click("datetime.persian.show");
  CHECK(!h.ui().edit_settings().dates.persian.visible);
  CHECK(!h.item("datetime.persian.format")->enabled);
  CHECK(!h.item("datetime.persian.language.latin")->enabled);
  h.click("datetime.persian.show");
  CHECK(h.ui().edit_settings().dates.persian.visible);
  h.click("datetime.persian.format");
  h.key(ui::UiKey::Down);
  h.key(ui::UiKey::Enter);
  CHECK(h.ui().edit_settings().dates.persian.format ==
        core::settings::PersianDateFormat::DayMonthYear);
  h.click("datetime.persian.language.latin");
  CHECK(h.ui().edit_settings().dates.persian.numerals ==
        core::formatting::NumeralSystem::Latin);

  // Gregorian date settings and line order.
  CHECK(h.item("datetime.gregorian.format")->enabled);
  h.click("datetime.gregorian.format");
  h.key(ui::UiKey::Down);
  h.key(ui::UiKey::Enter);
  CHECK(h.ui().edit_settings().dates.gregorian.format ==
        core::settings::GregorianDateFormat::MonthDayYear);
  h.click("datetime.gregorian.show");
  CHECK(!h.ui().edit_settings().dates.gregorian.visible);
  CHECK(!h.item("datetime.gregorian.format")->enabled);
  h.click("datetime.order");
  h.key(ui::UiKey::Down);
  h.key(ui::UiKey::Enter);
  CHECK(h.ui().edit_settings().dates.order == core::settings::StackOrder::PersianFirst);
  const AppSettings& edited = h.ui().edit_settings();
  const std::string updated_today =
      core::formatting::format_persian_date(h.rec.now, edited.dates.persian) + "  /  " +
      core::formatting::format_gregorian_date(h.rec.now, edited.dates.gregorian);
  CHECK(h.has_text_containing(updated_today));
}

TEST_CASE(ui_displays_page_lists_monitors_and_edits_placement) {
  Harness h;
  h.show_page(ui::SettingsPage::Displays);
  CHECK(h.has_text("Displays"));
  CHECK(h.has_text_containing("DELL U2720Q"));
  CHECK(h.has_text_containing("LG UltraGear"));
  CHECK(h.has_text_containing("3840×2160"));
  CHECK(h.has_text_containing("2560×1440"));
  CHECK(h.has_text_containing("150%"));
  CHECK(h.has_text_containing("hardware identity"));
  CHECK(h.has_text("Remember position (recommended)"));
  CHECK(!h.item("displays.moveDefault")->enabled);
  CHECK(!h.item("displays.forgetSaved")->enabled);

  // Picking the secondary display stores it as the specific target.
  h.click("displays.placeOn");
  h.key(ui::UiKey::Down);
  h.key(ui::UiKey::Down);
  h.key(ui::UiKey::Down);
  h.key(ui::UiKey::Enter);
  CHECK(h.ui().edit_settings().monitor.target == core::settings::MonitorTarget::Specific);
  CHECK_EQ(h.ui().edit_settings().monitor.target_device_name,
           std::optional<std::string>("\\\\.\\DISPLAY2"));
  CHECK_EQ(h.ui().edit_settings().monitor.target_friendly_name,
           std::optional<std::string>("LG UltraGear"));
  CHECK(h.ui().position_edited());
  CHECK(h.has_text_containing("(used now)"));
  CHECK(h.item("displays.forgetSaved")->enabled);
  CHECK(!h.item("displays.moveDefault")->enabled);

  h.click("displays.forgetSaved");
  CHECK(h.ui().edit_settings().monitor.target == core::settings::MonitorTarget::Automatic);
  CHECK(!h.ui().edit_settings().monitor.target_device_name.has_value());
  CHECK(!h.ui().edit_settings().monitor.x.has_value());
  CHECK(!h.item("displays.forgetSaved")->enabled);

  // Primary display choice.
  h.click("displays.placeOn");
  h.key(ui::UiKey::Down);
  h.key(ui::UiKey::Enter);
  CHECK(h.ui().edit_settings().monitor.target == core::settings::MonitorTarget::Primary);
  CHECK(h.item("displays.forgetSaved")->enabled);

  // Margins clamp to their range through the slider.
  const ui::Rect margin = h.bounds("displays.marginRight");
  h.click_at(margin.x, margin.y + margin.height / 2);
  CHECK_EQ(h.ui().edit_settings().monitor.default_margin_right, core::settings::kMinMargin);
  h.click("displays.marginRight");
  h.key(ui::UiKey::End);
  CHECK_EQ(h.ui().edit_settings().monitor.default_margin_right, core::settings::kMaxMargin);
  h.click("displays.marginTop");
  h.key(ui::UiKey::Home);
  CHECK_EQ(h.ui().edit_settings().monitor.default_margin_top, core::settings::kMinMargin);

  CHECK(h.ui().edit_settings().monitor.keep_on_screen);
  h.click("displays.keepOnScreen");
  CHECK(!h.ui().edit_settings().monitor.keep_on_screen);
}

TEST_CASE(ui_displays_page_follows_renumbered_saved_display) {
  Harness h(Language::English, 96, 1000, 4000, [](AppSettings& live) {
    live.monitor.target = core::settings::MonitorTarget::Specific;
    live.monitor.target_device_name = "\\\\.\\DISPLAY9";
    live.monitor.target_friendly_name = "LG UltraGear";
  });
  h.rec.canonical_from = "\\\\.\\DISPLAY9";
  h.rec.canonical_to = "\\\\.\\DISPLAY2";
  h.show_page(ui::SettingsPage::Displays);

  bool lg_used_now = false;
  bool dell_used_now = false;
  bool lg_combo_caption = false;
  for (const ui::SceneCommand& command : h.ui().scene().commands()) {
    if (command.type != ui::SceneCommandType::Text) {
      continue;
    }
    if (command.text.find("LG UltraGear") != std::string::npos) {
      if (command.text.find("(used now)") != std::string::npos) {
        lg_used_now = true;
      } else if (command.text.find("2560×1440") != std::string::npos) {
        lg_combo_caption = true;
      }
    }
    if (command.text.find("DELL U2720Q") != std::string::npos &&
        command.text.find("(used now)") != std::string::npos) {
      dell_used_now = true;
    }
  }
  CHECK(lg_used_now);
  CHECK(!dell_used_now);
  CHECK(lg_combo_caption);

  // Viewing the page does not rewrite the saved device name in settings.
  CHECK_EQ(h.ui().edit_settings().monitor.target_device_name,
           std::optional<std::string>("\\\\.\\DISPLAY9"));
}

TEST_CASE(ui_behaviour_page_manages_the_process_list) {
  Harness h;
  h.rec.processes = {"explorer", "[System Process]", "vlc", "chrome"};
  h.show_page(ui::SettingsPage::Behaviour);
  CHECK(h.has_text("Behaviour"));
  CHECK(!h.item("behaviour.entry")->enabled);
  CHECK(!h.item("behaviour.add")->enabled);
  CHECK(!h.item("behaviour.remove")->enabled);
  CHECK(!h.item("behaviour.wait")->enabled);
  CHECK(h.has_text_containing("explorer, vlc, chrome"));
  CHECK(!h.has_text_containing("[System Process]"));

  h.click("behaviour.autoHide");
  CHECK(h.ui().edit_settings().window.auto_hide_enabled);
  CHECK(h.item("behaviour.entry")->enabled);
  CHECK(h.item("behaviour.wait")->enabled);

  h.click("behaviour.entry");
  h.type("VLC");
  CHECK(h.item("behaviour.add")->enabled);
  h.click("behaviour.add");
  CHECK_EQ(h.ui().edit_settings().window.hidden_for_processes.size(), static_cast<std::size_t>(1));
  CHECK_EQ(h.ui().edit_settings().window.hidden_for_processes[0], std::string("VLC"));
  CHECK(h.rec.previews.back().window.hidden_for_processes.size() == static_cast<std::size_t>(1));
  CHECK(h.item("behaviour.remove")->enabled);

  // Duplicates are rejected ignoring case; names are trimmed before adding.
  h.click("behaviour.entry");
  h.type("vlc");
  CHECK(!h.item("behaviour.add")->enabled);
  for (int i = 0; i < 3; ++i) {
    h.key(ui::UiKey::Backspace);
  }
  h.type(" chrome ");
  CHECK(h.item("behaviour.add")->enabled);
  h.key(ui::UiKey::Enter);
  CHECK_EQ(h.ui().edit_settings().window.hidden_for_processes.size(), static_cast<std::size_t>(2));
  CHECK_EQ(h.ui().edit_settings().window.hidden_for_processes[1], std::string("chrome"));

  // Selecting a row with the pointer and removing it, then clearing the list.
  const ui::Rect list = h.bounds("behaviour.list");
  h.click_at(list.x + 10, list.y + 8);
  h.click("behaviour.remove");
  CHECK_EQ(h.ui().edit_settings().window.hidden_for_processes.size(), static_cast<std::size_t>(1));
  CHECK_EQ(h.ui().edit_settings().window.hidden_for_processes[0], std::string("chrome"));
  h.click("behaviour.list");
  h.key(ui::UiKey::End);
  h.click("behaviour.remove");
  CHECK(h.ui().edit_settings().window.hidden_for_processes.empty());
  CHECK(!h.item("behaviour.remove")->enabled);

  h.click("behaviour.wait");
  h.key(ui::UiKey::End);
  CHECK_EQ(h.ui().edit_settings().window.auto_hide_delay_seconds,
           core::settings::kMaxAutoHideDelaySeconds);
  h.click("behaviour.autoHide");
  CHECK(!h.ui().edit_settings().window.auto_hide_enabled);
  CHECK(!h.item("behaviour.entry")->enabled);
  CHECK(h.ui().edit_settings().window.hidden_for_processes.empty());
}

TEST_CASE(ui_shortcuts_page_captures_keys_and_reports_warnings) {
  using core::input::kModAlt;
  using core::input::kModControl;
  using core::input::kModShift;
  Harness h;
  h.show_page(ui::SettingsPage::Shortcuts);
  CHECK(h.has_text("Shortcuts"));
  h.click("shortcuts.showHide");
  CHECK(h.ui().focused_id() == "shortcuts.showHide");

  CHECK(h.ui().hotkey_key_down(0x41, kModControl | kModShift, false, true));
  h.build();
  CHECK_EQ(h.ui().edit_settings().hotkeys.show_hide.virtual_key, 0x41);
  CHECK_EQ(h.ui().edit_settings().hotkeys.show_hide.modifiers, kModControl | kModShift);
  CHECK_EQ(h.ui().edit_settings().hotkeys.show_hide.display,
           std::optional<std::string>("Ctrl+Shift+A"));
  CHECK(h.ui().edit_settings().hotkeys.show_hide.enabled);
  CHECK(h.has_text("Ctrl+Shift+A"));
  CHECK(!h.rec.previews.empty());

  // A modifier alone shows the pending marker and restores on release.
  CHECK(h.ui().hotkey_key_down(0x11, kModControl, true, true));
  h.build();
  CHECK(h.has_text("…"));
  CHECK(h.ui().hotkey_key_up(0x11, 0, false));
  h.build();
  CHECK(!h.has_text("…"));
  CHECK(h.has_text("Ctrl+Shift+A"));

  // A combination owned by another application warns.
  h.rec.hotkey_available = false;
  CHECK(h.ui().hotkey_key_down(0x42, kModControl, false, true));
  h.build();
  CHECK(!h.rec.hotkey_probes.empty());
  CHECK(h.has_text(core::localization::get_string(Language::English,
                                                  "shortcuts.warning.taken")));

  // The same combination as another Desktop Clock shortcut warns as own.
  h.rec.hotkey_available = true;
  h.click("shortcuts.toggleClickThrough");
  CHECK(h.ui().hotkey_key_down(0x42, kModControl, false, true));
  h.build();
  CHECK(h.has_text(
      core::localization::get_string(Language::English, "shortcuts.warning.own")));

  // An unusable modifier set and a reserved key warn, but still record.
  h.click("shortcuts.openSettings");
  CHECK(h.ui().hotkey_key_down(0x43, kModAlt, false, true));
  h.build();
  CHECK(h.has_text(
      core::localization::get_string(Language::English, "shortcuts.warning.modifier")));
  CHECK(h.ui().hotkey_key_down(0x0D, kModControl, false, true));
  h.build();
  CHECK(h.has_text(core::localization::get_string(Language::English,
                                                  "shortcuts.warning.key")));

  // Escape clears the binding without closing Settings; Tab leaves the box.
  CHECK(h.ui().hotkey_key_down(0x1B, 0, false, false));
  h.build();
  CHECK(h.ui().edit_settings().hotkeys.open_settings.is_empty());
  CHECK(!h.ui().edit_settings().hotkeys.open_settings.enabled);
  CHECK(h.ui().dialog() == ui::SettingsDialog::None);
  CHECK_EQ(h.rec.close_count, 0);
  CHECK(!h.ui().hotkey_key_down(0x09, 0, false, false));
  h.key(ui::UiKey::Tab);
  CHECK(h.ui().focused_id() != "shortcuts.openSettings");

  h.click("shortcuts.showHide");
  CHECK(h.ui().hotkey_key_down(0x08, 0, false, false));
  h.build();
  CHECK(h.ui().edit_settings().hotkeys.show_hide.is_empty());
  CHECK(h.ui().hotkey_key_down(0x2E, 0, false, false));
  h.build();
  CHECK(h.ui().edit_settings().hotkeys.show_hide.is_empty());

  // Settings language shows the same warnings in Persian.
  Harness persian(Language::Persian);
  persian.show_page(ui::SettingsPage::Shortcuts);
  CHECK(persian.has_text(core::localization::get_string(
      Language::Persian, "shortcuts.hint")));
}

TEST_CASE(ui_startup_page_shows_mode_registration_and_transfer) {
  Harness h;
  h.show_page(ui::SettingsPage::Startup);
  CHECK(h.has_text("Startup"));
  CHECK(h.has_text_containing(h.rec.executable_path));
  CHECK(h.has_text(core::localization::get_string(Language::English, "startup.notRegistered")));
  CHECK(!h.item("startup.delay")->enabled);
  CHECK(h.has_text_containing(h.rec.data_directory));

  h.click("startup.runAtLogin");
  CHECK(h.ui().edit_settings().startup.run_at_windows_startup);
  CHECK(h.item("startup.delay")->enabled);
  h.click("startup.delay");
  h.key(ui::UiKey::End);
  CHECK_EQ(h.ui().edit_settings().startup.startup_delay_seconds,
           core::settings::kMaxStartupDelaySeconds);

  h.rec.startup_registered = true;
  h.build();
  CHECK(h.has_text(core::localization::get_string(Language::English, "startup.registered")));
  h.report_startup(false);
  CHECK(h.has_text_containing("The Windows startup setting could not be changed."));
  CHECK(h.has_text_containing(
      core::localization::get_string(Language::English, "startup.registered")));
  h.report_startup(true);
  CHECK(!h.has_text_containing("could not be changed"));

  h.click("startup.openFolder");
  CHECK_EQ(h.rec.opened_folders.size(), static_cast<std::size_t>(1));
  CHECK_EQ(h.rec.opened_folders[0], h.rec.data_directory);

  Harness portable;
  portable.rec.portable = true;
  portable.show_page(ui::SettingsPage::Startup);
  CHECK(portable.item("startup.runAtLogin") == nullptr);
  CHECK(portable.has_text(core::localization::get_string(Language::English, "startup.portable")));
  CHECK(!portable.item("startup.delay")->enabled);
  CHECK(portable.has_text_containing(portable.rec.data_directory));
  portable.click("startup.openFolder");
  CHECK_EQ(portable.rec.opened_folders.size(), static_cast<std::size_t>(1));
}

TEST_CASE(ui_about_page_restores_defaults_and_opens_the_log_folder) {
  Harness h;
  h.show_page(ui::SettingsPage::About);
  CHECK(h.has_text("Desktop Clock"));
  CHECK(h.has_text_containing("Version "));
  CHECK(h.has_text_containing("Standard mode."));
  CHECK(h.has_text_containing(h.rec.data_directory));
  h.click("about.openLog");
  CHECK_EQ(h.rec.opened_folders.size(), static_cast<std::size_t>(1));
  CHECK_EQ(h.rec.opened_folders[0], h.rec.data_directory);

  h.show_page(ui::SettingsPage::Appearance);
  h.click("appearance.background.fixedSize");
  CHECK(!h.ui().edit_settings().appearance.fixed_size);
  h.click("appearance.preset.save");
  h.key(ui::UiKey::Enter);
  CHECK_EQ(h.ui().edit_settings().presets.size(), static_cast<std::size_t>(4));

  h.show_page(ui::SettingsPage::About);
  h.click("about.restore");
  CHECK(h.ui().dialog() == ui::SettingsDialog::Message);
  CHECK(h.has_text(core::localization::get_string(Language::English, "about.restore.title")));
  CHECK(h.has_text(
      core::localization::get_string(Language::English, "about.restore.confirm")));
  CHECK(h.item("dialog.message.cancel") != nullptr);
  h.click("dialog.message.cancel");
  CHECK(h.ui().dialog() == ui::SettingsDialog::None);
  CHECK(!h.ui().edit_settings().appearance.fixed_size);

  // Escape cancels the message dialog; Enter on the focused OK confirms it.
  h.click("about.restore");
  h.key(ui::UiKey::Escape);
  CHECK(h.ui().dialog() == ui::SettingsDialog::None);
  CHECK(!h.ui().edit_settings().appearance.fixed_size);
  h.click("about.restore");
  h.key(ui::UiKey::Enter);
  CHECK(h.ui().dialog() == ui::SettingsDialog::None);
  CHECK(h.ui().edit_settings().appearance.fixed_size);
  CHECK_EQ(h.ui().edit_settings().appearance.corner_radius, 18);
  CHECK_EQ(h.ui().edit_settings().presets.size(), static_cast<std::size_t>(4));
  CHECK(h.ui().position_edited());
}

TEST_CASE(ui_export_import_and_message_dialogs) {
  test_support::TempDir temp;
  Harness h;
  h.rec.data_directory = temp.path().string();
  h.show_page(ui::SettingsPage::Backup);

  const std::filesystem::path exported = temp.path() / "exported.json";
  h.rec.export_path = exported.string();
  h.click("startup.export");
  CHECK(test_support::file_exists(exported));
  CHECK(h.has_text_containing("Exported to " + exported.string()));

  h.show_page(ui::SettingsPage::Appearance);
  h.click("appearance.background.fixedSize");
  CHECK(!h.ui().edit_settings().appearance.fixed_size);

  h.show_page(ui::SettingsPage::Backup);
  h.rec.import_path = exported.string();
  h.click("startup.import");
  CHECK(h.ui().dialog() == ui::SettingsDialog::Message);
  CHECK(h.has_text(core::localization::get_string(Language::English, "dialog.import.summary")));
  CHECK(h.has_text_containing("Settings imported"));
  h.click("dialog.message.ok");
  CHECK(h.ui().dialog() == ui::SettingsDialog::None);
  CHECK(h.ui().edit_settings().appearance.fixed_size);

  const std::filesystem::path broken = temp.path() / "broken.json";
  test_support::write_file(broken, "not json at all");
  h.rec.import_path = broken.string();
  h.click("startup.import");
  CHECK(h.ui().dialog() == ui::SettingsDialog::Message);
  CHECK(h.has_text(core::localization::get_string(Language::English,
                                                  "dialog.import.failed.title")));
  h.click("dialog.message.ok");

  // Exporting onto a directory fails and reports the reason.
  h.rec.export_path = temp.path().string();
  h.click("startup.export");
  CHECK(h.ui().dialog() == ui::SettingsDialog::Message);
  CHECK(h.has_text(core::localization::get_string(Language::English,
                                                  "dialog.export.failed.title")));
  h.click("dialog.message.ok");

  // Cancelling a chooser changes nothing.
  h.rec.export_path.reset();
  h.rec.import_path.reset();
  h.click("startup.export");
  CHECK(h.ui().dialog() == ui::SettingsDialog::None);
  h.click("startup.import");
  CHECK(h.ui().dialog() == ui::SettingsDialog::None);
}

TEST_CASE(ui_position_edits_survive_sync_and_adopt_on_apply) {
  Harness h;
  h.show_page(ui::SettingsPage::Displays);
  h.click("displays.placeOn");
  h.key(ui::UiKey::Down);
  h.key(ui::UiKey::Enter);
  CHECK(h.ui().edit_settings().monitor.target == core::settings::MonitorTarget::Primary);
  CHECK(h.ui().position_edited());

  AppSettings live = core::settings::create_default_settings();
  live.window.click_through = true;
  live.monitor.target = core::settings::MonitorTarget::Specific;
  live.monitor.target_device_name = "\\\\.\\OTHER";
  live.monitor.target_friendly_name = "DELL U2720Q";
  live.monitor.x = 100;
  live.monitor.y = 200;
  h.sync_window(live);
  CHECK(h.ui().edit_settings().monitor.target == core::settings::MonitorTarget::Primary);
  CHECK(h.ui().position_edited());

  h.click("footer.apply");
  CHECK_EQ(h.rec.position_applied_count, 1);
  CHECK(!h.ui().position_edited());
  h.click("footer.apply");
  CHECK_EQ(h.rec.position_applied_count, 1);

  Harness other;
  other.show_page(ui::SettingsPage::Displays);
  other.sync_position(live);
  CHECK(!other.ui().position_edited());
  CHECK_EQ(other.ui().edit_settings().monitor.x, std::optional<int>(100));
  CHECK_EQ(other.ui().edit_settings().monitor.y, std::optional<int>(200));
  other.show_page(ui::SettingsPage::General);
  CHECK(other.has_text_containing("X = 100, Y = 200"));
  CHECK(other.has_text_containing("DELL U2720Q"));

  Harness cancel;
  cancel.show_page(ui::SettingsPage::Displays);
  cancel.click("displays.placeOn");
  cancel.key(ui::UiKey::Down);
  cancel.key(ui::UiKey::Enter);
  CHECK(cancel.ui().position_edited());
  cancel.click("footer.cancel");
  CHECK(!cancel.ui().position_edited());
  CHECK_EQ(cancel.rec.position_applied_count, 0);
}

TEST_CASE(ui_window_toggle_sync_keeps_displays_preview_until_cancel) {
  Harness h;
  h.show_page(ui::SettingsPage::Displays);
  h.click("displays.placeOn");
  h.key(ui::UiKey::Down);
  h.key(ui::UiKey::Enter);
  CHECK(h.ui().edit_settings().monitor.target == core::settings::MonitorTarget::Primary);
  h.click("displays.keepOnScreen");
  CHECK(!h.ui().edit_settings().monitor.keep_on_screen);
  CHECK(h.ui().position_edited());

  // A clock-menu lock toggle arrives as a single window field change.
  AppSettings live = core::settings::create_default_settings();
  live.window.position_locked = true;
  h.sync_window(live, core::settings::kWindowFieldPositionLocked);
  CHECK(h.ui().edit_settings().window.position_locked);
  // The unapplied Displays edits are still in the edit clone.
  CHECK(h.ui().edit_settings().monitor.target == core::settings::MonitorTarget::Primary);
  CHECK(!h.ui().edit_settings().monitor.keep_on_screen);
  CHECK(h.ui().position_edited());

  // Cancel drops them and keeps only the toggle.
  h.click("footer.cancel");
  CHECK(h.rec.applied.empty());
  CHECK(h.rec.previews.back().monitor.target == core::settings::MonitorTarget::Automatic);
  CHECK(h.rec.previews.back().monitor.keep_on_screen);
  CHECK(h.rec.previews.back().window.position_locked);
  CHECK_EQ(h.rec.close_count, 1);

  // A drag only refreshes x/y and the target device/names; a previewed
  // target choice and margins survive in the edit clone.
  Harness drag;
  drag.show_page(ui::SettingsPage::Displays);
  drag.click("displays.placeOn");
  drag.key(ui::UiKey::Down);
  drag.key(ui::UiKey::Enter);
  CHECK(drag.ui().edit_settings().monitor.target == core::settings::MonitorTarget::Primary);
  AppSettings dragged = core::settings::create_default_settings();
  dragged.monitor.x = 50;
  dragged.monitor.y = 60;
  dragged.monitor.target_device_name = "\\\\.\\DISPLAY1";
  dragged.monitor.target_friendly_name = "DELL U2720Q";
  drag.sync_position(dragged);
  CHECK(drag.ui().edit_settings().monitor.target == core::settings::MonitorTarget::Primary);
  CHECK_EQ(drag.ui().edit_settings().monitor.x, std::optional<int>(50));
  CHECK_EQ(drag.ui().edit_settings().monitor.y, std::optional<int>(60));
  CHECK_EQ(drag.ui().edit_settings().monitor.target_friendly_name,
           std::optional<std::string>("DELL U2720Q"));
  CHECK(!drag.ui().position_edited());
}

TEST_CASE(ui_navigation_fits_the_minimum_window_and_has_five_tabs) {
  Harness compact(Language::English, 96, 870, 480);
  CHECK(compact.has_text("System"));
  for (const char* id : {"nav.clock", "nav.appearance", "nav.date", "nav.window",
                         "nav.system"}) {
    const ui::AccessibleItem* item = compact.item(id);
    CHECK(item != nullptr);
    if (item != nullptr) {
      CHECK(item->bounds.y >= 0);
      CHECK(item->bounds.bottom() <= 480);
      CHECK(item->bounds.height >= 28);
    }
  }
  CHECK(compact.bounds("nav.appearance").y > compact.bounds("nav.clock").y);
  CHECK(compact.bounds("nav.date").y > compact.bounds("nav.appearance").y);
  CHECK(compact.bounds("nav.window").y > compact.bounds("nav.date").y);
  CHECK(compact.bounds("nav.system").y > compact.bounds("nav.window").y);
  CHECK_EQ(compact.bounds("nav.appearance").y - compact.bounds("nav.clock").bottom(), 8);
  CHECK_EQ(compact.bounds("nav.system").y - compact.bounds("nav.window").bottom(), 8);

  Harness persian(Language::Persian, 96, 870, 480);
  CHECK(persian.has_text("سیستم"));
  CHECK_EQ(persian.bounds("nav.clock").x, 870 - 170 + 10);
  CHECK(persian.bounds("nav.system").bottom() <= 480);

  // Keyboard order still reaches every top-level tab.
  Harness h;
  h.show_page(ui::SettingsPage::General);
  std::vector<std::string> visited;
  for (int i = 0; i < 5; ++i) {
    h.key(ui::UiKey::Tab);
    visited.push_back(h.ui().focused_id());
  }
  for (const char* id : {"nav.appearance", "nav.date", "nav.window", "nav.system"}) {
    CHECK(std::find(visited.begin(), visited.end(), id) != visited.end());
  }
}

TEST_CASE(ui_top_tabs_and_subtabs_switch_and_remember_the_last_page) {
  Harness h;
  CHECK(h.ui().page() == ui::SettingsPage::General);
  h.click("nav.window");
  CHECK(h.ui().page() == ui::SettingsPage::Displays);
  CHECK(h.has_text("Window"));
  CHECK(h.has_text("Displays"));
  CHECK(h.item("window.tab.displays") != nullptr);
  CHECK(h.item("window.tab.behaviour") != nullptr);
  h.click("window.tab.behaviour");
  CHECK(h.ui().page() == ui::SettingsPage::Behaviour);
  CHECK(h.ui().focused_id() == "window.tab.behaviour");
  h.click("nav.window");
  CHECK(h.ui().page() == ui::SettingsPage::Behaviour);

  h.click("nav.system");
  CHECK(h.ui().page() == ui::SettingsPage::Startup);
  for (const char* id : {"system.tab.startup", "system.tab.shortcuts", "system.tab.backup",
                         "system.tab.language", "system.tab.about"}) {
    CHECK(h.item(id) != nullptr);
  }
  h.click("system.tab.backup");
  CHECK(h.ui().page() == ui::SettingsPage::Backup);
  CHECK(h.ui().focused_id() == "system.tab.backup");
  CHECK(h.item("startup.export") != nullptr);
  CHECK(h.item("startup.import") != nullptr);
  h.click("system.tab.language");
  CHECK(h.ui().page() == ui::SettingsPage::Language);
  CHECK(h.item("general.language") != nullptr);
  h.click("nav.system");
  CHECK(h.ui().page() == ui::SettingsPage::Language);
  h.click("nav.clock");
  CHECK(h.ui().page() == ui::SettingsPage::General);
}

TEST_CASE(ui_appearance_text_card_switches_sections_and_advanced_is_collapsed) {
  Harness h;
  h.show_page(ui::SettingsPage::Appearance);
  CHECK(h.item("appearance.text.section.clock") != nullptr);
  CHECK(h.item("appearance.text.section.persian") != nullptr);
  CHECK(h.item("appearance.text.section.gregorian") != nullptr);
  CHECK(h.item("appearance.clock.font") != nullptr);
  CHECK(h.item("appearance.persian.font") == nullptr);
  CHECK(h.item("appearance.gregorian.font") == nullptr);
  CHECK(h.item("appearance.advanced") != nullptr);
  CHECK(h.item("appearance.layout.padding") == nullptr);
  CHECK(h.item("appearance.layout.cornerRadius") == nullptr);
  CHECK(h.item("appearance.shadows.card") == nullptr);
  const std::size_t previews_before = h.rec.previews.size();
  h.click("appearance.text.section.persian");
  CHECK(h.item("appearance.clock.font") == nullptr);
  CHECK(h.item("appearance.persian.font") != nullptr);
  CHECK(h.item("appearance.persian.size") != nullptr);
  CHECK(h.item("appearance.persian.weight") != nullptr);
  CHECK(h.item("appearance.persian.colour") != nullptr);
  CHECK(h.item("appearance.gregorian.font") == nullptr);
  CHECK_EQ(h.rec.previews.size(), previews_before);
  h.click("appearance.text.section.gregorian");
  CHECK(h.item("appearance.gregorian.font") != nullptr);
  CHECK(h.item("appearance.gregorian.size") != nullptr);
  CHECK(h.item("appearance.persian.font") == nullptr);
  CHECK_EQ(h.rec.previews.size(), previews_before);
  h.click("appearance.text.section.clock");
  CHECK(h.item("appearance.clock.font") != nullptr);

  h.click("appearance.advanced");
  CHECK(h.item("appearance.layout.padding") != nullptr);
  CHECK(h.item("appearance.layout.cornerRadius") != nullptr);
  CHECK(h.item("appearance.shadows.textOpacity") != nullptr);
  CHECK_EQ(h.rec.previews.size(), previews_before);
  h.click("appearance.advanced");
  CHECK(h.item("appearance.layout.padding") == nullptr);
  CHECK(h.item("appearance.shadows.card") == nullptr);
  CHECK_EQ(h.rec.previews.size(), previews_before);
}

TEST_CASE(ui_live_preview_follows_edits_and_stays_on_every_tab) {
  Harness h;
  CHECK(h.has_text("Live preview"));
  CHECK(h.has_text("15:04:05"));
  h.click("general.showClock");
  CHECK(!h.ui().edit_settings().clock.show_clock);
  CHECK(!h.has_text("15:04:05"));
  h.show_page(ui::SettingsPage::Appearance);
  CHECK(h.has_text("Live preview"));
  CHECK(!h.has_text("15:04:05"));
  h.click("appearance.background.mode.transparent");
  CHECK(h.has_text("Live preview"));
  h.click("footer.cancel");
  CHECK(h.ui().edit_settings().clock.show_clock);
  CHECK(h.has_text("15:04:05"));
}

TEST_CASE(ui_displays_rtl_coordinates_keep_left_to_right_order) {
  Harness persian(Language::Persian);
  persian.show_page(ui::SettingsPage::Displays);
  bool found_label = false;
  bool found_primary = false;
  bool found_secondary = false;
  for (const ui::SceneCommand& command : persian.ui().scene().commands()) {
    if (command.type != ui::SceneCommandType::Text) {
      continue;
    }
    if (command.text == "ناحیه‌ی کاری") {
      found_label = true;
      CHECK(command.rtl);
      CHECK(command.align == ui::TextAlign::Right);
    }
    if (command.text == "0,0 → 3840,2120") {
      found_primary = true;
      CHECK(!command.rtl);
      CHECK(command.align == ui::TextAlign::Left);
    }
    if (command.text == "3840,0 → 6400,1400") {
      found_secondary = true;
      CHECK(!command.rtl);
    }
  }
  CHECK(found_label);
  CHECK(found_primary);
  CHECK(found_secondary);
}

TEST_CASE(ui_clock_type_switch_shows_analog_controls_and_live_preview) {
  Harness h;
  CHECK(h.item("clock.display.digital") != nullptr);
  CHECK(h.item("clock.display.analog") != nullptr);
  CHECK(h.item("clock.analog.face.minimal") == nullptr);
  CHECK(h.item("clock.digits.persian") != nullptr);
  CHECK(h.item("clock.digits.latin") != nullptr);
  CHECK(h.has_text("15:04:05"));
  CHECK(h.find_text("12") == nullptr);
  CHECK(!h.ui().has_unsaved_changes());

  h.click("clock.display.analog");
  CHECK(h.ui().edit_analog_settings().display == core::settings::ClockDisplayMode::Analog);
  CHECK(h.ui().has_unsaved_changes());
  CHECK(h.item("clock.analog.face.minimal") != nullptr);
  CHECK(h.item("clock.analog.face.classic") != nullptr);
  CHECK(h.item("clock.analog.face.luxury") != nullptr);
  CHECK(h.item("clock.analog.numbers") != nullptr);
  CHECK(h.item("clock.analog.size") != nullptr);
  CHECK(h.item("clock.analog.secondHand.off") != nullptr);
  CHECK(h.item("clock.analog.secondHand.on") != nullptr);
  CHECK(h.item("clock.analog.accent") != nullptr);
  CHECK(!h.has_text("15:04:05"));
  CHECK(h.find_text("12") != nullptr);
  CHECK(!h.rec.analog_previews.empty());
  CHECK(h.rec.analog_previews.back().display == core::settings::ClockDisplayMode::Analog);

  h.click("clock.analog.face.luxury");
  CHECK(h.ui().edit_analog_settings().face == core::settings::AnalogFaceDesign::Luxury);
  h.click("clock.analog.numbers");
  h.key(ui::UiKey::End);
  h.key(ui::UiKey::Enter);
  CHECK(h.ui().edit_analog_settings().numbers == core::settings::AnalogNumberMode::Twelve);
  h.click("clock.analog.size");
  h.key(ui::UiKey::Down);
  h.key(ui::UiKey::Down);
  h.key(ui::UiKey::Enter);
  CHECK_EQ(h.ui().edit_analog_settings().size_px, 320);
  h.click("clock.analog.secondHand.off");
  CHECK(!h.ui().edit_analog_settings().show_second_hand);
  h.click("clock.analog.accent");
  h.key(ui::UiKey::End);
  h.key(ui::UiKey::Enter);
  CHECK_EQ(h.ui().edit_analog_settings().accent_color, std::string("#FF9C7BFF"));
  h.click("clock.digits.persian");
  CHECK(h.ui().edit_settings().clock.numerals == core::formatting::NumeralSystem::Persian);
  CHECK(h.find_text("۱۲") != nullptr);
  CHECK(h.rec.analog_previews.back().face == core::settings::AnalogFaceDesign::Luxury);
  CHECK(h.rec.analog_previews.back().numbers == core::settings::AnalogNumberMode::Twelve);
  CHECK_EQ(h.rec.analog_previews.back().size_px, 320);

  h.click("footer.apply");
  CHECK_EQ(h.rec.apply_count, 1);
  CHECK(!h.rec.analog_applied.empty());
  CHECK(h.rec.analog_applied.back().face == core::settings::AnalogFaceDesign::Luxury);
  CHECK(h.rec.analog_applied.back().numbers == core::settings::AnalogNumberMode::Twelve);
  CHECK_EQ(h.rec.analog_applied.back().accent_color, std::string("#FF9C7BFF"));
  CHECK(!h.ui().has_unsaved_changes());
}

TEST_CASE(ui_analog_live_settings_cancel_and_restore_defaults) {
  core::settings::AnalogClockSettings live;
  live.display = core::settings::ClockDisplayMode::Analog;
  live.face = core::settings::AnalogFaceDesign::Classic;
  live.numbers = core::settings::AnalogNumberMode::Twelve;
  live.size_px = 260;
  live.accent_color = "#FFC62828";
  live.show_second_hand = false;

  Harness h(Language::English, 96, 1040, 4000, {}, live);
  CHECK(h.item("clock.display.analog") != nullptr);
  CHECK(h.item("clock.analog.face.classic") != nullptr);
  CHECK(h.item("clock.analog.secondHand.off")->focusable);
  CHECK(h.ui().edit_analog_settings() == live);
  CHECK(!h.ui().has_unsaved_changes());

  h.click("clock.analog.face.luxury");
  CHECK(h.ui().edit_analog_settings().face == core::settings::AnalogFaceDesign::Luxury);
  CHECK(h.ui().has_unsaved_changes());
  h.click("footer.cancel");
  CHECK_EQ(h.rec.close_count, 1);
  CHECK(h.ui().edit_analog_settings() == live);
  CHECK(!h.ui().has_unsaved_changes());
  CHECK(h.rec.analog_previews.back() == live);

  Harness restore(Language::English, 96, 1040, 4000, {}, live);
  restore.show_page(ui::SettingsPage::About);
  restore.click("about.restore");
  CHECK(restore.ui().dialog() == ui::SettingsDialog::Message);
  restore.click("dialog.message.ok");
  CHECK(restore.ui().edit_analog_settings() == core::settings::AnalogClockSettings{});
  restore.show_page(ui::SettingsPage::General);
  CHECK(restore.item("clock.analog.face.minimal") == nullptr);
  CHECK(restore.has_text("15:04:05"));
}

TEST_CASE(ui_analog_unsaved_changes_dialog_discards_preview) {
  Harness h;
  h.click("clock.display.analog");
  CHECK(h.ui().has_unsaved_changes());
  h.close_request();
  CHECK(h.ui().dialog() == ui::SettingsDialog::UnsavedChanges);
  h.click("dialog.unsaved.discard");
  CHECK_EQ(h.rec.close_count, 1);
  CHECK(h.ui().edit_analog_settings().display == core::settings::ClockDisplayMode::Digital);
  CHECK(h.rec.analog_previews.back().display == core::settings::ClockDisplayMode::Digital);
  CHECK(h.has_text("15:04:05"));
}

TEST_CASE(ui_font_dropdown_previews_each_family_in_its_own_font) {
  Harness h;
  h.show_page(ui::SettingsPage::Appearance);
  h.click("appearance.clock.font");
  CHECK_EQ(h.rec.fonts_calls, 1);
  const ui::SceneCommand* georgia = h.find_text("Georgia");
  CHECK(georgia != nullptr);
  if (georgia != nullptr) {
    CHECK_EQ(georgia->font.family, std::string("Georgia"));
  }
  const ui::SceneCommand* arial = h.find_text("Arial");
  CHECK(arial != nullptr);
  if (arial != nullptr) {
    CHECK_EQ(arial->font.family, std::string("Arial"));
  }
  int samples = 0;
  for (const ui::SceneCommand& command : h.ui().scene().commands()) {
    if (command.type == ui::SceneCommandType::Text && command.text == "12:34" &&
        command.font.family == "Georgia") {
      ++samples;
    }
  }
  CHECK_EQ(samples, 1);

  // Non-font combos keep body-font rows.
  h.key(ui::UiKey::Escape);
  h.click("appearance.preset");
  const ui::SceneCommand* minimal = h.find_text("Minimal");
  CHECK(minimal != nullptr);
  if (minimal != nullptr) {
    CHECK_EQ(minimal->font.family, std::string("Segoe UI"));
  }
}

TEST_CASE(ui_appearance_widget_preview_falls_back_to_scene_preview) {
  Harness h(Language::English, 96, 1040, 1500);
  h.show_page(ui::SettingsPage::Appearance);
  CHECK(h.item("appearance.preview") != nullptr);
  CHECK(h.item("appearance.preview")->role == ui::AccessibleRole::Button);
  CHECK(h.item("appearance.preview")->name == "Widget preview");
  CHECK(h.ui().appearance_preview_expanded());
  CHECK(h.ui().widget_preview_image() == nullptr);
  CHECK(h.find_image() == nullptr);
  CHECK(h.has_text("Widget preview"));
  CHECK(h.has_text("15:04:05"));
  h.click("appearance.preview");
  CHECK(!h.ui().appearance_preview_expanded());
  CHECK(h.item("appearance.preview") != nullptr);
  CHECK(h.has_text("Widget preview"));
  CHECK(h.find_image() == nullptr);
  h.click("appearance.preview");
  CHECK(h.ui().appearance_preview_expanded());

  // Search finds the preview card and can jump to it.
  Harness jump(Language::English, 96, 1040, 1500);
  jump.key(ui::UiKey::F, true);
  jump.type("widget");
  CHECK(jump.item("search.result.0") != nullptr);
  jump.key(ui::UiKey::Enter);
  CHECK(jump.ui().page() == ui::SettingsPage::Appearance);
  CHECK(jump.ui().focused_id() == "appearance.preview");
}

TEST_CASE(ui_appearance_widget_preview_requests_render_on_edit_and_dpi) {
  auto make_image = [](int width, int height, std::uint8_t alpha, std::uint8_t red) {
    auto image = std::make_shared<ui::SceneImage>();
    image->width = width;
    image->height = height;
    image->pixels.assign(
        static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * 4u, 0);
    for (std::size_t i = 0; i < image->pixels.size(); i += 4) {
      image->pixels[i + 0] = 0;
      image->pixels[i + 1] = 0;
      image->pixels[i + 2] = red;
      image->pixels[i + 3] = alpha;
    }
    return image;
  };
  int calls = 0;
  std::weak_ptr<const ui::SceneImage> first_weak;
  Harness h(Language::English, 96, 1040, 1500, {}, {},
            [&](const AppSettings&, const core::settings::AnalogClockSettings&, int)
                -> std::shared_ptr<const ui::SceneImage> {
              ++calls;
              if (calls == 1) {
                auto image = make_image(400, 200, 255, 255);
                first_weak = image;
                return image;
              }
              return make_image(100, 100, 255, 128);
            });
  CHECK_EQ(calls, 1);
  CHECK_EQ(h.rec.widget_preview_calls, 1);
  CHECK_EQ(h.rec.widget_preview_last_dpi, 96);
  h.show_page(ui::SettingsPage::Appearance);
  CHECK_EQ(calls, 1);
  const ui::SceneCommand* image = h.find_image();
  CHECK(image != nullptr);
  if (image != nullptr) {
    CHECK(image->image != nullptr);
    if (image->image != nullptr) {
      CHECK_EQ(image->image->width, 400);
      CHECK_EQ(image->image->height, 200);
    }
    // 400x200 scaled to fit the 440x180 dip card at 96 DPI.
    CHECK_EQ(image->rect.width, 360);
    CHECK_EQ(image->rect.height, 180);
  }
  // Editing requests exactly one new render with the updated edit clone.
  h.click("appearance.background.fixedSize");
  CHECK_EQ(calls, 2);
  CHECK(!h.rec.widget_preview_last_settings.appearance.fixed_size);
  CHECK(first_weak.expired());
  // Page switches and plain rebuilds do not request another render.
  h.show_page(ui::SettingsPage::General);
  h.build();
  CHECK_EQ(calls, 2);
  h.show_page(ui::SettingsPage::Appearance);
  CHECK_EQ(calls, 2);
  // A DPI change re-renders at the new DPI.
  h.ui().set_dpi(144);
  h.build();
  CHECK_EQ(calls, 3);
  CHECK_EQ(h.rec.widget_preview_last_dpi, 144);
  const ui::SceneCommand* scaled = h.find_image();
  CHECK(scaled != nullptr);
  if (scaled != nullptr) {
    CHECK(scaled->rect.width <= 660);
    CHECK(scaled->rect.height <= 270);
  }
  // Cancel reverts the edit clone and renders the live settings again.
  h.click("footer.cancel");
  CHECK_EQ(calls, 4);
  CHECK(h.rec.widget_preview_last_settings.appearance.fixed_size);
  CHECK_EQ(h.rec.widget_preview_last_dpi, 144);
}

TEST_CASE(ui_appearance_widget_preview_rtl_and_collapsed_layout) {
  Harness fa(Language::Persian, 96, 1040, 1500, {}, {},
             [](const AppSettings&, const core::settings::AnalogClockSettings&, int)
                 -> std::shared_ptr<const ui::SceneImage> {
               auto image = std::make_shared<ui::SceneImage>();
               image->width = 200;
               image->height = 100;
               image->pixels.assign(200u * 100u * 4u, 0x80);
               return image;
             });
  fa.show_page(ui::SettingsPage::Appearance);
  const ui::AccessibleItem* toggle = fa.item("appearance.preview");
  CHECK(toggle != nullptr);
  if (toggle != nullptr) {
    CHECK(toggle->name ==
          core::localization::get_string(Language::Persian, "appearance.preview.title"));
  }
  const ui::SceneCommand* caption =
      fa.find_text(core::localization::get_string(Language::Persian, "appearance.preview.title"));
  CHECK(caption != nullptr);
  if (caption != nullptr) {
    CHECK(caption->rtl);
    CHECK(caption->align == ui::TextAlign::Right);
  }
  const ui::SceneCommand* image = fa.find_image();
  CHECK(image != nullptr);
  if (image != nullptr) {
    CHECK(image->rect.width <= 440);
    CHECK(image->rect.height <= 180);
    CHECK_EQ(image->rect.width, 360);
    CHECK_EQ(image->rect.height, 180);
    CHECK(image->rect.x >= 0);
    CHECK(image->rect.right() <= 1040);
  }
  fa.click("appearance.preview");
  CHECK(!fa.ui().appearance_preview_expanded());
  CHECK(fa.find_image() == nullptr);
  fa.click("appearance.preview");
  CHECK(fa.ui().appearance_preview_expanded());
  CHECK(fa.find_image() != nullptr);
}

TEST_CASE(ui_undo_redo_shortcuts_footer_buttons_and_rtl) {
  Harness h(Language::English, 96, 1040, 4000);
  h.show_page(ui::SettingsPage::Appearance);
  CHECK(h.item("footer.undo") != nullptr);
  CHECK(h.item("footer.redo") != nullptr);
  CHECK(h.item("footer.undo")->role == ui::AccessibleRole::Button);
  CHECK(h.item("footer.redo")->role == ui::AccessibleRole::Button);
  CHECK_EQ(h.item("footer.undo")->name, std::string("Undo"));
  CHECK_EQ(h.item("footer.redo")->name, std::string("Redo"));
  CHECK(!h.item("footer.undo")->enabled);
  CHECK(!h.item("footer.redo")->enabled);
  h.key(ui::UiKey::Z, true);
  CHECK(h.ui().edit_settings().appearance.fixed_size);
  CHECK(!h.item("footer.undo")->enabled);

  h.click("appearance.background.fixedSize");
  CHECK(!h.ui().edit_settings().appearance.fixed_size);
  CHECK(h.item("footer.undo")->enabled);
  CHECK(!h.item("footer.redo")->enabled);
  h.key(ui::UiKey::Z, true);
  CHECK(h.ui().edit_settings().appearance.fixed_size);
  CHECK(!h.ui().has_unsaved_changes());
  CHECK(h.has_text_containing("Changes are previewed"));
  CHECK(!h.item("footer.undo")->enabled);
  CHECK(h.item("footer.redo")->enabled);
  h.key(ui::UiKey::Z, true, true);
  CHECK(!h.ui().edit_settings().appearance.fixed_size);
  CHECK(h.has_text_containing("Previewing unsaved changes"));
  CHECK(h.item("footer.undo")->enabled);
  CHECK(!h.item("footer.redo")->enabled);
  h.key(ui::UiKey::Z, true);
  h.key(ui::UiKey::Y, true);
  CHECK(!h.ui().edit_settings().appearance.fixed_size);
  // Footer icon buttons perform undo and redo with the mouse too.
  h.click("footer.undo");
  CHECK(h.ui().edit_settings().appearance.fixed_size);
  CHECK(h.item("footer.redo")->enabled);
  h.click("footer.redo");
  CHECK(!h.ui().edit_settings().appearance.fixed_size);

  Harness fa(Language::Persian, 96, 1040, 4000);
  fa.show_page(ui::SettingsPage::Appearance);
  CHECK_EQ(fa.item("footer.undo")->name,
           std::string(core::localization::get_string(Language::Persian, "footer.undo")));
  CHECK_EQ(fa.item("footer.redo")->name,
           std::string(core::localization::get_string(Language::Persian, "footer.redo")));
  CHECK_EQ(fa.item("page.reset")->name,
           std::string(core::localization::get_string(Language::Persian, "page.reset")));
  const ui::Rect fa_undo = fa.bounds("footer.undo");
  const ui::Rect fa_redo = fa.bounds("footer.redo");
  CHECK(fa_undo.x > fa_redo.x);
  const ui::SceneCommand* fa_status = fa.find_text(
      std::string(core::localization::get_string(Language::Persian, "footer.status")));
  CHECK(fa_status != nullptr);
  if (fa_status != nullptr) {
    CHECK(fa_status->align == ui::TextAlign::Right);
    CHECK(fa_status->rect.x >= fa_undo.right());
  }
  fa.click("appearance.background.fixedSize");
  CHECK(!fa.ui().edit_settings().appearance.fixed_size);
  fa.click("footer.undo");
  CHECK(fa.ui().edit_settings().appearance.fixed_size);
  fa.key(ui::UiKey::Y, true);
  CHECK(!fa.ui().edit_settings().appearance.fixed_size);
}

TEST_CASE(ui_undo_redo_multi_step_and_new_edit_clears_redo) {
  Harness h(Language::English, 96, 1040, 4000);
  h.show_page(ui::SettingsPage::Appearance);
  h.click("appearance.background.fixedSize");
  h.click("appearance.background.mode.transparent");
  h.click("appearance.background.mode.solid");
  CHECK(!h.ui().edit_settings().appearance.fixed_size);
  CHECK(h.ui().edit_settings().appearance.background_mode ==
        core::settings::BackgroundMode::Solid);
  h.key(ui::UiKey::Z, true);
  CHECK(h.ui().edit_settings().appearance.background_mode ==
        core::settings::BackgroundMode::Transparent);
  h.key(ui::UiKey::Z, true);
  CHECK(h.ui().edit_settings().appearance.background_mode ==
        core::settings::BackgroundMode::SemiTransparent);
  h.key(ui::UiKey::Z, true);
  CHECK(h.ui().edit_settings().appearance.fixed_size);
  CHECK(!h.item("footer.undo")->enabled);
  h.key(ui::UiKey::Y, true);
  CHECK(!h.ui().edit_settings().appearance.fixed_size);
  CHECK(h.ui().edit_settings().appearance.background_mode ==
        core::settings::BackgroundMode::SemiTransparent);
  h.key(ui::UiKey::Y, true);
  CHECK(h.ui().edit_settings().appearance.background_mode ==
        core::settings::BackgroundMode::Transparent);
  h.key(ui::UiKey::Y, true);
  CHECK(h.ui().edit_settings().appearance.background_mode ==
        core::settings::BackgroundMode::Solid);
  CHECK(!h.item("footer.redo")->enabled);
  // Undo one step, then make a new edit: redo history is cleared.
  h.key(ui::UiKey::Z, true);
  CHECK(h.ui().edit_settings().appearance.background_mode ==
        core::settings::BackgroundMode::Transparent);
  CHECK(h.item("footer.redo")->enabled);
  h.click("appearance.background.fixedSize");
  CHECK(h.ui().edit_settings().appearance.fixed_size);
  CHECK(!h.item("footer.redo")->enabled);
}

TEST_CASE(ui_slider_drag_coalesces_into_one_undo_step) {
  Harness h(Language::English, 96, 1040, 4000);
  h.show_page(ui::SettingsPage::Appearance);
  h.click("appearance.advanced");
  const int initial = h.ui().edit_settings().appearance.corner_radius;
  const ui::Rect slider = h.bounds("appearance.layout.cornerRadius");
  const int y = slider.y + slider.height / 2;
  h.ui().mouse_down(slider.x + 2, y);
  h.ui().mouse_move(slider.x + slider.width / 2, y);
  h.ui().mouse_move(slider.x + slider.width, y);
  h.ui().mouse_up(slider.x + slider.width, y);
  h.build();
  CHECK_EQ(h.ui().edit_settings().appearance.corner_radius, 120);
  CHECK(h.item("footer.undo")->enabled);
  h.key(ui::UiKey::Z, true);
  CHECK_EQ(h.ui().edit_settings().appearance.corner_radius, initial);
  CHECK(!h.item("footer.undo")->enabled);
  CHECK(h.item("footer.redo")->enabled);
  // Keyboard slider steps are separate undo entries.
  h.key(ui::UiKey::Y, true);
  CHECK_EQ(h.ui().edit_settings().appearance.corner_radius, 120);
  h.key(ui::UiKey::Z, true);
  CHECK_EQ(h.ui().edit_settings().appearance.corner_radius, initial);
  CHECK(h.ui().focus_control("appearance.layout.cornerRadius"));
  h.build();
  h.key(ui::UiKey::Right);
  CHECK_EQ(h.ui().edit_settings().appearance.corner_radius, initial + 1);
  h.key(ui::UiKey::Right);
  CHECK_EQ(h.ui().edit_settings().appearance.corner_radius, initial + 2);
  h.key(ui::UiKey::Z, true);
  CHECK_EQ(h.ui().edit_settings().appearance.corner_radius, initial + 1);
  h.key(ui::UiKey::Z, true);
  CHECK_EQ(h.ui().edit_settings().appearance.corner_radius, initial);
  CHECK(!h.item("footer.undo")->enabled);
}

TEST_CASE(ui_apply_clears_history) {
  Harness h(Language::English, 96, 1040, 4000);
  h.show_page(ui::SettingsPage::Appearance);
  h.click("appearance.background.fixedSize");
  CHECK(h.item("footer.undo")->enabled);
  h.click("footer.apply");
  CHECK_EQ(h.rec.apply_count, 1);
  CHECK(!h.item("footer.undo")->enabled);
  CHECK(!h.item("footer.redo")->enabled);
  h.key(ui::UiKey::Z, true);
  CHECK(!h.ui().edit_settings().appearance.fixed_size);
}

TEST_CASE(ui_import_clears_history) {
  test_support::TempDir temp;
  Harness h(Language::English, 96, 1040, 4000);
  h.rec.data_directory = temp.path().string();
  h.show_page(ui::SettingsPage::Backup);
  const std::filesystem::path exported = temp.path() / "exported.json";
  h.rec.export_path = exported.string();
  h.click("startup.export");
  CHECK(test_support::file_exists(exported));
  h.show_page(ui::SettingsPage::Appearance);
  h.click("appearance.background.fixedSize");
  CHECK(h.item("footer.undo")->enabled);
  h.show_page(ui::SettingsPage::Backup);
  h.rec.import_path = exported.string();
  h.click("startup.import");
  CHECK(h.ui().dialog() == ui::SettingsDialog::Message);
  h.click("dialog.message.ok");
  CHECK(h.ui().dialog() == ui::SettingsDialog::None);
  CHECK(!h.item("footer.undo")->enabled);
  CHECK(!h.item("footer.redo")->enabled);
  const bool imported_fixed = h.ui().edit_settings().appearance.fixed_size;
  CHECK(imported_fixed);
  h.key(ui::UiKey::Z, true);
  CHECK_EQ(h.ui().edit_settings().appearance.fixed_size, imported_fixed);
}

TEST_CASE(ui_outside_live_changes_never_enter_history) {
  Harness h(Language::English, 96, 1040, 4000);
  h.show_page(ui::SettingsPage::Appearance);
  AppSettings live = core::settings::create_default_settings();
  live.window.always_on_top = false;
  h.sync_window(live, core::settings::kWindowFieldAlwaysOnTop);
  CHECK(!h.ui().edit_settings().window.always_on_top);
  CHECK(!h.item("footer.undo")->enabled);
  h.key(ui::UiKey::Z, true);
  CHECK(!h.ui().edit_settings().window.always_on_top);

  h.click("appearance.background.fixedSize");
  CHECK(!h.ui().edit_settings().appearance.fixed_size);
  CHECK(h.item("footer.undo")->enabled);
  live.window.click_through = true;
  h.sync_window(live, core::settings::kWindowFieldClickThrough);
  CHECK(h.ui().edit_settings().window.click_through);
  live.monitor.x = 100;
  live.monitor.y = 200;
  live.monitor.target_device_name = "\\\\.\\DISPLAY2";
  live.monitor.target_friendly_name = "LG UltraGear";
  h.sync_position(live);
  CHECK_EQ(h.ui().edit_settings().monitor.x, std::optional<int>(100));
  h.key(ui::UiKey::Z, true);
  CHECK(h.ui().edit_settings().appearance.fixed_size);
  CHECK(h.ui().edit_settings().window.click_through);
  CHECK(!h.ui().edit_settings().window.always_on_top);
  CHECK_EQ(h.ui().edit_settings().monitor.x, std::optional<int>(100));
  CHECK_EQ(h.ui().edit_settings().monitor.y, std::optional<int>(200));
  h.key(ui::UiKey::Y, true);
  CHECK(!h.ui().edit_settings().appearance.fixed_size);
  CHECK(h.ui().edit_settings().window.click_through);
  CHECK_EQ(h.ui().edit_settings().monitor.x, std::optional<int>(100));
}

TEST_CASE(ui_reset_page_restores_only_current_tab_fields) {
  Harness appearance(
      Language::English, 96, 1040, 4000,
      [](AppSettings& live) {
        core::settings::AppearancePreset custom = live.presets.front();
        custom.name = "My Custom";
        custom.is_built_in = false;
        live.presets.push_back(custom);
        live.window.click_through = true;
        live.clock.use_24_hour = false;
      });
  appearance.show_page(ui::SettingsPage::Appearance);
  appearance.click("appearance.background.fixedSize");
  appearance.click("appearance.background.mode.transparent");
  CHECK(!appearance.ui().edit_settings().appearance.fixed_size);
  CHECK(appearance.ui().edit_settings().appearance.background_mode ==
        core::settings::BackgroundMode::Transparent);
  CHECK(appearance.item("page.reset") != nullptr);
  CHECK(appearance.item("page.reset")->enabled);
  CHECK_EQ(appearance.item("page.reset")->name, std::string("Reset page"));
  appearance.click("page.reset");
  const AppSettings appearance_defaults = core::settings::create_default_settings();
  CHECK_EQ(appearance.ui().edit_settings().appearance.background_mode,
           appearance_defaults.appearance.background_mode);
  CHECK_EQ(appearance.ui().edit_settings().appearance.background_color,
           appearance_defaults.appearance.background_color);
  CHECK_EQ(appearance.ui().edit_settings().appearance.fixed_size,
           appearance_defaults.appearance.fixed_size);
  CHECK_EQ(appearance.ui().edit_settings().active_preset,
           appearance_defaults.active_preset);
  CHECK(appearance.ui().edit_settings().window.click_through);
  CHECK(!appearance.ui().edit_settings().clock.use_24_hour);
  bool custom_kept = false;
  for (const core::settings::AppearancePreset& preset : appearance.ui().edit_settings().presets) {
    if (preset.name == "My Custom") {
      custom_kept = true;
      CHECK(!preset.is_built_in);
    }
  }
  CHECK(custom_kept);
  // Page reset is undoable.
  appearance.key(ui::UiKey::Z, true);
  CHECK(!appearance.ui().edit_settings().appearance.fixed_size);
  CHECK(appearance.ui().edit_settings().appearance.background_mode ==
        core::settings::BackgroundMode::Transparent);

  Harness general(
      Language::English, 96, 1040, 4000,
      [](AppSettings& live) {
        live.clock.show_clock = false;
        live.clock.numerals = core::formatting::NumeralSystem::Persian;
        live.window.always_on_top = false;
        live.window.click_through = true;
        live.window.position_locked = true;
        live.startup.raise_over_fullscreen = false;
        live.clock.use_24_hour = false;
        live.dates.order = core::settings::StackOrder::GregorianFirst;
      },
      [] {
        core::settings::AnalogClockSettings analog;
        analog.display = core::settings::ClockDisplayMode::Analog;
        analog.face = core::settings::AnalogFaceDesign::Luxury;
        analog.numbers = core::settings::AnalogNumberMode::Twelve;
        analog.size_px = 260;
        analog.accent_color = "#FFC62828";
        analog.show_second_hand = false;
        return analog;
      }());
  general.show_page(ui::SettingsPage::General);
  general.click("page.reset");
  CHECK(general.ui().edit_settings().clock.show_clock);
  CHECK(general.ui().edit_settings().clock.numerals ==
        core::formatting::NumeralSystem::Latin);
  CHECK(general.ui().edit_settings().window.always_on_top);
  CHECK(!general.ui().edit_settings().window.click_through);
  CHECK(!general.ui().edit_settings().window.position_locked);
  CHECK(general.ui().edit_settings().startup.raise_over_fullscreen);
  CHECK(general.ui().edit_analog_settings() == core::settings::AnalogClockSettings{});
  CHECK(!general.ui().edit_settings().clock.use_24_hour);
  CHECK(general.ui().edit_settings().dates.order ==
        core::settings::StackOrder::GregorianFirst);
  general.key(ui::UiKey::Z, true);
  CHECK(general.ui().edit_analog_settings().display ==
        core::settings::ClockDisplayMode::Analog);
  CHECK(!general.ui().edit_settings().window.always_on_top);

  Harness date(
      Language::English, 96, 1040, 4000,
      [](AppSettings& live) {
        live.clock.use_24_hour = false;
        live.clock.show_seconds = false;
        live.clock.colon_blink = true;
        live.clock.designator = core::settings::TimeDesignatorMode::Latin;
        live.clock.numerals = core::formatting::NumeralSystem::Persian;
        live.dates.persian.visible = false;
        live.dates.persian.format = core::settings::PersianDateFormat::DayMonth;
        live.dates.persian.numerals = core::formatting::NumeralSystem::Latin;
        live.dates.gregorian.visible = false;
        live.dates.gregorian.format = core::settings::GregorianDateFormat::Iso;
        live.dates.gregorian.numerals = core::formatting::NumeralSystem::Persian;
        live.dates.order = core::settings::StackOrder::GregorianFirst;
        live.appearance.fixed_size = false;
        live.window.click_through = true;
      });
  date.show_page(ui::SettingsPage::DateTime);
  date.click("page.reset");
  CHECK(date.ui().edit_settings().clock.use_24_hour);
  CHECK(date.ui().edit_settings().clock.show_seconds);
  CHECK(!date.ui().edit_settings().clock.colon_blink);
  CHECK(date.ui().edit_settings().clock.designator ==
        core::settings::TimeDesignatorMode::None);
  CHECK(date.ui().edit_settings().clock.numerals == core::formatting::NumeralSystem::Latin);
  CHECK(date.ui().edit_settings().dates.persian.visible);
  CHECK(date.ui().edit_settings().dates.persian.format ==
        core::settings::PersianDateFormat::WeekdayDayMonthYear);
  CHECK(date.ui().edit_settings().dates.persian.numerals ==
        core::formatting::NumeralSystem::Persian);
  CHECK(date.ui().edit_settings().dates.gregorian.visible);
  CHECK(date.ui().edit_settings().dates.gregorian.format ==
        core::settings::GregorianDateFormat::WeekdayMonthDayYear);
  CHECK(date.ui().edit_settings().dates.gregorian.numerals ==
        core::formatting::NumeralSystem::Latin);
  CHECK(date.ui().edit_settings().dates.order == core::settings::StackOrder::TimeFirst);
  CHECK(!date.ui().edit_settings().appearance.fixed_size);
  CHECK(date.ui().edit_settings().window.click_through);
  date.key(ui::UiKey::Z, true);
  CHECK(!date.ui().edit_settings().clock.use_24_hour);

  Harness displays(
      Language::English, 96, 1040, 4000,
      [](AppSettings& live) {
        live.monitor.target = core::settings::MonitorTarget::Specific;
        live.monitor.target_device_name = "\\\\.\\DISPLAY2";
        live.monitor.target_friendly_name = "LG UltraGear";
        live.monitor.x = 100;
        live.monitor.y = 200;
        live.monitor.default_margin_right = 80;
        live.monitor.default_margin_top = 60;
        live.monitor.keep_on_screen = false;
        live.clock.show_clock = false;
      });
  displays.show_page(ui::SettingsPage::Displays);
  displays.click("page.reset");
  CHECK(displays.ui().edit_settings().monitor.target ==
        core::settings::MonitorTarget::Automatic);
  CHECK(!displays.ui().edit_settings().monitor.x.has_value());
  CHECK_EQ(displays.ui().edit_settings().monitor.default_margin_right, 48);
  CHECK_EQ(displays.ui().edit_settings().monitor.default_margin_top, 48);
  CHECK(displays.ui().edit_settings().monitor.keep_on_screen);
  CHECK(!displays.ui().edit_settings().clock.show_clock);
  CHECK(displays.ui().position_edited());
  displays.key(ui::UiKey::Z, true);
  CHECK(displays.ui().edit_settings().monitor.target ==
        core::settings::MonitorTarget::Specific);
  CHECK_EQ(displays.ui().edit_settings().monitor.x, std::optional<int>(100));

  Harness behaviour(
      Language::English, 96, 1040, 4000,
      [](AppSettings& live) {
        live.window.auto_hide_enabled = true;
        live.window.hidden_for_processes = {"vlc", "mpv"};
        live.window.auto_hide_delay_seconds = 5;
        live.clock.show_clock = false;
      });
  behaviour.show_page(ui::SettingsPage::Behaviour);
  behaviour.click("page.reset");
  CHECK(!behaviour.ui().edit_settings().window.auto_hide_enabled);
  CHECK(behaviour.ui().edit_settings().window.hidden_for_processes.empty());
  CHECK(behaviour.ui().edit_settings().window.auto_hide_delay_seconds ==
        core::settings::create_default_settings().window.auto_hide_delay_seconds);
  CHECK(!behaviour.ui().edit_settings().clock.show_clock);
  behaviour.key(ui::UiKey::Z, true);
  CHECK_EQ(behaviour.ui().edit_settings().window.hidden_for_processes.size(),
           static_cast<std::size_t>(2));

  Harness shortcuts(
      Language::English, 96, 1040, 4000,
      [](AppSettings& live) {
        live.hotkeys.show_hide.enabled = false;
        live.hotkeys.open_settings.enabled = true;
        live.hotkeys.open_settings.modifiers = 6;
        live.hotkeys.open_settings.virtual_key = 0x4F;
        live.hotkeys.open_settings.display = std::string("Ctrl+Alt+O");
      });
  shortcuts.show_page(ui::SettingsPage::Shortcuts);
  shortcuts.click("page.reset");
  CHECK(shortcuts.ui().edit_settings().hotkeys.show_hide.enabled);
  CHECK(shortcuts.ui().edit_settings().hotkeys.open_settings.is_empty());
  shortcuts.key(ui::UiKey::Z, true);
  CHECK(!shortcuts.ui().edit_settings().hotkeys.show_hide.enabled);

  Harness startup(
      Language::English, 96, 1040, 4000,
      [](AppSettings& live) {
        live.startup.run_at_windows_startup = true;
        live.startup.startup_delay_seconds = 9;
        live.startup.raise_over_fullscreen = false;
      });
  startup.show_page(ui::SettingsPage::Startup);
  startup.click("page.reset");
  CHECK(!startup.ui().edit_settings().startup.run_at_windows_startup);
  CHECK_EQ(startup.ui().edit_settings().startup.startup_delay_seconds,
           core::settings::create_default_settings().startup.startup_delay_seconds);
  CHECK(!startup.ui().edit_settings().startup.raise_over_fullscreen);
  startup.key(ui::UiKey::Z, true);
  CHECK(startup.ui().edit_settings().startup.run_at_windows_startup);

  for (const ui::SettingsPage page :
       {ui::SettingsPage::Backup, ui::SettingsPage::Language, ui::SettingsPage::About}) {
    Harness plain(Language::English, 96, 1040, 4000);
    plain.show_page(page);
    const ui::AccessibleItem* reset = plain.item("page.reset");
    CHECK(reset != nullptr);
    if (reset != nullptr) {
      CHECK(!reset->enabled);
    }
  }

  Harness persian(Language::Persian, 96, 1040, 4000);
  persian.show_page(ui::SettingsPage::Appearance);
  CHECK_EQ(persian.item("page.reset")->name,
           std::string(core::localization::get_string(Language::Persian, "page.reset")));
  persian.click("appearance.background.fixedSize");
  persian.click("page.reset");
  CHECK(persian.ui().edit_settings().appearance.fixed_size);
}

TEST_CASE(ui_undo_history_is_bounded_to_30_steps) {
  Harness h(Language::English, 96, 1040, 4000);
  h.show_page(ui::SettingsPage::Appearance);
  for (int i = 0; i < 35; ++i) {
    h.click("appearance.background.fixedSize");
  }
  CHECK(h.item("footer.undo")->enabled);
  int steps = 0;
  while (h.item("footer.undo")->enabled && steps < 100) {
    h.key(ui::UiKey::Z, true);
    ++steps;
  }
  CHECK_EQ(steps, 30);
  CHECK(!h.item("footer.undo")->enabled);
  CHECK(h.item("footer.redo")->enabled);
}

TEST_CASE(ui_displays_map_shows_monitors_primary_used_and_negative_layout) {
  Harness h;
  h.rec.clock_size = ui::Size{400, 200};
  h.show_page(ui::SettingsPage::Displays);
  const ui::AccessibleItem* first = h.item("displays.map.monitor.0");
  const ui::AccessibleItem* second = h.item("displays.map.monitor.1");
  CHECK(first != nullptr);
  CHECK(second != nullptr);
  if (first != nullptr) {
    CHECK(first->name.find("DELL U2720Q") != std::string::npos);
    CHECK(first->name.find("Primary") != std::string::npos);
    CHECK(first->name.find("Used now") != std::string::npos);
  }
  if (second != nullptr) {
    CHECK(second->name.find("LG UltraGear") != std::string::npos);
    CHECK(second->name.find("Used now") == std::string::npos);
  }
  CHECK(h.item("displays.map.marker") != nullptr);
  CHECK(h.has_text("DISPLAY MAP"));
  CHECK(h.has_text("Click a display to use it, or drag the clock marker to move the clock."));
  const ui::Rect first_rect = h.bounds("displays.map.monitor.0");
  const ui::Rect second_rect = h.bounds("displays.map.monitor.1");
  CHECK(second_rect.x > first_rect.x);
  CHECK_EQ(second_rect.y, first_rect.y);

  // Negative coordinates and stacked displays: physical layout stays true.
  std::vector<ui::MonitorChoiceInfo> three(3);
  three[0].device_name = "\\\\.\\DISPLAY1";
  three[0].friendly_name = "Left Screen";
  three[0].ordinal = 1;
  three[0].bounds_left = -1920;
  three[0].bounds_top = 0;
  three[0].bounds_width = 1920;
  three[0].bounds_height = 1080;
  three[0].work_left = -1920;
  three[0].work_top = 0;
  three[0].work_right = 0;
  three[0].work_bottom = 1040;
  three[0].scale = 1.0;
  three[1].device_name = "\\\\.\\DISPLAY2";
  three[1].friendly_name = "Main Screen";
  three[1].ordinal = 2;
  three[1].bounds_left = 0;
  three[1].bounds_top = 0;
  three[1].bounds_width = 2560;
  three[1].bounds_height = 1440;
  three[1].work_left = 0;
  three[1].work_top = 0;
  three[1].work_right = 2560;
  three[1].work_bottom = 1400;
  three[1].scale = 1.0;
  three[1].is_primary = true;
  three[2].device_name = "\\\\.\\DISPLAY3";
  three[2].friendly_name = "Top Screen";
  three[2].ordinal = 3;
  three[2].bounds_left = 0;
  three[2].bounds_top = -1080;
  three[2].bounds_width = 2560;
  three[2].bounds_height = 1080;
  three[2].work_left = 0;
  three[2].work_top = -1080;
  three[2].work_right = 2560;
  three[2].work_bottom = 0;
  three[2].scale = 1.0;

  Harness english(Language::English, 96, 1040, 4000);
  english.rec.clock_size = ui::Size{400, 200};
  english.rec.monitors = three;
  english.show_page(ui::SettingsPage::Displays);
  const ui::Rect en_left = english.bounds("displays.map.monitor.0");
  const ui::Rect en_main = english.bounds("displays.map.monitor.1");
  const ui::Rect en_top = english.bounds("displays.map.monitor.2");
  CHECK(en_left.x < en_main.x);
  CHECK_EQ(en_left.y, en_main.y);
  CHECK(en_top.x == en_main.x);
  CHECK(en_top.y < en_main.y);

  Harness persian(Language::Persian, 96, 1040, 4000);
  persian.rec.clock_size = ui::Size{400, 200};
  persian.rec.monitors = three;
  persian.show_page(ui::SettingsPage::Displays);
  const ui::Rect fa_left = persian.bounds("displays.map.monitor.0");
  const ui::Rect fa_main = persian.bounds("displays.map.monitor.1");
  const ui::Rect fa_top = persian.bounds("displays.map.monitor.2");
  // Physical left/right and up/down are not mirrored in RTL.
  CHECK(fa_left.x < fa_main.x);
  CHECK(fa_top.y < fa_main.y);
  const std::string map_hint =
      std::string(core::localization::get_string(Language::Persian, "displays.map.hint"));
  const ui::SceneCommand* hint = persian.find_text(map_hint);
  CHECK(hint != nullptr);
  if (hint != nullptr) {
    CHECK(hint->rtl);
    CHECK(hint->align == ui::TextAlign::Right);
  }
  bool found_used_tag = false;
  for (const ui::SceneCommand& command : persian.ui().scene().commands()) {
    if (command.type == ui::SceneCommandType::Text &&
        command.text.find("در حال استفاده") != std::string::npos) {
      found_used_tag = true;
      CHECK(command.rtl);
      CHECK(command.align == ui::TextAlign::Right);
    }
  }
  CHECK(found_used_tag);

  Harness single(Language::English, 96, 1040, 4000);
  single.rec.clock_size = ui::Size{400, 200};
  single.rec.monitors = {three[1]};
  single.show_page(ui::SettingsPage::Displays);
  CHECK(single.item("displays.map.monitor.0") != nullptr);
  CHECK(single.item("displays.map.monitor.1") == nullptr);
  CHECK(single.item("displays.map.marker") != nullptr);

  Harness none(Language::English, 96, 1040, 4000);
  none.rec.clock_size = ui::Size{400, 200};
  none.rec.monitors = {};
  none.show_page(ui::SettingsPage::Displays);
  CHECK(none.item("displays.map.marker") == nullptr);
  CHECK(none.has_text("No displays detected."));
}

TEST_CASE(ui_displays_map_clicking_monitor_selects_and_syncs_combo) {
  Harness h;
  h.rec.clock_size = ui::Size{400, 200};
  h.show_page(ui::SettingsPage::Displays);
  const ui::AccessibleItem* secondary = h.item("displays.map.monitor.1");
  CHECK(secondary != nullptr);
  if (secondary != nullptr) {
    h.click_at(secondary->bounds.x + secondary->bounds.width / 2,
               secondary->bounds.y + secondary->bounds.height / 2);
    CHECK(h.ui().edit_settings().monitor.target == core::settings::MonitorTarget::Specific);
    CHECK_EQ(h.ui().edit_settings().monitor.target_device_name,
             std::optional<std::string>("\\\\.\\DISPLAY2"));
    CHECK_EQ(h.ui().edit_settings().monitor.target_friendly_name,
             std::optional<std::string>("LG UltraGear"));
    CHECK(!h.ui().edit_settings().monitor.x.has_value());
    CHECK(!h.ui().edit_settings().monitor.y.has_value());
    CHECK(h.ui().position_edited());
    CHECK(h.item("displays.forgetSaved")->enabled);
    const ui::AccessibleItem* updated = h.item("displays.map.monitor.1");
    CHECK(updated != nullptr);
    if (updated != nullptr) {
      CHECK(updated->name.find("Used now") != std::string::npos);
    }
    const ui::AccessibleItem* primary = h.item("displays.map.monitor.0");
    CHECK(primary != nullptr);
    if (primary != nullptr) {
      CHECK(primary->name.find("Used now") == std::string::npos);
    }
    CHECK(h.has_text_containing("(used now)"));
  }
}

TEST_CASE(ui_displays_map_drag_marker_moves_clock_and_clamps) {
  Harness h;
  h.rec.clock_size = ui::Size{400, 200};
  ui::MonitorChoiceInfo single_monitor;
  single_monitor.device_name = "\\\\.\\DISPLAY1";
  single_monitor.friendly_name = "Only Screen";
  single_monitor.ordinal = 1;
  single_monitor.bounds_left = 0;
  single_monitor.bounds_top = 0;
  single_monitor.bounds_width = 1920;
  single_monitor.bounds_height = 1080;
  single_monitor.work_left = 0;
  single_monitor.work_top = 0;
  single_monitor.work_right = 1920;
  single_monitor.work_bottom = 1040;
  single_monitor.scale = 1.0;
  single_monitor.is_primary = true;
  h.rec.monitors = {single_monitor};
  h.show_page(ui::SettingsPage::Displays);
  const ui::AccessibleItem* marker = h.item("displays.map.marker");
  const ui::AccessibleItem* monitor = h.item("displays.map.monitor.0");
  CHECK(marker != nullptr);
  CHECK(monitor != nullptr);
  if (marker == nullptr || monitor == nullptr) {
    return;
  }
  const int marker_x = marker->bounds.x + marker->bounds.width / 2;
  const int marker_y = marker->bounds.y + marker->bounds.height / 2;
  const int far_x = monitor->bounds.x + monitor->bounds.width + 40;
  const int far_y = monitor->bounds.y + monitor->bounds.height + 40;
  h.ui().mouse_down(marker_x, marker_y);
  h.ui().mouse_move(far_x, far_y);
  h.build();
  CHECK(h.ui().position_edited());
  CHECK(h.ui().edit_settings().monitor.x.has_value());
  CHECK(h.ui().edit_settings().monitor.y.has_value());
  if (h.ui().edit_settings().monitor.x.has_value() &&
      h.ui().edit_settings().monitor.y.has_value()) {
    CHECK_EQ(*h.ui().edit_settings().monitor.x, 1920 - 400);
    CHECK_EQ(*h.ui().edit_settings().monitor.y, 1080 - 200);
  }
  h.ui().mouse_up(far_x, far_y);
  h.build();
  CHECK(h.item("displays.moveDefault")->enabled);
  const ui::AccessibleItem* moved_marker = h.item("displays.map.marker");
  CHECK(moved_marker != nullptr);
  if (moved_marker != nullptr) {
    const int moved_center_x = moved_marker->bounds.x + moved_marker->bounds.width / 2;
    const int moved_center_y = moved_marker->bounds.y + moved_marker->bounds.height / 2;
    CHECK(moved_center_x > marker_x);
    CHECK(moved_center_y > marker_y);
  }

  // With Keep the clock fully on screen off the clock may extend past the edge.
  h.click("displays.keepOnScreen");
  CHECK(!h.ui().edit_settings().monitor.keep_on_screen);
  const ui::AccessibleItem* free_marker = h.item("displays.map.marker");
  CHECK(free_marker != nullptr);
  if (free_marker != nullptr) {
    const int fx = free_marker->bounds.x + free_marker->bounds.width / 2;
    const int fy = free_marker->bounds.y + free_marker->bounds.height / 2;
    h.ui().mouse_down(fx, fy);
    h.ui().mouse_move(far_x, far_y);
    h.build();
    if (h.ui().edit_settings().monitor.x.has_value() &&
        h.ui().edit_settings().monitor.y.has_value()) {
      CHECK_EQ(*h.ui().edit_settings().monitor.x, 1920 - 200);
      CHECK_EQ(*h.ui().edit_settings().monitor.y, 1080 - 100);
    }
    h.ui().mouse_up(far_x, far_y);
    h.build();
  }
}

TEST_CASE(ui_displays_map_drag_across_monitors_updates_target_and_combo) {
  Harness automatic;
  automatic.rec.clock_size = ui::Size{400, 200};
  automatic.show_page(ui::SettingsPage::Displays);
  const ui::AccessibleItem* auto_secondary = automatic.item("displays.map.monitor.1");
  const ui::AccessibleItem* auto_marker = automatic.item("displays.map.marker");
  CHECK(auto_secondary != nullptr);
  CHECK(auto_marker != nullptr);
  if (auto_secondary != nullptr && auto_marker != nullptr) {
    const int sx = auto_marker->bounds.x + auto_marker->bounds.width / 2;
    const int sy = auto_marker->bounds.y + auto_marker->bounds.height / 2;
    const int tx = auto_secondary->bounds.x + auto_secondary->bounds.width / 2;
    const int ty = auto_secondary->bounds.y + auto_secondary->bounds.height / 2;
    automatic.ui().mouse_down(sx, sy);
    automatic.ui().mouse_move(tx, ty);
    automatic.build();
    CHECK(automatic.ui().edit_settings().monitor.target ==
          core::settings::MonitorTarget::Automatic);
    CHECK_EQ(automatic.ui().edit_settings().monitor.target_device_name,
             std::optional<std::string>("\\\\.\\DISPLAY2"));
    if (automatic.ui().edit_settings().monitor.x.has_value() &&
        automatic.ui().edit_settings().monitor.y.has_value()) {
      CHECK(*automatic.ui().edit_settings().monitor.x >= 3840);
      CHECK(*automatic.ui().edit_settings().monitor.x <= 6400 - 400);
      CHECK(*automatic.ui().edit_settings().monitor.y >= 0);
      CHECK(*automatic.ui().edit_settings().monitor.y <= 1440 - 200);
    }
    automatic.ui().mouse_up(tx, ty);
    automatic.build();
    const ui::AccessibleItem* auto_used = automatic.item("displays.map.monitor.1");
    CHECK(auto_used != nullptr);
    if (auto_used != nullptr) {
      CHECK(auto_used->name.find("Used now") != std::string::npos);
    }
    CHECK(automatic.has_text_containing("(used now)"));
  }

  Harness specific;
  specific.rec.clock_size = ui::Size{400, 200};
  specific.show_page(ui::SettingsPage::Displays);
  const ui::AccessibleItem* specific_secondary = specific.item("displays.map.monitor.1");
  CHECK(specific_secondary != nullptr);
  if (specific_secondary != nullptr) {
    specific.click_at(specific_secondary->bounds.x + specific_secondary->bounds.width / 2,
                      specific_secondary->bounds.y + specific_secondary->bounds.height / 2);
    CHECK(specific.ui().edit_settings().monitor.target ==
          core::settings::MonitorTarget::Specific);
    const ui::AccessibleItem* specific_marker = specific.item("displays.map.marker");
    const ui::AccessibleItem* specific_primary = specific.item("displays.map.monitor.0");
    CHECK(specific_marker != nullptr);
    CHECK(specific_primary != nullptr);
    if (specific_marker != nullptr && specific_primary != nullptr) {
      const int sx = specific_marker->bounds.x + specific_marker->bounds.width / 2;
      const int sy = specific_marker->bounds.y + specific_marker->bounds.height / 2;
      const int tx = specific_primary->bounds.x + specific_primary->bounds.width / 2;
      const int ty = specific_primary->bounds.y + specific_primary->bounds.height / 2;
      specific.ui().mouse_down(sx, sy);
      specific.ui().mouse_move(tx, ty);
      specific.build();
      CHECK(specific.ui().edit_settings().monitor.target ==
            core::settings::MonitorTarget::Specific);
      CHECK_EQ(specific.ui().edit_settings().monitor.target_device_name,
               std::optional<std::string>("\\\\.\\DISPLAY1"));
      CHECK_EQ(specific.ui().edit_settings().monitor.target_friendly_name,
               std::optional<std::string>("DELL U2720Q"));
      if (specific.ui().edit_settings().monitor.x.has_value() &&
          specific.ui().edit_settings().monitor.y.has_value()) {
        CHECK(*specific.ui().edit_settings().monitor.x >= 0);
        CHECK(*specific.ui().edit_settings().monitor.x <= 3840 - 400);
        CHECK(*specific.ui().edit_settings().monitor.y >= 0);
        CHECK(*specific.ui().edit_settings().monitor.y <= 2160 - 200);
      }
      specific.ui().mouse_up(tx, ty);
      specific.build();
    }
  }
}

TEST_CASE(ui_search_filters_settings_in_english_and_persian) {
  Harness en(Language::English, 96, 1040, 640);
  CHECK(en.item("search.box") != nullptr);
  CHECK(en.item("search.box")->role == ui::AccessibleRole::Edit);
  CHECK(!en.item("search.box")->name.empty());
  CHECK(en.item("search.box")->focusable);
  CHECK(en.has_text("Search (Ctrl+F)"));
  en.key(ui::UiKey::F, true);
  CHECK(en.ui().focused_id() == "search.box");
  CHECK(en.ui().search_query().empty());
  en.type("transparency");
  CHECK(en.ui().search_query() == "transparency");
  CHECK(en.ui().search_results_visible());
  const ui::AccessibleItem* first = en.item("search.result.0");
  const ui::AccessibleItem* second = en.item("search.result.1");
  CHECK(first != nullptr);
  CHECK(second != nullptr);
  if (first != nullptr) {
    CHECK(first->role == ui::AccessibleRole::Button);
    CHECK(first->name.find("Opacity") != std::string::npos);
    CHECK(first->name.find("Appearance") != std::string::npos);
  }
  if (second != nullptr) {
    CHECK(second->name.find("Window opacity") != std::string::npos);
  }
  CHECK(en.has_text("Opacity"));
  CHECK(en.has_text("Window opacity"));

  // Matching is case-insensitive and accepts tokens in any order.
  en.key(ui::UiKey::Escape);
  CHECK(en.ui().search_query().empty());
  en.type("SHOW SECONDS");
  CHECK(en.item("search.result.0") != nullptr);
  if (en.item("search.result.0") != nullptr) {
    CHECK(en.item("search.result.0")->name.find("Show seconds") != std::string::npos);
    CHECK(en.item("search.result.0")->name.find("Date") != std::string::npos);
  }

  // Empty state.
  en.key(ui::UiKey::Escape);
  en.type("zzzzz");
  CHECK(en.item("search.result.0") == nullptr);
  CHECK(en.has_text_containing("No settings match"));
  en.key(ui::UiKey::Escape);
  CHECK(en.ui().search_query().empty());
  CHECK(!en.ui().search_results_visible());

  Harness fa(Language::Persian, 96, 1040, 640);
  CHECK(fa.has_text("جستجو (Ctrl+F)"));
  fa.key(ui::UiKey::F, true);
  CHECK(fa.ui().focused_id() == "search.box");
  fa.type("شفافیت");
  CHECK(fa.ui().search_query() == "شفافیت");
  CHECK(fa.item("search.result.0") != nullptr);
  if (fa.item("search.result.0") != nullptr) {
    CHECK(fa.item("search.result.0")->name.find("شفافیت") != std::string::npos);
    CHECK(fa.item("search.result.0")->name.find("ظاهر") != std::string::npos);
  }
  CHECK(fa.has_text("شفافیت پنجره"));
}

TEST_CASE(ui_search_jump_scrolls_focuses_and_highlights) {
  Harness h(Language::English, 96, 1040, 640);
  h.key(ui::UiKey::F, true);
  h.type("window opacity");
  CHECK(h.item("search.result.0") != nullptr);
  if (h.item("search.result.0") != nullptr) {
    CHECK(h.item("search.result.0")->name.find("Window opacity") != std::string::npos);
  }
  h.key(ui::UiKey::Enter);
  CHECK(h.ui().page() == ui::SettingsPage::Appearance);
  CHECK(h.ui().focused_id() == "appearance.background.windowOpacity");
  CHECK(h.ui().search_highlight_id() == "appearance.background.windowOpacity");
  CHECK(!h.ui().search_results_visible());
  const ui::AccessibleItem* opacity = h.item("appearance.background.windowOpacity");
  CHECK(opacity != nullptr);
  if (opacity != nullptr) {
    CHECK(opacity->bounds.y >= 0);
    CHECK(opacity->bounds.bottom() <= 640);
  }
  // The highlight ring is cleared by the next key press.
  h.key(ui::UiKey::Tab);
  CHECK(h.ui().search_highlight_id().empty());

  // Jumping to a control inside the collapsed Advanced section opens it.
  Harness layout(Language::English, 96, 1040, 640);
  layout.key(ui::UiKey::F, true);
  layout.type("padding");
  layout.key(ui::UiKey::Enter);
  CHECK(layout.ui().page() == ui::SettingsPage::Appearance);
  CHECK(layout.item("appearance.layout.padding") != nullptr);
  CHECK(layout.ui().focused_id() == "appearance.layout.padding");
  CHECK(layout.ui().search_highlight_id() == "appearance.layout.padding");

  // Jumping to an analog-only control switches the clock type and focuses it.
  Harness analog(Language::English, 96, 1040, 640);
  analog.key(ui::UiKey::F, true);
  analog.type("design");
  CHECK(analog.item("search.result.0") != nullptr);
  analog.key(ui::UiKey::Enter);
  CHECK(analog.ui().page() == ui::SettingsPage::General);
  CHECK(analog.ui().edit_analog_settings().display == core::settings::ClockDisplayMode::Analog);
  CHECK(analog.ui().focused_id().rfind("clock.analog.face.", 0) == 0);
  CHECK(analog.ui().search_highlight_id() == analog.ui().focused_id());

  // Jumping to a sub-tab page reaches its control.
  Harness startup(Language::English, 96, 1040, 640);
  startup.key(ui::UiKey::F, true);
  startup.type("login");
  startup.key(ui::UiKey::Enter);
  CHECK(startup.ui().page() == ui::SettingsPage::Startup);
  CHECK(startup.ui().focused_id() == "startup.runAtLogin");
}

TEST_CASE(ui_search_keyboard_navigation_empty_state_and_rtl) {
  Harness h(Language::English, 96, 1040, 640);
  h.key(ui::UiKey::F, true);
  h.type("opacity");
  CHECK(h.item("search.result.0") != nullptr);
  CHECK(h.item("search.result.1") != nullptr);
  if (h.item("search.result.0") != nullptr) {
    CHECK(h.item("search.result.0")->name.find("Opacity") != std::string::npos);
  }
  if (h.item("search.result.1") != nullptr) {
    CHECK(h.item("search.result.1")->name.find("Window opacity") != std::string::npos);
  }
  h.key(ui::UiKey::Enter);
  CHECK(h.ui().focused_id() == "appearance.background.opacity");

  Harness second(Language::English, 96, 1040, 640);
  second.key(ui::UiKey::F, true);
  second.type("opacity");
  second.key(ui::UiKey::Down);
  second.key(ui::UiKey::Enter);
  CHECK(second.ui().focused_id() == "appearance.background.windowOpacity");

  // Backspace and Delete edit the query; Escape clears it first, then leaves the box.
  Harness clear(Language::English, 96, 1040, 640);
  clear.key(ui::UiKey::F, true);
  clear.type("zzzz");
  CHECK(clear.item("search.result.0") == nullptr);
  CHECK(clear.has_text_containing("No settings match"));
  clear.key(ui::UiKey::Backspace);
  CHECK(clear.ui().search_query() == "zzz");
  clear.key(ui::UiKey::Delete);
  CHECK(clear.ui().search_query().empty());
  CHECK(!clear.ui().search_results_visible());
  clear.key(ui::UiKey::Escape);
  CHECK(clear.ui().focused_id() == "nav.clock");

  Harness escape(Language::English, 96, 1040, 640);
  escape.key(ui::UiKey::F, true);
  escape.type("colour");
  CHECK(!escape.ui().search_query().empty());
  escape.key(ui::UiKey::Escape);
  CHECK(escape.ui().search_query().empty());
  CHECK(escape.ui().focused_id() == "search.box");
  escape.key(ui::UiKey::Escape);
  CHECK(escape.ui().focused_id() == "nav.clock");

  // RTL mirrors the search box and the results panel; clicking a row jumps too.
  Harness persian(Language::Persian, 96, 1040, 640);
  const ui::Rect fa_nav = persian.bounds("nav.clock");
  const ui::Rect fa_search = persian.bounds("search.box");
  CHECK_EQ(fa_search.x, fa_nav.x);
  CHECK_EQ(fa_search.width, fa_nav.width);
  CHECK(fa_search.bottom() < fa_nav.y);
  persian.key(ui::UiKey::F, true);
  persian.type("شفافیت");
  CHECK(persian.item("search.result.0") != nullptr);
  const ui::SceneCommand* label = persian.find_text("شفافیت پنجره");
  CHECK(label != nullptr);
  if (label != nullptr) {
    CHECK(label->rtl);
    CHECK(label->align == ui::TextAlign::Right);
  }
  const ui::AccessibleItem* row = persian.item("search.result.1");
  CHECK(row != nullptr);
  if (row != nullptr) {
    persian.click_at(row->bounds.x + row->bounds.width / 2,
                     row->bounds.y + row->bounds.height / 2);
    CHECK(persian.ui().page() == ui::SettingsPage::Appearance);
    CHECK(persian.ui().focused_id() == "appearance.background.windowOpacity");
  }
}


TEST_CASE(ui_light_palette_meets_aa_contrast_and_dark_stays_default) {
  const ui::ThemePalette light = ui::light_palette();
  CHECK(contrast_ratio(light.text, light.page) >= 4.5);
  CHECK(contrast_ratio(light.text, light.card) >= 4.5);
  CHECK(contrast_ratio(light.text, light.card_hover) >= 4.5);
  CHECK(contrast_ratio(light.text, light.field) >= 4.5);
  CHECK(contrast_ratio(light.text, light.nav_selected) >= 4.5);
  CHECK(contrast_ratio(light.muted, light.page) >= 4.5);
  CHECK(contrast_ratio(light.muted, light.card) >= 4.5);
  CHECK(contrast_ratio(light.muted, light.field) >= 4.5);
  CHECK(contrast_ratio(light.muted, light.preview_page) >= 4.5);
  CHECK(contrast_ratio(light.accent, light.page) >= 4.5);
  CHECK(contrast_ratio(light.accent, light.card) >= 4.5);
  CHECK(contrast_ratio(light.on_accent, light.accent_fill) >= 4.5);
  CHECK(contrast_ratio(light.on_accent, light.accent_fill_hover) >= 4.5);
  CHECK(contrast_ratio(light.on_accent, light.accent_fill_pressed) >= 4.5);
  CHECK(contrast_ratio(light.warning, light.card) >= 4.5);
  CHECK(contrast_ratio(light.disabled_text, light.disabled_fill) >= 4.5);
  CHECK(contrast_ratio(light.control_border, light.card) >= 3.0);
  CHECK(contrast_ratio(light.control_border, light.field) >= 3.0);
  CHECK(contrast_ratio(light.focus_ring, light.card) >= 3.0);
  // The dark palette stays the default look.
  const ui::ThemePalette dark = ui::dark_palette();
  CHECK_EQ(dark.page, 0xFF15171Bu);
  CHECK_EQ(dark.card, 0xFF1E2126u);
  CHECK_EQ(dark.text, 0xFFEBECEFu);
  CHECK_EQ(dark.accent_fill, 0xFF2A6BE0u);
  CHECK_EQ(ui::SettingsUiCallbacks{}.theme, core::settings::SettingsTheme::Dark);
}

TEST_CASE(ui_theme_combo_defaults_to_dark_and_reports_selection) {
  Harness h(Language::English, 96, 1040, 4000);
  CHECK(h.item("general.theme") != nullptr);
  if (h.item("general.theme") != nullptr) {
    CHECK(h.item("general.theme")->role == ui::AccessibleRole::ComboBox);
    CHECK_EQ(h.item("general.theme")->name, std::string("Theme"));
  }
  CHECK(h.ui().theme() == core::settings::SettingsTheme::Dark);
  CHECK(!h.ui().light_theme());
  CHECK(h.has_text("Dark"));
  h.click("general.theme");
  h.key(ui::UiKey::Down);
  h.key(ui::UiKey::Enter);
  CHECK(h.ui().theme() == core::settings::SettingsTheme::Light);
  CHECK_EQ(h.rec.themes.size(), 1u);
  if (!h.rec.themes.empty()) {
    CHECK(h.rec.themes[0] == core::settings::SettingsTheme::Light);
  }
  CHECK(h.has_text("Light"));
  CHECK(!h.ui().has_unsaved_changes());
  h.click("general.theme");
  h.key(ui::UiKey::Down);
  h.key(ui::UiKey::Enter);
  CHECK(h.ui().theme() == core::settings::SettingsTheme::System);
  CHECK_EQ(h.rec.themes.size(), 2u);
  CHECK(h.has_text_containing("Follow Windows"));
  CHECK(!h.ui().has_unsaved_changes());

  // Choosing the already selected entry reports nothing.
  h.click("general.theme");
  h.key(ui::UiKey::Enter);
  CHECK_EQ(h.rec.themes.size(), 2u);

  // The theme is searchable and its jump focuses the combo.
  h.show_page(ui::SettingsPage::Backup);
  h.key(ui::UiKey::F, true);
  h.type("dark");
  CHECK(h.item("search.result.0") != nullptr);
  if (h.item("search.result.0") != nullptr) {
    CHECK(h.item("search.result.0")->name.find("Theme") != std::string::npos);
  }
  h.key(ui::UiKey::Enter);
  CHECK(h.ui().page() == ui::SettingsPage::General);
  CHECK(h.ui().focused_id() == "general.theme");

  // Persian captions and a restored initial selection.
  Harness fa(Language::Persian, 96, 1040, 4000, {}, {}, {},
             core::settings::SettingsTheme::Light);
  CHECK(fa.item("general.theme") != nullptr);
  CHECK(fa.ui().theme() == core::settings::SettingsTheme::Light);
  if (fa.item("general.theme") != nullptr) {
    CHECK_EQ(fa.item("general.theme")->name,
             std::string(core::localization::get_string(Language::Persian, "general.theme")));
  }
  CHECK(fa.has_text(std::string(core::localization::get_string(Language::Persian, "theme.light"))));
  CHECK(fa.has_text(
      std::string(core::localization::get_string(Language::Persian, "section.settingsTheme"))));
}

TEST_CASE(ui_every_page_builds_in_light_theme_in_both_languages_and_dpis) {
  for (const Language language : {Language::English, Language::Persian}) {
    for (const int dpi : {96, 144}) {
      Harness h(language, dpi, 1400, 2400);
      h.ui().set_light_theme(true);
      h.build();
      CHECK(h.ui().light_theme());
      for (int page = 0; page < ui::kSettingsPageCount; ++page) {
        h.show_page(static_cast<ui::SettingsPage>(page));
        CHECK(!h.ui().scene().commands().empty());
        if (!h.ui().scene().commands().empty()) {
          const ui::SceneCommand& background = h.ui().scene().commands().front();
          CHECK(background.type == ui::SceneCommandType::FillRect);
          CHECK_EQ(background.color, ui::light_palette().page);
        }
        CHECK(h.item("footer.ok") != nullptr);
        CHECK(h.item("footer.cancel") != nullptr);
      }
    }
  }
  Harness en(Language::English, 96, 1040, 640);
  en.ui().set_light_theme(true);
  en.build();
  const ui::SceneCommand* heading = en.find_text("Clock");
  CHECK(heading != nullptr);
  if (heading != nullptr) {
    CHECK_EQ(heading->color, ui::light_palette().text);
  }
  // High contrast still takes precedence over the light palette.
  en.ui().set_high_contrast_colors(ui::HighContrastColors{0xFF000000, 0xFF0000FF, 0xFF00FF00,
                                                          0xFFFF0000, 0xFF101010, 0xFF00FF00,
                                                          0xFF808080, 0xFF00FFFF});
  en.ui().set_high_contrast(true);
  en.build();
  CHECK(!en.ui().scene().commands().empty());
  if (!en.ui().scene().commands().empty()) {
    CHECK_EQ(en.ui().scene().commands().front().color, 0xFF000000u);
  }
  en.ui().set_high_contrast(false);
  en.build();
  const ui::SceneCommand* light_heading = en.find_text("Clock");
  CHECK(light_heading != nullptr);
  if (light_heading != nullptr) {
    CHECK_EQ(light_heading->color, ui::light_palette().text);
  }
}


TEST_CASE(ui_accessible_action_patterns_invoke_toggle_and_range) {
  Harness h(Language::English, 96, 1040, 4000);
  const ui::AccessibleItem* apply = h.item("footer.apply");
  CHECK(apply != nullptr);
  if (apply != nullptr) {
    CHECK(apply->role == ui::AccessibleRole::Button);
    CHECK(apply->invokable);
    CHECK(apply->enabled);
  }
  const ui::AccessibleItem* show_clock = h.item("general.showClock");
  CHECK(show_clock != nullptr);
  if (show_clock != nullptr) {
    CHECK(show_clock->role == ui::AccessibleRole::CheckBox);
    CHECK(show_clock->togglable);
    CHECK(show_clock->toggle_on);
  }
  const ui::AccessibleItem* raise = h.item("general.raiseOverFullscreen");
  CHECK(raise != nullptr);
  if (raise != nullptr) {
    CHECK(raise->togglable);
    CHECK(raise->enabled);
    CHECK(raise->toggle_on);
  }
  // Toggling runs the normal edit path; disabled switches reject the action.
  CHECK(h.ui().toggle_control("general.showClock"));
  h.build();
  CHECK(!h.ui().edit_settings().clock.show_clock);
  CHECK(h.item("general.showClock") != nullptr && !h.item("general.showClock")->toggle_on);
  CHECK(!h.ui().toggle_control("footer.apply"));
  CHECK(!h.ui().toggle_control("missing.control"));
  CHECK(h.ui().toggle_control("general.showClock"));
  h.build();
  CHECK(h.ui().edit_settings().clock.show_clock);
  Harness off(Language::English, 96, 1040, 4000,
              [](AppSettings& live) { live.window.always_on_top = false; });
  const ui::AccessibleItem* disabled_raise = off.item("general.raiseOverFullscreen");
  CHECK(disabled_raise != nullptr);
  if (disabled_raise != nullptr) {
    CHECK(disabled_raise->togglable);
    CHECK(!disabled_raise->enabled);
    CHECK(disabled_raise->toggle_on);
  }
  CHECK(!off.ui().toggle_control("general.raiseOverFullscreen"));

  h.show_page(ui::SettingsPage::Appearance);
  const ui::AccessibleItem* opacity = h.item("appearance.background.windowOpacity");
  CHECK(opacity != nullptr);
  double range_max = 0.0;
  if (opacity != nullptr) {
    CHECK(opacity->role == ui::AccessibleRole::Slider);
    CHECK(opacity->range_supported);
    CHECK(!opacity->range_read_only);
    CHECK(opacity->range_min < opacity->range_max);
    CHECK(opacity->range_value >= opacity->range_min);
    CHECK(opacity->range_value <= opacity->range_max);
    CHECK_EQ(opacity->range_small_change, 1.0);
    CHECK(opacity->range_large_change >= 1.0);
    range_max = opacity->range_max;
  }
  CHECK(h.ui().set_control_range_value("appearance.background.windowOpacity", 42.0));
  h.build();
  CHECK_EQ(h.ui().edit_settings().appearance.window_opacity, 42);
  CHECK(h.item("appearance.background.windowOpacity") != nullptr);
  if (h.item("appearance.background.windowOpacity") != nullptr) {
    CHECK_EQ(h.item("appearance.background.windowOpacity")->range_value, 42.0);
  }
  CHECK(h.item("footer.undo") != nullptr && h.item("footer.undo")->enabled);
  CHECK(h.ui().set_control_range_value("appearance.background.windowOpacity", 100000.0));
  h.build();
  CHECK(h.item("appearance.background.windowOpacity") != nullptr);
  if (h.item("appearance.background.windowOpacity") != nullptr) {
    CHECK_EQ(h.item("appearance.background.windowOpacity")->range_value, range_max);
  }
  CHECK(!h.ui().set_control_range_value("footer.apply", 5.0));
  CHECK(!h.ui().set_control_range_value("appearance.background.windowOpacity",
                                        std::numeric_limits<double>::quiet_NaN()));

  CHECK(h.item("appearance.preset.rename") != nullptr);
  if (h.item("appearance.preset.rename") != nullptr) {
    CHECK(!h.item("appearance.preset.rename")->enabled);
    CHECK(h.item("appearance.preset.rename")->invokable);
  }
  CHECK(!h.ui().invoke_control("appearance.preset.rename"));
  CHECK(!h.ui().invoke_control("missing.control"));

  // Invoking runs the control action: apply, navigation and page buttons.
  CHECK(h.ui().invoke_control("footer.apply"));
  h.build();
  CHECK_EQ(h.rec.apply_count, 1);
  CHECK(h.item("footer.undo") != nullptr && !h.item("footer.undo")->enabled);
  CHECK(h.ui().invoke_control("nav.clock"));
  h.build();
  CHECK(h.ui().page() == ui::SettingsPage::General);

  // A disabled slider rejects range changes and reports read-only.
  h.show_page(ui::SettingsPage::Behaviour);
  const ui::AccessibleItem* wait = h.item("behaviour.wait");
  CHECK(wait != nullptr);
  if (wait != nullptr) {
    CHECK(wait->range_supported);
    CHECK(!wait->enabled);
    CHECK(wait->range_read_only);
  }
  CHECK(!h.ui().set_control_range_value("behaviour.wait", 5.0));
}
