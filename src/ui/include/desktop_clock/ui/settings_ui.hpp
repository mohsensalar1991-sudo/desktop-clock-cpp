#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "desktop_clock/core/datetime.hpp"
#include "desktop_clock/core/localization/language.hpp"
#include "desktop_clock/core/settings/analog_settings.hpp"
#include "desktop_clock/core/settings/settings.hpp"
#include "desktop_clock/core/settings/settings_session.hpp"
#include "desktop_clock/core/settings/ui_state_store.hpp"
#include "desktop_clock/ui/geometry.hpp"
#include "desktop_clock/ui/scene.hpp"
#include "desktop_clock/ui/text_measurer.hpp"
#include "desktop_clock/ui/theme.hpp"

namespace desktop_clock::ui {

enum class SettingsPage {
  General = 0,
  Appearance = 1,
  DateTime = 2,
  Displays = 3,
  Behaviour = 4,
  Shortcuts = 5,
  Startup = 6,
  About = 7,
  Backup = 8,
  Language = 9,
};

inline constexpr int kSettingsPageCount = 10;
inline constexpr int kSettingsTabCount = 5;

struct SettingSearchEntry;

enum class UiKey {
  Tab,
  Escape,
  Enter,
  Space,
  Up,
  Down,
  Left,
  Right,
  Home,
  End,
  PageUp,
  PageDown,
  Backspace,
  Delete,
  F4,
  S,
  F,
  Z,
  Y,
  Other,
};

enum class AccessibleRole {
  Button,
  CheckBox,
  RadioButton,
  Slider,
  ComboBox,
  Edit,
  List,
};

struct AccessibleItem {
  std::string id;
  std::string name;
  AccessibleRole role = AccessibleRole::Button;
  Rect bounds;
  bool enabled = true;
  bool focusable = false;
  bool focused = false;
  // UI Automation action pattern state: invokable buttons have an action,
  // togglable checkboxes and switches carry their on/off state, and sliders
  // carry their range and current value.
  bool invokable = false;
  bool togglable = false;
  bool toggle_on = false;
  bool range_supported = false;
  double range_value = 0.0;
  double range_min = 0.0;
  double range_max = 0.0;
  double range_small_change = 1.0;
  double range_large_change = 1.0;
  bool range_read_only = false;
};

// One display as the Displays page shows it, supplied by the platform.
struct MonitorChoiceInfo {
  std::string device_name;
  std::string friendly_name;
  int ordinal = 0;
  int bounds_left = 0;
  int bounds_top = 0;
  int bounds_width = 0;
  int bounds_height = 0;
  int work_left = 0;
  int work_top = 0;
  int work_right = 0;
  int work_bottom = 0;
  double scale = 1.0;
  bool is_primary = false;
};

enum class FooterState {
  Intro,
  Previewing,
  Saved,
  SaveFailed,
};

enum class SettingsDialog {
  None,
  UnsavedChanges,
  PresetName,
  ConfirmRemovePreset,
  Message,
  Color,
};

struct SettingsUiCallbacks {
  std::function<void(const core::settings::AppSettings&)> preview_changed;
  // Persists the applied settings; returns false when the save failed.
  std::function<bool(core::settings::AppSettings&)> apply_requested;
  std::function<void(const core::settings::AppSettings&,
                     const core::settings::AnalogClockSettings&)>
      native_preview_changed;
  std::function<bool(core::settings::AppSettings&,
                     core::settings::AnalogClockSettings&)>
      native_apply_requested;
  std::function<void(core::localization::Language)> language_changed;
  // Native-only settings window theme (persisted in settings.ui.json by the
  // platform, which selects the effective palette and title bar).
  core::settings::SettingsTheme theme = core::settings::SettingsTheme::Dark;
  std::function<void(core::settings::SettingsTheme)> theme_changed;
  std::function<void()> reveal_clock_requested;
  std::function<std::vector<std::string>()> installed_fonts_provider;
  // Native-only colour picker history (normalized #AARRGGBB hex strings).
  std::vector<std::string> recent_colors;
  std::function<void(const std::vector<std::string>&)> recent_colors_changed;
  std::function<void()> close_requested;
  std::function<std::string()> time_provider;
  // Phase 6 services, supplied by the platform (or fakes in the tests).
  std::function<std::vector<MonitorChoiceInfo>()> monitors_provider;
  // Maps a saved display device name to the device name Windows uses now.
  std::function<std::string(const std::string&)> canonical_monitor_device_name;
  std::function<std::vector<std::string>()> running_processes_provider;
  std::function<bool(int modifiers, int virtual_key)> hotkey_availability_probe;
  std::function<bool()> is_portable_provider;
  std::function<std::string()> data_directory_provider;
  std::function<std::string()> executable_path_provider;
  std::function<bool()> startup_registered_provider;
  std::function<std::optional<std::string>()> choose_export_path;
  std::function<std::optional<std::string>()> choose_import_path;
  std::function<void(const std::string& path)> open_folder_requested;
  std::function<void()> position_applied;
  std::function<core::DateTime()> now_provider;
  // Size of the real clock widget frame in physical pixels, used by the
  // display map to clamp the clock marker; a default is used when absent.
  std::function<Size()> clock_size_provider;
  // Renders the real clock widget frame for the current edit clone at the UI
  // DPI; null when the renderer is unavailable (the scene preview is used).
  std::function<std::shared_ptr<const SceneImage>(const core::settings::AppSettings&,
                                                  const core::settings::AnalogClockSettings&,
                                                  int dpi)>
      widget_preview_renderer;
};

// The custom lightweight Settings UI of the native edition. It owns the edit
// clone and the interaction state, builds a flat drawing scene for each frame
// and handles mouse and keyboard input; the platform window only forwards
// messages and paints the scene. The whole model is portable and unit-tested
// without a window.
class SettingsUi {
 public:
  SettingsUi(const core::settings::AppSettings& live,
             core::localization::Language language, int dpi, bool high_contrast,
             TextMeasurer& measurer, SettingsUiCallbacks callbacks,
             const core::settings::AnalogClockSettings& analog_live = {});

