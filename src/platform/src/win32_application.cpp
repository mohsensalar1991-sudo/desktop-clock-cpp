#include "desktop_clock/platform/win32_application.hpp"

#include <windows.h>
#include <knownfolders.h>
#include <objbase.h>
#include <shellapi.h>
#include <shlobj.h>

#include <algorithm>
#include <filesystem>
#include <memory>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

#include "desktop_clock/core/app_identity.hpp"
#include "desktop_clock/core/app_paths.hpp"
#include "desktop_clock/core/localization/language.hpp"
#include "desktop_clock/core/localization/strings.hpp"
#include "desktop_clock/core/logging/file_log.hpp"
#include "desktop_clock/core/settings/analog_settings.hpp"
#include "desktop_clock/core/settings/settings_store.hpp"
#include "desktop_clock/core/settings/ui_state_store.hpp"
#include "desktop_clock/platform/foreground_watcher.hpp"
#include "desktop_clock/platform/hotkey_manager.hpp"
#include "desktop_clock/platform/monitor_identity.hpp"
#include "desktop_clock/platform/resource_ids.h"
#include "desktop_clock/platform/settings_services.hpp"
#include "desktop_clock/platform/settings_window.hpp"
#include "desktop_clock/platform/single_instance.hpp"
#include "desktop_clock/platform/startup_registration.hpp"
#include "desktop_clock/platform/widget_window.hpp"
#include "desktop_clock/render/clock_renderer.hpp"
#include "desktop_clock/ui/settings_ui.hpp"

namespace desktop_clock::platform {
namespace {

constexpr wchar_t kTrayWindowClassName[] = L"DesktopClockNative.TrayMessageWindow";
constexpr UINT kTrayCallbackMessage = WM_APP + 1;
constexpr UINT kApplyPreviewMessage = WM_APP + 2;
constexpr UINT kSettingsClosedMessage = WM_APP + 3;
constexpr UINT kTrayIconId = 1;
constexpr UINT_PTR kStartupDelayTimerId = 10;
constexpr UINT_PTR kAutoHideDelayTimerId = 11;

std::wstring to_wide(std::string_view utf8) {
  if (utf8.empty()) {
    return {};
  }
  const int length =
      MultiByteToWideChar(CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()), nullptr, 0);
  if (length <= 0) {
    return {};
  }
  std::wstring wide(static_cast<std::size_t>(length), L'\0');
  MultiByteToWideChar(CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()), wide.data(), length);
  return wide;
}

std::string wide_to_utf8(const std::wstring& wide) {
  if (wide.empty()) {
    return {};
  }
  const int length = WideCharToMultiByte(CP_UTF8, 0, wide.data(), static_cast<int>(wide.size()),
                                         nullptr, 0, nullptr, nullptr);
  if (length <= 0) {
    return {};
  }
  std::string utf8(static_cast<std::size_t>(length), '\0');
  WideCharToMultiByte(CP_UTF8, 0, wide.data(), static_cast<int>(wide.size()), utf8.data(), length,
                      nullptr, nullptr);
  return utf8;
}

bool ascii_equals_ignore_case(std::string_view left, std::string_view right) {
  if (left.size() != right.size()) {
    return false;
  }
  auto lower = [](char c) {
    return (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c;
  };
  for (std::size_t i = 0; i < left.size(); ++i) {
    if (lower(left[i]) != lower(right[i])) {
      return false;
    }
  }
  return true;
}

std::filesystem::path resolve_local_app_data() {
  std::filesystem::path base;
  PWSTR local_app_data = nullptr;
  if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &local_app_data)) &&
      local_app_data != nullptr) {
    base = std::filesystem::path(local_app_data);
    CoTaskMemFree(local_app_data);
  } else {
    wchar_t buffer[MAX_PATH] = {};
    const DWORD length = GetEnvironmentVariableW(L"LOCALAPPDATA", buffer, MAX_PATH);
    if (length > 0 && length < MAX_PATH) {
      base = std::filesystem::path(buffer);
    }
  }
  return base;
}

std::filesystem::path resolve_executable_path() {
  std::wstring buffer(MAX_PATH, L'\0');
  for (;;) {
    const DWORD length = GetModuleFileNameW(nullptr, buffer.data(),
                                            static_cast<DWORD>(buffer.size()));
    if (length == 0) {
      return {};
    }
    if (length < buffer.size()) {
      buffer.resize(length);
      return std::filesystem::path(buffer);
    }
    buffer.resize(buffer.size() * 2);
  }
}

