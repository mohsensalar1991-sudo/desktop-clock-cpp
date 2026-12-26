#pragma once

#include <windows.h>
#include <unknwn.h>

#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "desktop_clock/core/localization/language.hpp"
#include "desktop_clock/core/settings/analog_settings.hpp"
#include "desktop_clock/core/settings/settings.hpp"
#include "desktop_clock/core/settings/settings_session.hpp"
#include "desktop_clock/core/settings/ui_state_store.hpp"
#include "desktop_clock/ui/settings_ui.hpp"

namespace desktop_clock::render {
class SettingsRenderer;
}

namespace desktop_clock::platform {

// The Settings window of the native edition: a normal sizeable Win32 window
// that hosts the custom-drawn ui::SettingsUi. It owns the window state
// (size, maximized, language in settings.ui.json), paints the UI scene with
// the Direct2D SettingsRenderer and forwards input to the UI model. The
// application creates a fresh window each time Settings is opened, so closing
// it releases every resource it held.
class SettingsWindow {
 public:
  struct Callbacks {
    std::function<void(const core::settings::AppSettings&)> preview_changed;
    std::function<bool(core::settings::AppSettings&)> apply_requested;
    std::function<void(const core::settings::AppSettings&,
                       const core::settings::AnalogClockSettings&)>
        native_preview_changed;
    std::function<bool(core::settings::AppSettings&,
                       core::settings::AnalogClockSettings&)>
        native_apply_requested;
    std::function<void(core::localization::Language)> language_changed;
    std::function<void()> reveal_clock_requested;
    std::function<void()> position_applied;
    std::function<std::string(const std::string&)> resolve_monitor_name;
    std::function<std::shared_ptr<const ui::SceneImage>(
        const core::settings::AppSettings&, const core::settings::AnalogClockSettings&, int dpi)>
        widget_preview_renderer;
    std::function<ui::Size()> clock_size_provider;
    std::function<void()> closed;
  };

  SettingsWindow(HINSTANCE instance, std::filesystem::path data_directory,
                 const core::settings::AppSettings& live,
                 core::localization::Language language, Callbacks callbacks,
                 bool is_portable = false,
                 const core::settings::AnalogClockSettings& analog_live = {});
  ~SettingsWindow();

  SettingsWindow(const SettingsWindow&) = delete;
  SettingsWindow& operator=(const SettingsWindow&) = delete;

  bool open(ui::SettingsPage page = ui::SettingsPage::General);
  void activate();
  void show_page(ui::SettingsPage page);
  void close();
  bool is_open() const noexcept { return hwnd_ != nullptr; }
  HWND handle() const noexcept { return hwnd_; }
  // True when the light palette and light title bar are in effect.
  bool light_theme() const noexcept { return light_theme_; }

  void sync_window_from_live(const core::settings::AppSettings& live,
                             unsigned window_fields = core::settings::kAllWindowFields);
  void sync_position_from_live(const core::settings::AppSettings& live);
  void report_startup_registration(bool succeeded);

  // Time from open() until the first painted frame, in milliseconds.
  double first_paint_ms() const;

  // Used by the UI Automation provider.
  std::vector<ui::AccessibleItem> accessible_items_snapshot() const;
  void focus_control(const std::string& id);
  // UI Automation action patterns; return true when the control accepted the
  // action and the scene was rebuilt for the new state.
  bool invoke_control(const std::string& id);
  bool toggle_control(const std::string& id);
  bool set_control_range_value(const std::string& id, double value);

 private:
  static LRESULT CALLBACK window_proc(HWND window, UINT message, WPARAM wparam, LPARAM lparam);
  LRESULT handle_message(HWND window, UINT message, WPARAM wparam, LPARAM lparam);

  void ensure_scene(int width, int height);
  void invalidate_scene();
  void apply_window_frame();
  void fit_to_work_area(bool center);
  void update_min_max_info(MINMAXINFO* info) const;
  void save_window_state();
  void refresh_high_contrast();
  void refresh_theme();
  std::optional<std::string> choose_file_path(bool save, const char* title_key,
                                              const char* filter_key);

  HINSTANCE instance_;
  std::filesystem::path data_directory_;
  Callbacks callbacks_;
  core::localization::Language language_;
  core::settings::AppSettings live_settings_;
  core::settings::AnalogClockSettings analog_live_;
  core::settings::UiStateStore ui_store_;
  core::settings::UiState ui_state_;
  bool is_portable_ = false;

  std::unique_ptr<render::SettingsRenderer> renderer_;
  std::unique_ptr<ui::SettingsUi> ui_;
  HWND hwnd_ = nullptr;
  bool window_class_registered_ = false;
  int dpi_ = 96;
  int normal_client_width_ = 0;
  int normal_client_height_ = 0;
  bool maximized_ = false;
  bool scene_valid_ = false;
  int built_width_ = 0;
  int built_height_ = 0;
  bool tracking_mouse_leave_ = false;
  bool search_highlight_timer_ = false;
  int wheel_accumulator_ = 0;
  bool high_contrast_ = false;
  ui::HighContrastColors high_contrast_colors_;
  bool system_light_ = false;
  bool light_theme_ = false;

  LARGE_INTEGER qpc_start_{};
  LARGE_INTEGER qpc_first_paint_{};
  bool first_paint_recorded_ = false;

  // UI Automation root provider (kept alive for the window's lifetime).
  IUnknown* uia_root_ = nullptr;
};

}  // namespace desktop_clock::platform