  SettingsUi(const SettingsUi&) = delete;
  SettingsUi& operator=(const SettingsUi&) = delete;

  void set_dpi(int dpi);
  int dpi() const noexcept { return dpi_; }
  void set_high_contrast(bool enabled);
  void set_high_contrast_colors(const HighContrastColors& colors);
  bool high_contrast() const noexcept { return high_contrast_; }
  // Selects the effective light palette chosen by the platform for the
  // persisted theme (high contrast always takes precedence).
  void set_light_theme(bool light);
  bool light_theme() const noexcept { return light_theme_; }
  core::settings::SettingsTheme theme() const noexcept { return theme_; }
  void set_language(core::localization::Language language);
  core::localization::Language language() const noexcept { return language_; }
  bool rtl() const noexcept;
  SettingsPage page() const noexcept { return page_; }
  void show_page(SettingsPage page);
  const core::settings::AppSettings& edit_settings() const noexcept { return edit_; }
  const core::settings::AppSettings& live_settings() const noexcept { return live_; }
  const core::settings::AnalogClockSettings& edit_analog_settings() const noexcept {
    return edit_analog_;
  }
  const core::settings::AnalogClockSettings& live_analog_settings() const noexcept {
    return live_analog_;
  }
  bool has_unsaved_changes() const;
  bool close_approved() const noexcept { return close_approved_; }
  bool focus_control(const std::string& id);
  // UI Automation action patterns by accessible control id; return true when
  // the control accepted the action.
  bool invoke_control(const std::string& id);
  bool toggle_control(const std::string& id);
  bool set_control_range_value(const std::string& id, double value);
  // Id of the control hit at a client point in the last built frame (empty
  // when no control is there); used by the tests and diagnostics.
  std::string hit_id_at(int x, int y) const;
  SettingsDialog dialog() const noexcept { return dialog_; }
  FooterState footer_state() const noexcept { return footer_state_; }
  const std::string& focused_id() const noexcept { return focused_id_; }
  std::string current_status_text() const;