std::vector<std::string> command_line_arguments() {
  std::vector<std::string> result;
  int argc = 0;
  LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
  if (argv == nullptr) {
    return result;
  }
  for (int i = 1; i < argc; ++i) {
    result.push_back(wide_to_utf8(argv[i]));
  }
  LocalFree(argv);
  return result;
}

struct AppPaths {
  std::filesystem::path executable_path;
  std::filesystem::path application_folder;
  std::filesystem::path data_directory;
  bool is_portable = false;
  bool launched_at_startup = false;
};

AppPaths resolve_app_paths() {
  AppPaths paths;
  paths.executable_path = resolve_executable_path();
  paths.application_folder = paths.executable_path.parent_path();
  if (paths.application_folder.empty()) {
    paths.application_folder = std::filesystem::current_path();
  }

  const std::vector<std::string> arguments = command_line_arguments();
  const bool portable_argument =
      core::has_command_line_flag(arguments, core::kPortableArgumentFlag);
  paths.launched_at_startup =
      core::has_command_line_flag(arguments, core::kStartupArgumentFlag);

  std::error_code ec;
  const bool portable_marker = std::filesystem::exists(
      paths.application_folder / std::filesystem::path(std::string(core::kPortableMarkerFileName)),
      ec) &&
                               !ec;
  paths.is_portable = portable_argument || portable_marker;
  paths.data_directory =
      core::resolve_data_directory(paths.application_folder, resolve_local_app_data(),
                                   portable_marker, portable_argument);
  return paths;
}

std::u16string path_to_u16(const std::filesystem::path& path) {
  const std::wstring wide = path.wstring();
  return std::u16string(wide.begin(), wide.end());
}

class TrayApplication {
 public:
  TrayApplication(HINSTANCE instance, AppPaths paths, std::string widget_title)
      : instance_(instance),
        paths_(std::move(paths)),
        widget_title_(std::move(widget_title)),
        ui_store_(paths_.data_directory) {}

  ~TrayApplication() {
    cleanup();
    if (window_class_registered_) {
      UnregisterClassW(kTrayWindowClassName, instance_);
    }
  }

  TrayApplication(const TrayApplication&) = delete;
  TrayApplication& operator=(const TrayApplication&) = delete;

