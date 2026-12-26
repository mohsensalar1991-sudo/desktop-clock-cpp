// Renders screenshots of the Settings UI through the software test renderer
// (Direct2D into a WIC bitmap, no window needed). The pictures come from this
// test renderer, not from a real Windows desktop session.

#include <windows.h>

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "desktop_clock/core/datetime.hpp"
#include "desktop_clock/core/localization/strings.hpp"
#include "desktop_clock/core/settings/default_settings.hpp"
#include "desktop_clock/render/clock_renderer.hpp"
#include "desktop_clock/render/settings_renderer.hpp"
#include "desktop_clock/ui/settings_ui.hpp"

namespace {

namespace core = desktop_clock::core;
using core::localization::Language;
using desktop_clock::render::SettingsRenderer;
using desktop_clock::ui::AccessibleItem;
using desktop_clock::ui::SettingsPage;
using desktop_clock::ui::SettingsUi;
using desktop_clock::ui::SceneImage;

const AccessibleItem* find_item(const SettingsUi& ui, const std::string& id) {
  for (const AccessibleItem& item : ui.accessible_items()) {
    if (item.id == id) {
      return &item;
    }
  }
  return nullptr;
}

void click_item(SettingsUi& ui, int width, int height, const std::string& id) {
  const AccessibleItem* found = find_item(ui, id);
  if (found == nullptr) {
    return;
  }
  const int x = found->bounds.x + found->bounds.width / 2;
  const int y = found->bounds.y + found->bounds.height / 2;
  ui.mouse_down(x, y);
  ui.mouse_up(x, y);
  ui.build(width, height);
}

}  // namespace