  // External changes outside the settings window (tray, hotkey, clock menu,
  // dragging) keep the edit clone and the live copy coherent. The window sync
  // takes only the window fields that actually changed; the position sync
  // takes only the dragged x/y and target device/names so an unapplied
  // Displays preview is not wiped.
  void sync_window_from_live(const core::settings::AppSettings& live,
                             unsigned window_fields = core::settings::kAllWindowFields);
  void sync_position_from_live(const core::settings::AppSettings& live);
  void set_color_value(const std::string& control_id, std::string hex);

  // Settings search: the navigation search box, its live result list and the
  // brief highlight ring drawn around the control a result jumped to.
  const std::string& search_query() const noexcept { return search_query_; }
  bool search_results_visible() const noexcept;
  const std::string& search_highlight_id() const noexcept { return search_highlight_id_; }
  bool clear_search_highlight();

  // Appearance widget preview card (Phase 10): collapsed state and the last
  // real widget frame returned by the renderer.
  bool appearance_preview_expanded() const noexcept { return appearance_preview_expanded_; }
  const std::shared_ptr<const SceneImage>& widget_preview_image() const noexcept {
    return widget_preview_;
  }

  // Builds the drawing scene and hit regions for a client size in pixels.
  void build(int client_width, int client_height);
  const Scene& scene() const noexcept { return scene_; }
  const std::vector<AccessibleItem>& accessible_items() const noexcept { return accessibles_; }
  int scroll_y() const noexcept { return scroll_y_; }
  int max_scroll() const noexcept { return max_scroll_; }

  // Input entry points; each returns true when the scene changed and needs a
  // repaint.
  bool mouse_move(int x, int y);
  bool mouse_leave();
  bool mouse_down(int x, int y);
  bool mouse_up(int x, int y);
  bool mouse_wheel(int notches, int x, int y);
  bool key_down(UiKey key, bool ctrl, bool shift, bool alt);
  bool char_input(std::string_view utf8);
  bool request_close();
  bool cancel_pointer_capture();

  // Shortcut recorder keys: called for every key event on a page with hotkey
  // boxes; returns true when a box consumed the key.
  bool hotkey_key_down(int virtual_key, int modifiers, bool modifier_key,
                       bool any_modifier_held);
  bool hotkey_key_up(int virtual_key, int modifiers_held, bool win_down);

  // Called by the host after applying settings with the startup registration
  // result, so the Startup page can show the real registry state.
  void report_startup_registration(bool succeeded);
  bool position_edited() const noexcept { return position_edited_; }

 private:
  struct Hit {
    std::string id;
    Rect bounds;
    bool enabled = true;
    bool focusable = false;
    int layer = 0;
  };
  struct SliderInfo {
    Rect track;
    double minimum = 0.0;
    double maximum = 100.0;
    double value = 0.0;
    bool integral = true;
    bool enabled = true;
    std::function<void(double)> setter;
  };
  struct ComboInfo {
    std::vector<std::string> options;
    int selected_index = 0;
    int max_visible = 16;
    bool preview_fonts = false;
    std::function<void(int)> on_select;
  };
  struct CardContext {
    int x = 0;
    int top = 0;
    int width = 0;
    int inner_x = 0;
    int inner_width = 0;
    int y = 0;
    bool has_item = false;
    std::size_t scene_start = 0;
  };
  struct MessageDialogState {
    std::string title;
    std::string message;
    std::string primary_caption;
    std::string cancel_caption;
    bool warning = false;
    std::function<void()> on_primary;
    std::function<void()> on_cancel;
  };
  struct ColorDialogState {
    std::string control_id;
    std::uint32_t original_argb = 0xFFFFFFFFu;
    double hue = 0.0;
    double saturation = 0.0;
    double value = 1.0;
    int alpha = 255;
    std::string hex_input = "#FFFFFFFF";
    bool hex_valid = true;
    Rect sv_rect;
    Rect hue_rect;
    Rect alpha_track;
  };
  enum class ColorDrag {
    None,
    SaturationValue,
    Hue,
    Alpha,
  };
  struct SearchResult {
    const SettingSearchEntry* entry = nullptr;
    std::string label;
    std::string page_name;
    std::string accessible_name;
  };
  struct HistoryState {
    core::settings::AppSettings settings;
    core::settings::AnalogClockSettings analog;
  };
  enum class AppearanceTextSection {
    Clock = 0,
    Persian = 1,
    Gregorian = 2,
  };