  bool initialize() {
    log_ = std::make_unique<core::logging::FileLog>(paths_.data_directory,
                                                    "desktopclocknative");
    log_->info(std::string("Desktop Clock Native ") + std::string(core::kVersion) +
               " starting");
    log_->info(std::string("Data directory: ") + wide_to_utf8(paths_.data_directory.wstring()) +
               (paths_.is_portable ? " (portable)" : ""));

    WNDCLASSEXW window_class{};
    window_class.cbSize = sizeof(window_class);
    window_class.lpfnWndProc = &TrayApplication::window_proc;
    window_class.hInstance = instance_;
    window_class.lpszClassName = kTrayWindowClassName;
    window_class.hIcon = static_cast<HICON>(LoadImageW(
        instance_, MAKEINTRESOURCEW(IDI_APP_ICON), IMAGE_ICON, 0, 0,
        LR_DEFAULTSIZE | LR_DEFAULTCOLOR));
    if (RegisterClassExW(&window_class) != 0) {
      window_class_registered_ = true;
    } else if (GetLastError() != ERROR_CLASS_ALREADY_EXISTS) {
      return false;
    }

    const std::wstring title = to_wide(core::kAppName);
    window_ = CreateWindowExW(0, kTrayWindowClassName, title.c_str(), WS_OVERLAPPED, 0, 0, 0,
                              0, nullptr, nullptr, instance_, this);
    if (window_ == nullptr) {
      return false;
    }

    show_message_id_ = register_show_message();
    store_ = std::make_unique<core::settings::SettingsStore>(paths_.data_directory);
    const core::settings::SettingsLoadResult loaded = store_->load();
    live_settings_ = loaded.settings;
    last_widget_settings_ = live_settings_;
    analog_store_ = std::make_unique<core::settings::AnalogSettingsStore>(paths_.data_directory);
    analog_settings_ = analog_store_->load();
    if (loaded.recovered_from_error) {
      log_->warn("Settings were reset to defaults after a load error");
    }
    for (const std::string& note : loaded.notes) {
      log_->warn("Settings: " + note);
    }

    ui_state_ = ui_store_.load();
    if (ui_state_.ui_language.has_value()) {
      language_ = *ui_state_.ui_language;
    }

    renderer_ = std::make_unique<render::ClockRenderer>();
    if (!renderer_->ready()) {
      log_->error("Direct2D clock renderer could not be created");
      return false;
    }

    monitor_identity_ = std::make_unique<MonitorIdentityResolver>(paths_.data_directory);
    monitor_identity_->load();

    widget_ = std::make_unique<WidgetWindow>(instance_, *renderer_, live_settings_, widget_title_);
    widget_->set_analog_settings(analog_settings_);
    widget_->set_show_message(show_message_id_);
    widget_->set_monitor_name_resolver(
        [this](const std::string& saved_device_name, const std::vector<MonitorInfo>& monitors) {
          return resolve_monitor_name(saved_device_name, monitors);
        });
    widget_->set_save_callback([this](core::settings::AppSettings& value) {
      return handle_widget_persist(value);
    });
    widget_->set_context_menu_callback([this](HWND owner, POINT) { show_app_menu(owner); });
    widget_->set_settings_requested_callback([this] { request_settings(); });

    const core::settings::AppSettings& settings = live_settings_;
    std::string startup_error;
    if (!apply_startup_registration(settings.startup.run_at_windows_startup,
                                    wide_to_utf8(paths_.executable_path.wstring()),
                                    paths_.is_portable, &startup_error)) {
      log_->warn("Startup registration failed: " + startup_error);
    }

    hotkeys_ = std::make_unique<HotkeyManager>(window_);
    hotkeys_->pressed = [this](int identifier) { handle_hotkey(identifier); };
    hotkeys_->apply(settings.hotkeys);
    for (const auto& failure : hotkeys_->failures()) {
      log_->warn("Hotkey: " + failure.second);
    }

    watcher_.foreground_changed = [this](const std::string& name) {
      on_foreground_changed(name);
    };
    apply_runtime_settings();

    if (paths_.launched_at_startup && settings.startup.startup_delay_seconds > 0) {
      const int delay_seconds = std::clamp(settings.startup.startup_delay_seconds, 1, 120);
      widget_->set_startup_delay_hidden(true);
      SetTimer(window_, kStartupDelayTimerId, static_cast<UINT>(delay_seconds * 1000), nullptr);
    }

    if (!widget_->initialize()) {
      return false;
    }
    return true;
  }

  int run_message_loop() {
    MSG message{};
    while (GetMessageW(&message, nullptr, 0, 0) > 0) {
      TranslateMessage(&message);
      DispatchMessageW(&message);
    }
    return static_cast<int>(message.wParam);
  }