int main(int argc, char** argv) {
  const std::filesystem::path output =
      argc > 1 ? std::filesystem::path(argv[1]) : std::filesystem::path("settings-shots");
  std::error_code ec;
  std::filesystem::create_directories(output, ec);

  SettingsRenderer renderer;
  if (!renderer.ready()) {
    std::printf("SettingsRenderer not ready\n");
    return 1;
  }
  desktop_clock::render::ClockRenderer clock_renderer;

  int rendered = 0;
  auto shot_with_theme = [&](const std::string& name, Language language, SettingsPage page,
                             int width, int height, bool scroll_to_bottom,
                             const std::function<void(SettingsUi&, int, int)>& interact,
                             bool high_contrast, bool light_theme) {
    core::settings::AppSettings live = core::settings::create_default_settings();
    desktop_clock::ui::SettingsUiCallbacks callbacks;
    callbacks.apply_requested = [](core::settings::AppSettings&) { return true; };
    callbacks.time_provider = [] { return std::string("12:34:56"); };
    callbacks.widget_preview_renderer =
        [&clock_renderer](const core::settings::AppSettings& settings,
                          const core::settings::AnalogClockSettings& analog,
                          int dpi) -> std::shared_ptr<const SceneImage> {
      if (!clock_renderer.ready()) {
        return nullptr;
      }
      const float scale = std::clamp(static_cast<float>(dpi) / 96.0f, 1.0f, 3.0f);
      const desktop_clock::render::WidgetFrame frame = clock_renderer.build(
          core::DateTime(2026, 3, 21, 15, 4, 5), settings, analog, scale, 0);
      desktop_clock::render::RenderSurface surface;
      if (!clock_renderer.paint(frame, surface)) {
        return nullptr;
      }
      auto image = std::make_shared<SceneImage>();
      image->width = surface.width();
      image->height = surface.height();
      image->pixels = surface.pixels();
      return image;
    };
    callbacks.installed_fonts_provider = [&renderer] { return renderer.installed_families(); };
    callbacks.monitors_provider = [] {
      std::vector<desktop_clock::ui::MonitorChoiceInfo> monitors;
      desktop_clock::ui::MonitorChoiceInfo primary;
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
      desktop_clock::ui::MonitorChoiceInfo secondary;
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
      monitors.push_back(primary);
      monitors.push_back(secondary);
      return monitors;
    };
    callbacks.running_processes_provider = [] {
      return std::vector<std::string>{"[System Process]", "explorer", "chrome", "vlc"};
    };
    callbacks.hotkey_availability_probe = [](int, int) { return true; };
    callbacks.is_portable_provider = [] { return false; };
    callbacks.data_directory_provider = [] {
      return std::string("C:\\Users\\User\\AppData\\Local\\DesktopClockNative");
    };
    callbacks.executable_path_provider = [] {
      return std::string("C:\\Apps\\DesktopClockNative.exe");
    };
    callbacks.startup_registered_provider = [] { return true; };
    callbacks.choose_export_path = []() -> std::optional<std::string> { return std::nullopt; };
    callbacks.choose_import_path = []() -> std::optional<std::string> { return std::nullopt; };
    callbacks.open_folder_requested = [](const std::string&) {};
    callbacks.position_applied = [] {};
    callbacks.now_provider = [] { return core::DateTime(2026, 3, 21, 15, 4, 5); };
    SettingsUi ui(live, language, 96, high_contrast, renderer, std::move(callbacks));
    if (light_theme) {
      ui.set_light_theme(true);
    }
    if (high_contrast) {
      desktop_clock::ui::HighContrastColors colors;
      colors.window = 0xFF000000;
      colors.window_text = 0xFFFFFF00;
      colors.highlight = 0xFF00FF00;
      colors.highlight_text = 0xFF000000;
      colors.button_face = 0xFF202020;
      colors.button_text = 0xFFFFFFFF;
      colors.gray_text = 0xFFC0C0C0;
      colors.hot_light = 0xFF00FFFF;
      ui.set_high_contrast_colors(colors);
    }
    ui.show_page(page);
    ui.build(width, height);
    if (scroll_to_bottom) {
      ui.mouse_wheel(-100, width / 2 + 50, height / 2);
      ui.build(width, height);
    }
    if (interact) {
      interact(ui, width, height);
    }
    const std::filesystem::path file = output / name;
    if (!renderer.paint_to_png(ui.scene(), width, height, 96, file)) {
      std::printf("SHOT_FAILED %s\n", name.c_str());
      return;
    }
    ++rendered;
    std::printf("SHOT %s %dx%d\n", name.c_str(), width, height);
  };
  auto shot = [&](const std::string& name, Language language, SettingsPage page, int width,
                  int height, bool scroll_to_bottom,
                  const std::function<void(SettingsUi&, int, int)>& interact, bool high_contrast) {
    shot_with_theme(name, language, page, width, height, scroll_to_bottom, interact, high_contrast,
                    false);
  };

  const int w = 1040;
  const int h = 640;
  const int full = 1200;
  const int expanded = 2000;
  const int appearance_full = 1500;
  shot("clock-en.png", Language::English, SettingsPage::General, w, h, false, nullptr, false);
  shot("clock-fa.png", Language::Persian, SettingsPage::General, w, h, false, nullptr, false);
  shot("clock-analog-fa.png", Language::Persian, SettingsPage::General, w, full, false,
       [](SettingsUi& ui, int width, int height) {
         click_item(ui, width, height, "clock.display.analog");
       },
       false);
  shot("clock-analog-en.png", Language::English, SettingsPage::General, w, full, false,
       [](SettingsUi& ui, int width, int height) {
         click_item(ui, width, height, "clock.display.analog");
       },
       false);
  shot("clock-analog-luxury-fa.png", Language::Persian, SettingsPage::General, w, full, false,
       [](SettingsUi& ui, int width, int height) {
         click_item(ui, width, height, "clock.display.analog");
         click_item(ui, width, height, "clock.analog.face.luxury");
         click_item(ui, width, height, "clock.digits.persian");
       },
       false);
  shot("clock-analog-classic-en.png", Language::English, SettingsPage::General, w, full, false,
       [](SettingsUi& ui, int width, int height) {
         click_item(ui, width, height, "clock.display.analog");
         click_item(ui, width, height, "clock.analog.face.classic");
         click_item(ui, width, height, "clock.analog.numbers");
         ui.key_down(desktop_clock::ui::UiKey::Down, false, false, false);
         ui.key_down(desktop_clock::ui::UiKey::Down, false, false, false);
         ui.key_down(desktop_clock::ui::UiKey::Enter, false, false, false);
         ui.build(width, height);
       },
       false);
  shot("appearance-en.png", Language::English, SettingsPage::Appearance, w, h, false, nullptr,
       false);
  shot("appearance-fa.png", Language::Persian, SettingsPage::Appearance, w, h, false, nullptr,
       false);
  shot("appearance-full-en.png", Language::English, SettingsPage::Appearance, w, appearance_full,
       false, nullptr, false);
  shot("appearance-full-fa.png", Language::Persian, SettingsPage::Appearance, w, appearance_full,
       false, nullptr, false);
  shot("appearance-preview-en.png", Language::English, SettingsPage::Appearance, w, 720, false,
       nullptr, false);
  shot("appearance-preview-fa.png", Language::Persian, SettingsPage::Appearance, w, 720, false,
       nullptr, false);
  shot("appearance-preview-collapsed-en.png", Language::English, SettingsPage::Appearance, w, h,
       false,
       [](SettingsUi& ui, int width, int height) {
         click_item(ui, width, height, "appearance.preview");
       },
       false);
  shot("appearance-undo-redo-en.png", Language::English, SettingsPage::Appearance, w, 760, false,
       [](SettingsUi& ui, int width, int height) {
         click_item(ui, width, height, "appearance.background.fixedSize");
         click_item(ui, width, height, "appearance.background.mode.transparent");
         click_item(ui, width, height, "footer.undo");
       },
       false);
  shot("appearance-undo-redo-fa.png", Language::Persian, SettingsPage::Appearance, w, 760, false,
       [](SettingsUi& ui, int width, int height) {
         click_item(ui, width, height, "appearance.background.fixedSize");
         click_item(ui, width, height, "appearance.background.mode.transparent");
         click_item(ui, width, height, "footer.undo");
       },
       false);
  shot("appearance-advanced-en.png", Language::English, SettingsPage::Appearance, w, expanded,
       false,
       [](SettingsUi& ui, int width, int height) {
         click_item(ui, width, height, "appearance.advanced");
       },
       false);
  shot("appearance-advanced-fa.png", Language::Persian, SettingsPage::Appearance, w, expanded,
       false,
       [](SettingsUi& ui, int width, int height) {
         click_item(ui, width, height, "appearance.advanced");
       },
       false);
  shot("appearance-persian-text-fa.png", Language::Persian, SettingsPage::Appearance, w, h, false,
       [](SettingsUi& ui, int width, int height) {
         click_item(ui, width, height, "appearance.text.section.persian");
       },
       false);
  shot("date-en.png", Language::English, SettingsPage::DateTime, w, h, false, nullptr, false);
  shot("date-fa.png", Language::Persian, SettingsPage::DateTime, w, h, false, nullptr, false);
  shot("date-combo-en.png", Language::English, SettingsPage::DateTime, w, full, false,
       [](SettingsUi& ui, int width, int height) {
         click_item(ui, width, height, "datetime.persian.format");
       },
       false);
  shot("date-combo-fa.png", Language::Persian, SettingsPage::DateTime, w, full, false,
       [](SettingsUi& ui, int width, int height) {
         click_item(ui, width, height, "datetime.persian.format");
       },
       false);
  shot("window-displays-en.png", Language::English, SettingsPage::Displays, w, h, false, nullptr,
       false);
  shot("window-displays-fa.png", Language::Persian, SettingsPage::Displays, w, h, false, nullptr,
       false);
  shot("window-displays-map-en.png", Language::English, SettingsPage::Displays, w, 760, false,
       nullptr, false);
  shot("window-displays-map-fa.png", Language::Persian, SettingsPage::Displays, w, 760, false,
       nullptr, false);
  shot("window-displays-map-selected-en.png", Language::English, SettingsPage::Displays, w, 760,
       false,
       [](SettingsUi& ui, int width, int height) {
         click_item(ui, width, height, "displays.map.monitor.1");
       },
       false);
  shot("window-behaviour-en.png", Language::English, SettingsPage::Behaviour, w, h, false, nullptr,
       false);
  shot("window-behaviour-fa.png", Language::Persian, SettingsPage::Behaviour, w, h, false, nullptr,
       false);
  shot("system-startup-en.png", Language::English, SettingsPage::Startup, w, h, false, nullptr,
       false);
  shot("system-startup-fa.png", Language::Persian, SettingsPage::Startup, w, h, false, nullptr,
       false);
  shot("system-shortcuts-en.png", Language::English, SettingsPage::Shortcuts, w, h, false, nullptr,
       false);
  shot("system-shortcuts-fa.png", Language::Persian, SettingsPage::Shortcuts, w, h, false, nullptr,
       false);
  shot("system-backup-en.png", Language::English, SettingsPage::Backup, w, h, false, nullptr,
       false);
  shot("system-backup-fa.png", Language::Persian, SettingsPage::Backup, w, h, false, nullptr,
       false);
  shot("system-language-en.png", Language::English, SettingsPage::Language, w, h, false, nullptr,
       false);
  shot("system-language-fa.png", Language::Persian, SettingsPage::Language, w, h, false, nullptr,
       false);
  shot("system-about-en.png", Language::English, SettingsPage::About, w, h, false, nullptr, false);
  shot("system-about-fa.png", Language::Persian, SettingsPage::About, w, h, false, nullptr, false);
  shot("high-contrast-clock-en.png", Language::English, SettingsPage::General, w, h, false, nullptr,
       true);
  shot("unsaved-dialog-en.png", Language::English, SettingsPage::Appearance, w, full, false,
       [](SettingsUi& ui, int width, int height) {
         click_item(ui, width, height, "appearance.background.fixedSize");
         ui.request_close();
         ui.build(width, height);
       },
       false);
  shot("unsaved-dialog-fa.png", Language::Persian, SettingsPage::Appearance, w, full, false,
       [](SettingsUi& ui, int width, int height) {
         click_item(ui, width, height, "appearance.background.fixedSize");
         ui.request_close();
         ui.build(width, height);
       },
       false);
  shot("preset-dialog-en.png", Language::English, SettingsPage::Appearance, w, h, false,
       [](SettingsUi& ui, int width, int height) {
         click_item(ui, width, height, "appearance.preset.save");
       },
       false);
  shot("preset-dialog-fa.png", Language::Persian, SettingsPage::Appearance, w, h, false,
       [](SettingsUi& ui, int width, int height) {
         click_item(ui, width, height, "appearance.preset.save");
       },
       false);
  shot("restore-dialog-en.png", Language::English, SettingsPage::About, w, full, false,
       [](SettingsUi& ui, int width, int height) {
         click_item(ui, width, height, "about.restore");
       },
       false);
  shot("restore-dialog-fa.png", Language::Persian, SettingsPage::About, w, full, false,
       [](SettingsUi& ui, int width, int height) {
         click_item(ui, width, height, "about.restore");
       },
       false);
  shot("font-preview-en.png", Language::English, SettingsPage::Appearance, w, h, false,
       [](SettingsUi& ui, int width, int height) {
         click_item(ui, width, height, "appearance.clock.font");
       },
       false);
  shot("colour-dialog-en.png", Language::English, SettingsPage::Appearance, w, h, false,
       [](SettingsUi& ui, int width, int height) {
         click_item(ui, width, height, "appearance.clock.colour");
       },
       false);
  shot("colour-dialog-fa.png", Language::Persian, SettingsPage::Appearance, w, h, false,
       [](SettingsUi& ui, int width, int height) {
         click_item(ui, width, height, "appearance.clock.colour");
       },
       false);
  shot("search-en.png", Language::English, SettingsPage::General, w, h, false,
       [](SettingsUi& ui, int width, int height) {
         ui.key_down(desktop_clock::ui::UiKey::F, true, false, false);
         ui.char_input("colour");
         ui.build(width, height);
       },
       false);
  shot("search-fa.png", Language::Persian, SettingsPage::General, w, h, false,
       [](SettingsUi& ui, int width, int height) {
         ui.key_down(desktop_clock::ui::UiKey::F, true, false, false);
         ui.char_input("رنگ");
         ui.build(width, height);
       },
       false);
  shot("search-empty-en.png", Language::English, SettingsPage::General, w, h, false,
       [](SettingsUi& ui, int width, int height) {
         ui.key_down(desktop_clock::ui::UiKey::F, true, false, false);
         ui.char_input("zzzz");
         ui.build(width, height);
       },
       false);
  shot("search-jump-en.png", Language::English, SettingsPage::General, w, h, false,
       [](SettingsUi& ui, int width, int height) {
         ui.key_down(desktop_clock::ui::UiKey::F, true, false, false);
         ui.char_input("window opacity");
         ui.build(width, height);
         ui.key_down(desktop_clock::ui::UiKey::Enter, false, false, false);
         ui.build(width, height);
       },
       false);
  shot_with_theme("light-clock-en.png", Language::English, SettingsPage::General, w, full, false,
                  nullptr, false, true);
  shot_with_theme("light-theme-combo-en.png", Language::English, SettingsPage::General, w, full,
                  false,
                  [](SettingsUi& ui, int width, int height) {
                    click_item(ui, width, height, "general.theme");
                  },
                  false, true);
  shot_with_theme("light-appearance-en.png", Language::English, SettingsPage::Appearance, w, 760,
                  false, nullptr, false, true);
  shot_with_theme("light-date-en.png", Language::English, SettingsPage::DateTime, w, h, false,
                  nullptr, false, true);
  shot_with_theme("light-displays-en.png", Language::English, SettingsPage::Displays, w, 760, false,
                  nullptr, false, true);
  shot_with_theme("light-clock-fa.png", Language::Persian, SettingsPage::General, w, h, false,
                  nullptr, false, true);

  std::printf("SETTINGS_SHOTS_OK %d\n", rendered);
  return 0;
}