  // Text and state helpers.
  std::string t(const char* key) const;
  std::string f(const char* key, const std::vector<std::string>& arguments) const;
  int p(int dip) const;
  int round_px(double value) const;
  int button_width_for(const std::string& caption, int minimum_dip);
  int combo_control_height();
  std::string snapshot(const core::settings::AppSettings& settings) const;
  void changed();
  void apply(bool close_after);
  void cancel();
  void mark_saved();
  void close_dialog();
  void set_footer_state(FooterState state);
  std::string footer_status_text() const;

  core::settings::AppearancePreset* selected_preset();
  const core::settings::AppearancePreset* selected_preset() const;
  static bool is_built_in_preset_name(std::string_view name);
  std::string preset_caption(const std::string& name) const;
  void reset_appearance_to_defaults();
  std::string suggest_preset_name() const;
  void open_preset_name_dialog(bool rename, const std::string& initial,
                               const std::string& old_name);
  std::string validate_preset_name(std::string_view name) const;
  void confirm_preset_name();
  void open_remove_preset_dialog();
  void confirm_remove_preset();
  void handle_language_selected(int index);
  void handle_theme_selected(int index);
  std::string weight_caption(int weight) const;
  std::vector<int> weight_choices(int selected) const;

  // Frame building.
  void build_pass(int client_width, int client_height);
  void build_nav(const Rect& nav_rect);
  void build_page(const Rect& host);
  void build_scrollbar(const Rect& host);
  void build_preview(const Rect& preview_rect);
  void record_history_if_needed();
  void clear_history();
  bool undo();
  bool redo();
  void apply_history_state(const HistoryState& state);
  bool monitor_placement_differs_from_live() const;
  void reset_current_page();
  bool page_has_resettable_fields(SettingsPage page) const;
  void add_icon_button(const std::string& id, const Rect& rect, std::uint32_t glyph,
                       const std::string& accessible_name, bool enabled,
                       std::function<void()> action);
  void build_appearance_preview_card();
  void refresh_widget_preview();
  void build_displays_map_card(const std::vector<MonitorChoiceInfo>& monitors);
  int map_used_monitor_index() const;
  int map_monitor_index_at(int virtual_x, int virtual_y) const;
  Size clock_marker_size() const;
  bool update_map_drag(int x, int y);
  void draw_preview_card(const Rect& card, const Rect* clip = nullptr);
  void draw_preview_analog_face(const Rect& bounds, const core::DateTime& now,
                                const Rect* clip = nullptr);
  void build_dropdown();
  void build_search_results();
  void refresh_search_results();
  void ensure_search_results();
  void focus_search_box();
  bool search_key(UiKey key, bool ctrl, bool shift, bool alt);
  bool search_char_input(std::string_view utf8);
  void activate_search_result(int index);
  void prepare_search_target(const std::string& control_id);
  void apply_pending_search_jump();
  void draw_search_highlight();
  std::string resolve_search_target(const std::string& control_id) const;
  void build_dialog(int client_width, int client_height);
  void close_combo();
  void open_combo(const std::string& id);
  void ensure_fonts_loaded();
  void handle_combo_selected(int index);
  void normalize_focus();

  // Page builders.
  void build_general_page();
  void build_appearance_page();
  void build_datetime_page();
  void build_displays_page();
  void build_behaviour_page();
  void build_shortcuts_page();
  void build_startup_page();
  void build_backup_page();
  void build_language_page();
  void build_about_page();
  void add_page_header(const char* title_key, const char* description_key);
  void add_page_header_text(const std::string& title, const std::string& description);
  void add_paragraph(CardContext& card, const std::string& text, bool warning = false);
  void add_section_title(CardContext& card, const std::string& title);

  // Card and row layout helpers.
  CardContext begin_card();
  void end_card(CardContext& card);
  int place_item(CardContext& card, int item_height);