 private:
  static LRESULT CALLBACK window_proc(HWND window, UINT message, WPARAM wparam, LPARAM lparam) {
    TrayApplication* application = nullptr;
    if (message == WM_NCCREATE) {
      const auto* create = reinterpret_cast<const CREATESTRUCTW*>(lparam);
      application = static_cast<TrayApplication*>(create->lpCreateParams);
      SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(application));
      if (application != nullptr) {
        application->window_ = window;
      }
    } else {
      application = reinterpret_cast<TrayApplication*>(GetWindowLongPtrW(window, GWLP_USERDATA));
    }
    if (application != nullptr) {
      return application->handle_message(window, message, wparam, lparam);
    }
    return DefWindowProcW(window, message, wparam, lparam);
  }

  void cleanup() {
    has_pending_preview_ = false;
    preview_message_posted_ = false;
    if (settings_window_) {
      settings_window_->close();
      settings_window_.reset();
    }
    if (window_ != nullptr) {
      KillTimer(window_, kStartupDelayTimerId);
      KillTimer(window_, kAutoHideDelayTimerId);
    }
    watcher_.stop();
    hotkeys_.reset();
    destroy_widget();
    remove_tray_icon();
    if (log_ != nullptr) {
      log_->info("Application exiting");
      log_.reset();
    }
    if (window_ != nullptr) {
      HWND window = window_;
      window_ = nullptr;
      DestroyWindow(window);
    }
  }

  void destroy_widget() {
    if (widget_) {
      widget_->destroy();
      widget_.reset();
    }
    renderer_.reset();
  }

  std::wstring ui_text(const char* key) const {
    return to_wide(core::localization::get_string(language_, key));
  }

  // Applies the non-visual parts of the live settings: hotkey registration,
  // the auto-hide/topmost watcher and (on Apply) the startup entry. Returns
  // false when the startup registration could not be verified.
  bool apply_runtime_settings(bool update_registration = false) {
    const core::settings::AppSettings& settings = live_settings_;
    if (hotkeys_ != nullptr) {
      hotkeys_->apply(settings.hotkeys);
      if (log_ != nullptr) {
        for (const auto& failure : hotkeys_->failures()) {
          log_->warn("Hotkey: " + failure.second);
        }
      }
    }
    watcher_.set_watched_processes(settings.window.hidden_for_processes);
    const bool auto_hide =
        settings.window.auto_hide_enabled && !settings.window.hidden_for_processes.empty();
    const bool topmost_guard =
        settings.window.always_on_top && settings.startup.raise_over_fullscreen;
    if (!auto_hide && widget_) {
      widget_->set_hidden_for_application(false);
    }
    if (auto_hide || topmost_guard) {
      watcher_.start();
    } else {
      watcher_.stop();
    }
    bool startup_ok = true;
    if (update_registration) {
      std::string error;
      startup_ok = apply_startup_registration(settings.startup.run_at_windows_startup,
                                              wide_to_utf8(paths_.executable_path.wstring()),
                                              paths_.is_portable, &error);
      if (!startup_ok && log_ != nullptr) {
        log_->warn("Startup registration failed: " + error);
      }
    }
    return startup_ok;
  }

  // Called by the widget when one of its own actions (tray/hotkey toggle,
  // clock menu, drag) changed its settings. While the Settings window is
  // open the widget may be showing a live preview: only the window toggles
  // and the dragged position belong to this outside action, and they are
  // merged into the live configuration and the open window so Apply cannot
  // write the old value back (regression 3).
  bool handle_widget_persist(core::settings::AppSettings& value) {
    const core::settings::AppSettings previous = last_widget_settings_;
    last_widget_settings_ = value;
    if (settings_window_ != nullptr && settings_window_->is_open()) {
      const core::settings::WidgetChange change = core::settings::merge_widget_change(
          live_settings_, has_pending_preview_ ? &pending_preview_ : nullptr, previous, value);
      const bool saved = store_ != nullptr && store_->save(live_settings_);
      if (!saved && log_ != nullptr) {
        log_->error("Could not save the settings after a widget action");
      }
      if (change.window_fields != 0) {
        settings_window_->sync_window_from_live(live_settings_, change.window_fields);
      }
      if (change.position_changed) {
        settings_window_->sync_position_from_live(live_settings_);
      }
      return saved;
    }
    live_settings_ = value;
    const bool saved = store_ != nullptr && store_->save(live_settings_);
    if (!saved && log_ != nullptr) {
      log_->error("Could not save the settings after a widget action");
    }
    return saved;
  }

  // Live preview: rapid edits coalesce into one application of the latest
  // clone.
  void preview_from_settings(const core::settings::AppSettings& edited,
                             const core::settings::AnalogClockSettings& analog) {
    pending_preview_ = edited;
    pending_preview_analog_ = analog;
    has_pending_preview_ = true;
    if (window_ == nullptr) {
      apply_pending_preview();
      return;
    }
    if (!preview_message_posted_) {
      preview_message_posted_ = true;
      if (PostMessageW(window_, kApplyPreviewMessage, 0, 0) == FALSE) {
        preview_message_posted_ = false;
        apply_pending_preview();
      }
    }
  }

  void apply_pending_preview() {
    preview_message_posted_ = false;
    if (!has_pending_preview_ || widget_ == nullptr) {
      return;
    }
    const core::settings::AppSettings preview = pending_preview_;
    const core::settings::AnalogClockSettings preview_analog = pending_preview_analog_;
    has_pending_preview_ = false;
    widget_->apply_displayed_settings(preview, preview_analog);
    last_widget_settings_ = preview;
  }

  // Apply or OK from the Settings window: the edited clone becomes live,
  // runtime features follow it and the file is persisted. Returns false when
  // the save failed so the window can show the failure.
  bool apply_from_settings(core::settings::AppSettings& applied,
                           core::settings::AnalogClockSettings& applied_analog) {
    has_pending_preview_ = false;
    preview_message_posted_ = false;
    live_settings_ = applied;
    last_widget_settings_ = applied;
    analog_settings_ = applied_analog;
    if (widget_ != nullptr) {
      widget_->apply_displayed_settings(live_settings_, analog_settings_);
    }
    if (monitor_identity_) {
      monitor_identity_->resolve(std::string(), get_monitors());
    }
    const bool startup_ok = apply_runtime_settings(/*update_registration=*/true);
    if (settings_window_ != nullptr) {
      settings_window_->report_startup_registration(startup_ok);
    }
    const bool saved_settings = store_ != nullptr && store_->save(live_settings_);
    const bool saved_analog = analog_store_ != nullptr && analog_store_->save(analog_settings_);
    if (!saved_settings && log_ != nullptr) {
      log_->error("Could not save the settings from the Settings window");
    }
    if (!saved_analog && log_ != nullptr) {
      log_->error("Could not save the analog clock settings from the Settings window");
    }
    return saved_settings && saved_analog;
  }

  // Resolves a saved display name through its hardware identity and records a
  // renumbering or a missing display once in the log, so the manual Windows 11
  // multi-monitor check has an explicit trace.
  std::string resolve_monitor_name(const std::string& saved_device_name,
                                   const std::vector<MonitorInfo>& monitors) {
    if (!monitor_identity_ || saved_device_name.empty()) {
      return {};
    }
    const std::string resolved = monitor_identity_->resolve(saved_device_name, monitors);
    if (resolved.empty()) {
      if (logged_missing_display_ != saved_device_name) {
        logged_missing_display_ = saved_device_name;
        if (log_ != nullptr) {
          log_->warn("Saved display \"" + saved_device_name +
                     "\" is not connected; using the saved position or the primary display");
        }
      }
      logged_renumbered_from_.clear();
      logged_renumbered_to_.clear();
      return resolved;
    }
    logged_missing_display_.clear();
    if (!ascii_equals_ignore_case(resolved, saved_device_name)) {
      if (logged_renumbered_from_ != saved_device_name || logged_renumbered_to_ != resolved) {
        logged_renumbered_from_ = saved_device_name;
        logged_renumbered_to_ = resolved;
        if (log_ != nullptr) {
          log_->info("Display target \"" + saved_device_name + "\" resolved to \"" + resolved +
                     "\" through its hardware identity");
        }
      }
    } else {
      logged_renumbered_from_.clear();
      logged_renumbered_to_.clear();
    }
    return resolved;
  }

  void on_settings_closed() {
    has_pending_preview_ = false;
    preview_message_posted_ = false;
    settings_window_.reset();
    if (widget_ != nullptr) {
      widget_->apply_displayed_settings(live_settings_, analog_settings_);
      last_widget_settings_ = live_settings_;
    }
    // The Settings window, its UI model, its renderer and its Direct2D target
    // are gone. Ask Windows to page the now-unused resident pages back out so
    // the idle footprint returns to its pre-Settings level (the Phase 5
    // after-close target, option 2 of D-511). The private commit is kept for
    // the next open (the process heap reuses it, which is why repeated opens
    // plateau); only unused resident pages are trimmed, so the next Settings
    // open or widget paint faults them back in.
    SetProcessWorkingSetSize(GetCurrentProcess(), static_cast<SIZE_T>(-1),
                             static_cast<SIZE_T>(-1));
  }

  void on_language_changed(core::localization::Language language) {
    language_ = language;
    ui_state_.ui_language = language;
    ui_store_.save(ui_state_);
  }

  void request_settings(ui::SettingsPage page = ui::SettingsPage::General) {
    if (settings_window_ != nullptr) {
      if (settings_window_->is_open()) {
        settings_window_->show_page(page);
        settings_window_->activate();
        return;
      }
      settings_window_.reset();
    }
    SettingsWindow::Callbacks callbacks;
    callbacks.native_preview_changed =
        [this](const core::settings::AppSettings& edited,
               const core::settings::AnalogClockSettings& analog) {
          preview_from_settings(edited, analog);
        };
    callbacks.native_apply_requested =
        [this](core::settings::AppSettings& applied,
               core::settings::AnalogClockSettings& applied_analog) {
          return apply_from_settings(applied, applied_analog);
        };
    callbacks.language_changed = [this](core::localization::Language language) {
      on_language_changed(language);
    };
    callbacks.reveal_clock_requested = [this] {
      if (widget_ != nullptr) {
        widget_->set_user_visible(true);
      }
    };
    callbacks.position_applied = [this] {
      if (widget_ != nullptr) {
        widget_->adopt_saved_position();
      }
    };
    callbacks.resolve_monitor_name = [this](const std::string& saved_device_name) {
      return resolve_monitor_name(saved_device_name, get_monitors());
    };
    callbacks.widget_preview_renderer =
        [this](const core::settings::AppSettings& settings,
               const core::settings::AnalogClockSettings& analog,
               int dpi) -> std::shared_ptr<const ui::SceneImage> {
      if (renderer_ == nullptr || !renderer_->ready()) {
        return nullptr;
      }
      const float scale = std::clamp(static_cast<float>(dpi) / 96.0f, 1.0f, 3.0f);
      const render::WidgetFrame frame =
          renderer_->build(current_local_datetime(), settings, analog, scale, 0);
      render::RenderSurface surface;
      if (!renderer_->paint(frame, surface)) {
        return nullptr;
      }
      auto image = std::make_shared<ui::SceneImage>();
      image->width = surface.width();
      image->height = surface.height();
      image->pixels = surface.pixels();
      return image;
    };
    callbacks.clock_size_provider = [this]() -> ui::Size {
      if (widget_ == nullptr) {
        return ui::Size{320, 200};
      }
      const render::WidgetFrame& frame = widget_->current_frame();
      return ui::Size{std::max(1, frame.width), std::max(1, frame.height)};
    };
    callbacks.closed = [this] {
      if (window_ != nullptr) {
        PostMessageW(window_, kSettingsClosedMessage, 0, 0);
      }
    };
    settings_window_ = std::make_unique<SettingsWindow>(
        instance_, paths_.data_directory, live_settings_, language_, std::move(callbacks),
        paths_.is_portable, analog_settings_);
    if (!settings_window_->open(page)) {
      settings_window_.reset();
      if (log_ != nullptr) {
        log_->error("The Settings window could not be created");
      }
      const std::wstring title = ui_text("settings.title");
      const std::wstring message = to_wide(core::localization::format_string(
          language_, "settings.openFailed",
          {"The settings window could not be created."}));
      MessageBoxW(nullptr, message.c_str(), title.c_str(), MB_OK | MB_ICONWARNING);
    }
  }

  bool add_tray_icon() {
    notify_icon_ = {};
    notify_icon_.cbSize = sizeof(notify_icon_);
    notify_icon_.hWnd = window_;
    notify_icon_.uID = kTrayIconId;
    notify_icon_.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP;
    notify_icon_.uCallbackMessage = kTrayCallbackMessage;
    notify_icon_.hIcon = static_cast<HICON>(LoadImageW(
        instance_, MAKEINTRESOURCEW(IDI_APP_ICON), IMAGE_ICON, GetSystemMetrics(SM_CXSMICON),
        GetSystemMetrics(SM_CYSMICON), LR_DEFAULTCOLOR));
    if (notify_icon_.hIcon == nullptr) {
      return false;
    }

    const std::wstring tooltip = to_wide(core::kTrayTooltip);
    lstrcpynW(notify_icon_.szTip, tooltip.c_str(),
              static_cast<int>(ARRAYSIZE(notify_icon_.szTip)));

    if (Shell_NotifyIconW(NIM_ADD, &notify_icon_) == FALSE) {
      DestroyIcon(notify_icon_.hIcon);
      notify_icon_.hIcon = nullptr;
      return false;
    }
    tray_icon_added_ = true;
    return true;
  }

  void remove_tray_icon() {
    if (tray_icon_added_) {
      Shell_NotifyIconW(NIM_DELETE, &notify_icon_);
      tray_icon_added_ = false;
    }
    if (notify_icon_.hIcon != nullptr) {
      DestroyIcon(notify_icon_.hIcon);
      notify_icon_.hIcon = nullptr;
    }
  }

  void handle_menu_command(int command) {
    if (command == IDM_OPEN_SETTINGS) {
      request_settings();
      return;
    }
    if (command == IDM_ABOUT) {
      request_settings(ui::SettingsPage::About);
      return;
    }
    if (widget_ == nullptr) {
      return;
    }
    switch (command) {
      case IDM_TOGGLE_CLOCK:
        widget_->toggle_user_visible();
        break;
      case IDM_LOCK_POSITION:
        widget_->set_position_locked(!widget_->settings().window.position_locked);
        break;
      case IDM_ALWAYS_ON_TOP:
        widget_->set_always_on_top(!widget_->settings().window.always_on_top);
        break;
      case IDM_CLICK_THROUGH:
        widget_->set_click_through(!widget_->settings().window.click_through);
        break;
      case IDM_TRAY_EXIT:
        if (window_ != nullptr) {
          DestroyWindow(window_);
        }
        break;
      default:
        break;
    }
  }

  void handle_hotkey(int identifier) {
    if (widget_ == nullptr) {
      return;
    }
    switch (identifier) {
      case HotkeyManager::kHotkeyShowHide:
        widget_->toggle_user_visible();
        break;
      case HotkeyManager::kHotkeyClickThrough:
        widget_->set_click_through(!widget_->settings().window.click_through);
        break;
      case HotkeyManager::kHotkeyOpenSettings:
        request_settings();
        break;
      default:
        break;
    }
  }

  void show_app_menu(HWND owner) {
    if (widget_ == nullptr) {
      return;
    }
    POINT cursor{};
    if (GetCursorPos(&cursor) == FALSE) {
      return;
    }
    HMENU menu = CreatePopupMenu();
    if (menu == nullptr) {
      return;
    }
    const core::settings::AppSettings& settings = widget_->settings();
    const bool visible = widget_->is_widget_visible();
    const bool from_widget = owner == widget_->handle();
    const std::wstring settings_caption =
        ui_text(from_widget ? "tray.settings" : "tray.openSettings");
    const std::wstring toggle_caption = ui_text(visible ? "tray.hide" : "tray.show");
    const std::wstring lock_caption = ui_text("tray.lock");
    const std::wstring topmost_caption = ui_text("tray.alwaysOnTop");
    const std::wstring click_caption = ui_text("tray.clickThrough");
    const std::wstring about_caption = ui_text("tray.about");
    const std::wstring exit_caption = ui_text("tray.exit");

    AppendMenuW(menu, MF_STRING, IDM_OPEN_SETTINGS, settings_caption.c_str());
    SetMenuDefaultItem(menu, IDM_OPEN_SETTINGS, FALSE);
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, IDM_TOGGLE_CLOCK, toggle_caption.c_str());
    AppendMenuW(menu, MF_STRING | (settings.window.position_locked ? MF_CHECKED : 0),
                IDM_LOCK_POSITION, lock_caption.c_str());
    AppendMenuW(menu, MF_STRING | (settings.window.always_on_top ? MF_CHECKED : 0),
                IDM_ALWAYS_ON_TOP, topmost_caption.c_str());
    AppendMenuW(menu, MF_STRING | (settings.window.click_through ? MF_CHECKED : 0),
                IDM_CLICK_THROUGH, click_caption.c_str());
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    if (!from_widget) {
      AppendMenuW(menu, MF_STRING, IDM_ABOUT, about_caption.c_str());
    }
    AppendMenuW(menu, MF_STRING, IDM_TRAY_EXIT, exit_caption.c_str());

    SetForegroundWindow(owner);
    const int command = TrackPopupMenuEx(
        menu, TPM_RIGHTBUTTON | TPM_RETURNCMD | TPM_NONOTIFY, cursor.x, cursor.y, owner, nullptr);
    PostMessageW(owner, WM_NULL, 0, 0);
    DestroyMenu(menu);
    handle_menu_command(command);
  }

  void on_foreground_changed(const std::string& process_name) {
    if (widget_ == nullptr) {
      return;
    }
    if (process_name == "desktopclocknative") {
      return;
    }
    widget_->on_foreground_application_changed();

    const core::settings::AppSettings& settings = widget_->settings();
    if (!settings.window.auto_hide_enabled) {
      KillTimer(window_, kAutoHideDelayTimerId);
      pending_hide_for_foreground_ = false;
      widget_->set_hidden_for_application(false);
      return;
    }
    if (watcher_.should_hide_for(process_name)) {
      KillTimer(window_, kAutoHideDelayTimerId);
      pending_hide_for_foreground_ = false;
      widget_->set_hidden_for_application(true);
      return;
    }
    if (!widget_->is_user_visible()) {
      KillTimer(window_, kAutoHideDelayTimerId);
      pending_hide_for_foreground_ = false;
      widget_->set_hidden_for_application(false);
      return;
    }
    const int delay = std::clamp(settings.window.auto_hide_delay_seconds, 0, 600);
    if (delay == 0) {
      widget_->set_hidden_for_application(false);
      return;
    }
    pending_hide_for_foreground_ = true;
    KillTimer(window_, kAutoHideDelayTimerId);
    SetTimer(window_, kAutoHideDelayTimerId, static_cast<UINT>(delay * 1000), nullptr);
  }

  void on_auto_hide_delay_elapsed() {
    KillTimer(window_, kAutoHideDelayTimerId);
    if (!pending_hide_for_foreground_) {
      return;
    }
    pending_hide_for_foreground_ = false;
    const std::string current = watcher_.get_foreground_process_name();
    if (widget_ != nullptr && widget_->settings().window.auto_hide_enabled &&
        !watcher_.should_hide_for(current)) {
      widget_->set_hidden_for_application(false);
    }
  }

  LRESULT handle_message(HWND window, UINT message, WPARAM wparam, LPARAM lparam) {
    switch (message) {
      case WM_CREATE:
        // The clock must still start if Explorer is restarting and the tray is
        // temporarily unavailable; the tray icon is recreated with the shell.
        add_tray_icon();
        return 0;
      case kTrayCallbackMessage: {
        const UINT event = LOWORD(lparam);
        if (event == static_cast<UINT>(WM_RBUTTONUP) ||
            event == static_cast<UINT>(WM_CONTEXTMENU)) {
          show_app_menu(window);
        } else if (event == static_cast<UINT>(WM_LBUTTONUP) ||
                   event == static_cast<UINT>(WM_LBUTTONDBLCLK)) {
          request_settings();
        }
        return 0;
      }
      case kApplyPreviewMessage:
        apply_pending_preview();
        return 0;
      case kSettingsClosedMessage:
        on_settings_closed();
        return 0;
      case WM_HOTKEY:
        if (hotkeys_ != nullptr && hotkeys_->handle_message(static_cast<int>(wparam))) {
          return 0;
        }
        return 0;
      case WM_TIMER:
        if (wparam == kStartupDelayTimerId) {
          KillTimer(window, kStartupDelayTimerId);
          if (widget_ != nullptr) {
            widget_->set_startup_delay_hidden(false);
          }
          return 0;
        }
        if (wparam == kAutoHideDelayTimerId) {
          on_auto_hide_delay_elapsed();
          return 0;
        }
        break;
      case WM_COMMAND:
        handle_menu_command(static_cast<int>(LOWORD(wparam)));
        return 0;
      case WM_CLOSE:
        DestroyWindow(window);
        return 0;
      case WM_DESTROY:
        window_ = nullptr;
        cleanup();
        PostQuitMessage(0);
        return 0;
      default:
        break;
    }
    return DefWindowProcW(window, message, wparam, lparam);
  }

  HINSTANCE instance_;
  AppPaths paths_;
  std::string widget_title_;
  HWND window_ = nullptr;
  NOTIFYICONDATAW notify_icon_{};
  UINT show_message_id_ = 0;
  bool tray_icon_added_ = false;
  bool window_class_registered_ = false;
  bool pending_hide_for_foreground_ = false;
  core::settings::UiStateStore ui_store_;
  core::settings::UiState ui_state_;
  core::localization::Language language_ = core::localization::Language::English;
  core::settings::AppSettings live_settings_;
  core::settings::AppSettings last_widget_settings_;
  core::settings::AppSettings pending_preview_;
  core::settings::AnalogClockSettings analog_settings_;
  core::settings::AnalogClockSettings pending_preview_analog_;
  bool has_pending_preview_ = false;
  bool preview_message_posted_ = false;
  std::unique_ptr<core::settings::SettingsStore> store_;
  std::unique_ptr<core::settings::AnalogSettingsStore> analog_store_;
  std::unique_ptr<MonitorIdentityResolver> monitor_identity_;
  std::string logged_renumbered_from_;
  std::string logged_renumbered_to_;
  std::string logged_missing_display_;
  std::unique_ptr<render::ClockRenderer> renderer_;
  std::unique_ptr<WidgetWindow> widget_;
  std::unique_ptr<SettingsWindow> settings_window_;
  std::unique_ptr<HotkeyManager> hotkeys_;
  std::unique_ptr<core::logging::FileLog> log_;
  ForegroundWatcher watcher_;
};

}  // namespace

int run_application(HINSTANCE instance) {
  AppPaths paths = resolve_app_paths();
  const std::u16string data_path = path_to_u16(paths.data_directory);
  const std::string widget_title = core::widget_title_for_data_directory(data_path);
  const std::string mutex_name = core::mutex_name_for_data_directory(data_path);

  SingleInstanceGuard guard(mutex_name);
  if (!guard.is_first_instance()) {
    hand_over_to_running_instance(widget_title);
    return 0;
  }

  TrayApplication application(instance, std::move(paths), widget_title);
  if (!application.initialize()) {
    return 1;
  }
  return application.run_message_loop();
}

}  // namespace desktop_clock::platform