  // Control primitives.
  void add_hit(const std::string& id, const Rect& bounds, bool enabled, bool focusable,
               int layer);
  void add_action(const std::string& id, std::function<void()> action);
  void add_accessible(const std::string& id, const std::string& name, AccessibleRole role,
                      const Rect& bounds, bool enabled, bool focusable);
  void draw_focus_ring(const std::string& id, const Rect& outer, std::uint32_t color,
                       float radius);
  void add_button(const std::string& id, const Rect& rect, const std::string& caption,
                  bool primary, bool enabled, std::function<void()> action, int layer = 0);
  void add_action_row(CardContext& card, const std::string& id, const std::string& caption,
                      bool enabled, std::function<void()> action);
  void add_toggle_block(CardContext& card, const std::string& id, const std::string& caption,
                        const std::string& hint, bool value, bool enabled,
                        std::function<void(bool)> on_change);
  void add_check_block(CardContext& card, const std::string& id, const std::string& caption,
                       bool value, bool enabled, std::function<void(bool)> on_change);
  void add_row_slider(CardContext& card, const std::string& id, const std::string& label,
                      const std::string& hint, double minimum, double maximum, double value,
                      const std::string& suffix, bool enabled,
                      std::function<void(double)> setter);
  void add_row_combo(CardContext& card, const std::string& id, const std::string& label,
                     const std::string& hint, const std::vector<std::string>& options,
                     int selected_index, int max_visible, bool enabled,
                     std::function<void(int)> on_select, bool preview_fonts = false);
  void add_row_font(CardContext& card, const std::string& id, const std::string& label,
                    const std::string& current, bool enabled,
                    std::function<void(const std::string&)> setter);
  void add_row_weight(CardContext& card, const std::string& id, const std::string& label,
                      int current, bool enabled, std::function<void(int)> setter);
  void add_row_color(CardContext& card, const std::string& id, const std::string& label,
                     const std::string& hex, bool enabled);
  void add_row_radio_group(CardContext& card, const std::string& group_id,
                           const std::string& label, const std::string& hint,
                           const std::vector<std::string>& captions,
                           const std::vector<std::string>& option_suffixes, int selected,
                           bool enabled, std::function<void(int)> on_select);
  void add_row_toggle_control(const std::string& id, const Rect& rect, const std::string& caption,
                              bool on, bool enabled, std::function<void(bool)> on_change);
  void add_control_checkbox(const std::string& id, const Rect& rect, const std::string& caption,
                            bool checked, bool enabled, std::function<void(bool)> on_change);
  void add_radio_option(const std::string& group_id, const std::string& group_option_id,
                        const Rect& rect, const std::string& caption, bool selected, bool enabled,
                        std::function<void()> select);
  int segmented_control_height();
  int segmented_preferred_width(const std::vector<std::string>& captions);
  void add_segmented_control(const std::string& group_id, const Rect& rect,
                             const std::vector<std::string>& captions,
                             const std::vector<std::string>& option_suffixes, int selected,
                             bool enabled, std::function<void(int)> on_select);
  void add_row_segmented(CardContext& card, const std::string& group_id,
                         const std::string& label, const std::string& hint,
                         const std::vector<std::string>& captions,
                         const std::vector<std::string>& option_suffixes, int selected,
                         bool enabled, std::function<void(int)> on_select);
  void add_disclosure_row(const std::string& id, const std::string& caption, bool expanded,
                          std::function<void()> toggle);
  void add_slider_control(const std::string& id, const Rect& rect,
                          const std::string& accessible_name, double minimum, double maximum,
                          double value, const std::string& suffix, bool enabled,
                          std::function<void(double)> setter);
  void add_combo_control(const std::string& id, const Rect& rect,
                         const std::string& accessible_name,
                         const std::vector<std::string>& options, int selected_index,
                         int max_visible, bool enabled, std::function<void(int)> on_select,
                         bool preview_fonts = false);
  void add_swatch_control(const std::string& id, const Rect& rect,
                          const std::string& accessible_name, const std::string& hex,
                          bool enabled);
  void draw_row_label(const std::string& label, const std::string& hint, int x, int y,
                      int width, bool enabled, int& out_label_height, int& out_hint_height);
  bool add_row_custom(CardContext& card, const std::string& label, const std::string& hint,
                      int requested_control_width, int control_height, bool enabled,
                      Rect& out_control_rect);
  void draw_text_field(const std::string& id, const Rect& rect, const std::string& text,
                       bool enabled, const std::string& accessible_name, int layer);
  void add_hotkey_box(const Rect& rect, const std::string& id, const std::string& display,
                      bool pending, const std::string& accessible_name);
  std::string hotkey_warning(const core::settings::HotkeySettings* hotkey);
  core::settings::HotkeySettings* hotkey_for_control(const std::string& id);
  void update_behaviour_selection(int index);
  int behaviour_index_at_y(int y) const;
  bool behaviour_can_add() const;
  void add_behaviour_process();
  void remove_selected_behaviour_process();
  void copy_live_position_to_edit();
  void open_restore_defaults_dialog();
  void restore_all_defaults();
  void export_settings();
  void import_settings();
  std::string joined_notes(const std::vector<std::string>& notes) const;
  void show_message(std::string title, std::string message,
                    std::string primary_caption, bool warning = false,
                    std::function<void()> on_primary = {}, std::string cancel_caption = {});

  // Dialog helpers.
  void build_unsaved_dialog(int client_width, int client_height);
  void build_preset_name_dialog(int client_width, int client_height);
  void build_remove_preset_dialog(int client_width, int client_height);
  void build_message_dialog(int client_width, int client_height);
  void build_color_dialog(int client_width, int client_height);
  void open_message_dialog(MessageDialogState state);
  void open_color_dialog(const std::string& control_id, const std::string& hex);
  void apply_color_dialog();
  void add_recent_color(const std::string& hex);
  void apply_recent_color(const std::string& hex);
  void validate_color_hex_input();
  void sync_color_hex_from_state();
  std::uint32_t color_dialog_current_argb() const;
  void set_color_dialog_from_argb(std::uint32_t argb);
  void update_color_drag(int x, int y);
  bool color_dialog_key(UiKey key, bool shift);

  // Interaction helpers.
  const Hit* hit_at(int x, int y, int layer) const;
  const Hit* top_hit_at(int x, int y) const;
  void activate(const std::string& id);
  bool activate_action(const std::string& id);
  void move_focus(int direction);
  void ensure_focus_visible(const std::string& id);
  bool slider_key(const std::string& id, UiKey key, bool ctrl, bool shift, bool alt);
  bool combo_key(const std::string& id, UiKey key, bool ctrl, bool shift, bool alt);
  bool radio_key(const std::string& id, UiKey key);
  bool dropdown_key(UiKey key, bool ctrl, bool shift, bool alt);
  bool dialog_key(UiKey key, bool ctrl, bool shift, bool alt);
  bool dialog_char_input(std::string_view utf8);
  void update_slider_from_x(const std::string& id, int x);
  void update_scroll_from_y(int y);
  bool scroll_page_to(int value);
  bool page_contains_point(int x, int y) const;

  core::settings::AppSettings live_;
  core::settings::AppSettings edit_;
  std::string saved_snapshot_;
  core::settings::AnalogClockSettings live_analog_;
  core::settings::AnalogClockSettings edit_analog_;
  core::settings::AnalogClockSettings saved_analog_;
  core::localization::Language language_;
  int dpi_ = 96;
  bool high_contrast_ = false;
  core::settings::SettingsTheme theme_ = core::settings::SettingsTheme::Dark;
  bool light_theme_ = false;
  TextMeasurer& measurer_;
  SettingsUiCallbacks callbacks_;

  SettingsPage page_ = SettingsPage::General;
  SettingsPage window_page_ = SettingsPage::Displays;
  SettingsPage system_page_ = SettingsPage::Startup;
  AppearanceTextSection appearance_text_section_ = AppearanceTextSection::Clock;
  bool appearance_advanced_expanded_ = false;
  bool appearance_preview_expanded_ = true;
  std::shared_ptr<const SceneImage> widget_preview_;
  FooterState footer_state_ = FooterState::Intro;
  std::string saved_at_;
  std::string status_override_;
  bool close_approved_ = false;

  SettingsDialog dialog_ = SettingsDialog::None;
  bool preset_dialog_rename_ = false;
  std::string preset_rename_old_;
  std::string preset_name_input_;
  std::string remove_preset_name_;
  std::string focus_before_dialog_;
  MessageDialogState message_dialog_;
  ColorDialogState color_dialog_;
  ColorDrag color_drag_ = ColorDrag::None;
  std::vector<std::string> recent_colors_;
  bool position_edited_ = false;
  bool startup_registration_failed_ = false;
  std::string behaviour_entry_;
  int behaviour_selected_ = -1;
  int behaviour_list_scroll_ = 0;
  Rect behaviour_list_rect_;
  int behaviour_list_item_height_ = 0;
  Rect map_panel_rect_;
  double map_scale_ = 0.0;
  double map_origin_x_ = 0.0;
  double map_origin_y_ = 0.0;
  int map_union_left_ = 0;
  int map_union_top_ = 0;
  int map_union_right_ = 0;
  int map_union_bottom_ = 0;
  int map_clock_width_ = 320;
  int map_clock_height_ = 200;
  int map_marker_screen_x_ = 0;
  int map_marker_screen_y_ = 0;
  bool active_map_marker_ = false;
  int map_drag_offset_x_ = 0;
  int map_drag_offset_y_ = 0;
  std::vector<MonitorChoiceInfo> map_monitors_;

  std::vector<HistoryState> undo_history_;
  std::vector<HistoryState> redo_history_;
  HistoryState last_recorded_;
  std::string last_recorded_key_;
  bool gesture_history_recorded_ = false;
  bool applying_history_ = false;
  std::string hotkey_modifier_pending_id_;
  std::unordered_map<int, bool> hotkey_probe_cache_;

  ThemePalette palette_;
  Scene scene_;
  std::vector<Hit> hits_;
  std::vector<std::string> focusables_;
  std::vector<AccessibleItem> accessibles_;
  std::unordered_map<std::string, Rect> bounds_;
  std::unordered_map<std::string, std::function<void()>> actions_;
  std::unordered_map<std::string, std::shared_ptr<SliderInfo>> sliders_;
  std::unordered_map<std::string, ComboInfo> combos_;
  std::unordered_map<std::string, std::vector<std::string>> radio_groups_;
  std::unordered_map<std::string, std::string> radio_group_of_;
  std::unordered_map<std::string, std::string> row_labels_;
  std::unordered_map<std::string, std::string> control_texts_;

  std::string search_query_;
  std::string search_highlight_id_;
  int search_highlight_ = 0;
  int search_scroll_ = 0;
  bool search_results_dirty_ = true;
  std::vector<SearchResult> search_results_;
  Rect search_box_rect_;
  Rect search_panel_rect_;
  std::string pending_search_jump_id_;

  int client_width_ = 0;
  int client_height_ = 0;
  Rect page_host_;
  bool has_page_host_ = false;
  const Rect* active_clip_ = nullptr;
  int focus_layer_ = 0;
  int page_cursor_y_ = 0;
  int page_width_ = 0;
  int page_left_ = 0;
  int content_x_ = 0;
  int content_width_ = 0;
  int scroll_y_ = 0;
  int max_scroll_ = 0;

  std::string focused_id_ = "nav.clock";
  std::string hover_id_;
  std::string pressed_id_;
  std::string active_slider_id_;
  bool active_scrollbar_ = false;
  Rect scrollbar_track_;
  Rect scrollbar_thumb_;

  std::string open_combo_id_;
  bool open_combo_needs_init_ = false;
  bool combo_matched_ = false;
  ComboInfo open_combo_info_;
  Rect open_combo_rect_;
  int combo_highlight_ = 0;
  int combo_scroll_ = 0;

  bool fonts_loaded_ = false;
  std::vector<std::string> font_families_;
  HighContrastColors high_contrast_colors_;
};

}  // namespace desktop_clock::ui
