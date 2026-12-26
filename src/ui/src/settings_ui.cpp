#include "desktop_clock/ui/settings_ui.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <ctime>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "desktop_clock/core/formatting/clock_text_formatter.hpp"
#include "desktop_clock/core/formatting/enum_display.hpp"
#include "desktop_clock/core/input/hotkey_text.hpp"
#include "desktop_clock/core/localization/strings.hpp"
#include "desktop_clock/core/settings/appearance_preset.hpp"
#include "desktop_clock/core/settings/color_util.hpp"
#include "desktop_clock/core/settings/default_settings.hpp"
#include "desktop_clock/core/settings/settings_serializer.hpp"
#include "desktop_clock/core/settings/settings_store.hpp"
#include "desktop_clock/core/settings/settings_validator.hpp"
#include "desktop_clock/ui/metrics.hpp"
#include "desktop_clock/ui/settings_search.hpp"
#include "desktop_clock/ui/utf8.hpp"

namespace desktop_clock::ui {
namespace {

namespace cs = core::settings;
namespace formatting = core::formatting;
using core::formatting::describe;
using core::localization::Language;
using core::localization::format_string;
using core::localization::get_string;

constexpr int kBaseLayer = 0;
constexpr int kDropdownLayer = 1;
constexpr int kDialogLayer = 2;
constexpr std::size_t kMaxHistoryEntries = 30;

// Card geometry: the padding, gap and radius are design pixels used as-is
// (not DPI-scaled), so the layout stays identical at every scale.
constexpr int kCardPaddingLeft = 16;
constexpr int kCardPaddingTop = 14;
constexpr int kCardPaddingRight = 16;
constexpr int kCardPaddingBottom = 12;
constexpr int kCardGap = 6;
constexpr int kCardRadius = 12;

struct TabDef {
  const char* id;
  const char* title_key;
  SettingsPage default_page;
  int first_subtab;
  int sub_count;
};

struct SubTabDef {
  SettingsPage page;
  const char* id;
  const char* title_key;
};

constexpr TabDef kTabDefs[kSettingsTabCount] = {
    {"clock", "nav.clock", SettingsPage::General, 0, 0},
    {"appearance", "nav.appearance", SettingsPage::Appearance, 0, 0},
    {"date", "nav.date", SettingsPage::DateTime, 0, 0},
    {"window", "nav.window", SettingsPage::Displays, 0, 2},
    {"system", "nav.system", SettingsPage::Startup, 2, 5},
};

constexpr SubTabDef kSubTabDefs[] = {
    {SettingsPage::Displays, "displays", "window.tab.displays"},
    {SettingsPage::Behaviour, "behaviour", "window.tab.behaviour"},
    {SettingsPage::Startup, "startup", "system.tab.startup"},
    {SettingsPage::Shortcuts, "shortcuts", "system.tab.shortcuts"},
    {SettingsPage::Backup, "backup", "system.tab.backup"},
    {SettingsPage::Language, "language", "system.tab.language"},
    {SettingsPage::About, "about", "system.tab.about"},
};

int tab_index_for_page(SettingsPage page) {
  switch (page) {
    case SettingsPage::General:
      return 0;
    case SettingsPage::Appearance:
      return 1;
    case SettingsPage::DateTime:
      return 2;
    case SettingsPage::Displays:
    case SettingsPage::Behaviour:
      return 3;
    case SettingsPage::Startup:
    case SettingsPage::Shortcuts:
    case SettingsPage::Backup:
    case SettingsPage::Language:
    case SettingsPage::About:
      return 4;
    default:
      return 0;
  }
}

std::string top_nav_id(SettingsPage page) {
  return std::string("nav.") + kTabDefs[tab_index_for_page(page)].id;
}

TextAlign to_text_align(core::settings::TextAlignment alignment) {
  switch (alignment) {
    case core::settings::TextAlignment::Left:
      return TextAlign::Left;
    case core::settings::TextAlignment::Right:
      return TextAlign::Right;
    default:
      return TextAlign::Center;
  }
}

char ascii_lower_char(char c) {
  return (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c;
}

std::string ascii_upper(std::string_view text) {
  std::string out(text);
  for (char& c : out) {
    if (c >= 'a' && c <= 'z') {
      c = static_cast<char>(c - 'a' + 'A');
    }
  }
  return out;
}

std::string trim_ascii(std::string_view text) {
  std::size_t begin = 0;
  std::size_t end = text.size();
  while (begin < end && (text[begin] == ' ' || text[begin] == '\t' || text[begin] == '\r' ||
                         text[begin] == '\n')) {
    ++begin;
  }
  while (end > begin && (text[end - 1] == ' ' || text[end - 1] == '\t' ||
                         text[end - 1] == '\r' || text[end - 1] == '\n')) {
    --end;
  }
  return std::string(text.substr(begin, end - begin));
}

bool equals_ignore_ascii_case(std::string_view left, std::string_view right) {
  if (left.size() != right.size()) {
    return false;
  }
  for (std::size_t i = 0; i < left.size(); ++i) {
    if (ascii_lower_char(left[i]) != ascii_lower_char(right[i])) {
      return false;
    }
  }
  return true;
}

bool parse_index_suffix(std::string_view text, int& value) {
  if (text.empty()) {
    return false;
  }
  int result = 0;
  for (const char c : text) {
    if (c < '0' || c > '9') {
      return false;
    }
    result = result * 10 + (c - '0');
    if (result > 1000000) {
      return false;
    }
  }
  value = result;
  return true;
}

core::DateTime current_local_datetime() {
  const std::time_t now = std::time(nullptr);
  std::tm parts{};
#ifdef _WIN32
  localtime_s(&parts, &now);
#else
  localtime_r(&now, &parts);
#endif
  try {
    return core::DateTime(parts.tm_year + 1900, parts.tm_mon + 1, parts.tm_mday, parts.tm_hour,
                          parts.tm_min, parts.tm_sec, 0);
  } catch (...) {
    return core::DateTime(2026, 1, 1, 0, 0, 0);
  }
}

}  // namespace

SettingsUi::SettingsUi(const core::settings::AppSettings& live,
                       core::localization::Language language, int dpi, bool high_contrast,
                       TextMeasurer& measurer, SettingsUiCallbacks callbacks,
                       const core::settings::AnalogClockSettings& analog_live)
    : live_(live),
      edit_(live),
      live_analog_(analog_live),
      edit_analog_(analog_live),
      saved_analog_(analog_live),
      language_(language),
      dpi_(std::clamp(dpi, 48, 480)),
      high_contrast_(high_contrast),
      measurer_(measurer),
      callbacks_(std::move(callbacks)) {
  saved_snapshot_ = snapshot(edit_);
  theme_ = callbacks_.theme;
  palette_ = dark_palette();
  if (!callbacks_.time_provider) {
    callbacks_.time_provider = [] { return std::string("00:00:00"); };
  }
  if (!callbacks_.now_provider) {
    callbacks_.now_provider = [] { return current_local_datetime(); };
  }
  recent_colors_.clear();
  for (const std::string& text : callbacks_.recent_colors) {
    if (recent_colors_.size() >= 8) {
      break;
    }
    const auto parsed = cs::try_parse_color(text);
    if (!parsed.has_value()) {
      continue;
    }
    const std::string hex = cs::color_to_hex(*parsed);
    if (std::find(recent_colors_.begin(), recent_colors_.end(), hex) == recent_colors_.end()) {
      recent_colors_.push_back(hex);
    }
  }
  refresh_widget_preview();
  clear_history();
}

std::string SettingsUi::t(const char* key) const {
  return std::string(get_string(language_, key));
}

std::string SettingsUi::f(const char* key, const std::vector<std::string>& arguments) const {
  return format_string(language_, key, arguments);
}

int SettingsUi::p(int dip) const {
  return metrics::px(dip, dpi_);
}

int SettingsUi::round_px(double value) const {
  return static_cast<int>(std::nearbyint(value));
}

int SettingsUi::button_width_for(const std::string& caption, int minimum_dip) {
  const int measured_at_96 = measurer_.measure(caption, body_font(), 96, 0, false).width;
  return metrics::button_width(dpi_, measured_at_96, minimum_dip);
}

int SettingsUi::combo_control_height() {
  const int line_height = measurer_.measure("Ag", body_font(), dpi_, 0, false).height;
  return std::max(p(30), line_height + p(9));
}

std::string SettingsUi::snapshot(const core::settings::AppSettings& settings) const {
  cs::AppSettings copy = settings;
  copy.last_saved_utc.reset();
  return cs::serialize_settings(copy);
}

bool SettingsUi::has_unsaved_changes() const {
  return snapshot(edit_) != saved_snapshot_ || !(edit_analog_ == saved_analog_);
}

bool SettingsUi::focus_control(const std::string& id) {
  for (const AccessibleItem& item : accessibles_) {
    if (item.id == id && item.focusable && item.enabled) {
      if (focused_id_ == id) {
        return true;
      }
      focused_id_ = id;
      hover_id_.clear();
      ensure_focus_visible(id);
      return true;
    }
  }
  return false;
}

bool SettingsUi::invoke_control(const std::string& id) {
  const AccessibleItem* item = nullptr;
  for (const AccessibleItem& entry : accessibles_) {
    if (entry.id == id) {
      item = &entry;
      break;
    }
  }
  if (item == nullptr || !item->enabled || !item->invokable) {
    return false;
  }
  const auto action = actions_.find(id);
  if (action == actions_.end()) {
    return false;
  }
  action->second();
  return true;
}

bool SettingsUi::toggle_control(const std::string& id) {
  const AccessibleItem* item = nullptr;
  for (const AccessibleItem& entry : accessibles_) {
    if (entry.id == id) {
      item = &entry;
      break;
    }
  }
  if (item == nullptr || item->role != AccessibleRole::CheckBox || !item->enabled ||
      !item->togglable) {
    return false;
  }
  const auto action = actions_.find(id);
  if (action == actions_.end()) {
    return false;
  }
  action->second();
  return true;
}

bool SettingsUi::set_control_range_value(const std::string& id, double value) {
  const auto it = sliders_.find(id);
  if (it == sliders_.end() || !it->second->enabled || !std::isfinite(value)) {
    return false;
  }
  SliderInfo& info = *it->second;
  double next = value;
  if (info.integral) {
    next = std::nearbyint(next);
  }
  next = std::clamp(next, info.minimum, info.maximum);
  if (next == info.value) {
    return true;
  }
  info.value = next;
  if (info.setter) {
    info.setter(next);
  }
  changed();
  return true;
}

std::string SettingsUi::hit_id_at(int x, int y) const {
  const Hit* hit = top_hit_at(x, y);
  return hit != nullptr ? hit->id : std::string();
}

std::string SettingsUi::current_status_text() const {
  return status_override_.empty() ? footer_status_text() : status_override_;
}

std::string SettingsUi::footer_status_text() const {
  switch (footer_state_) {
    case FooterState::Previewing:
      return t("footer.previewing");
    case FooterState::Saved:
      return f("footer.saved", {saved_at_});
    case FooterState::SaveFailed:
      return t("footer.saveFailed");
    case FooterState::Intro:
    default:
      return t("footer.status");
  }
}

void SettingsUi::set_footer_state(FooterState state) {
  footer_state_ = state;
  status_override_.clear();
}

void SettingsUi::mark_saved() {
  saved_at_ = callbacks_.time_provider ? callbacks_.time_provider() : std::string("00:00:00");
  set_footer_state(FooterState::Saved);
}

void SettingsUi::copy_live_position_to_edit() {
  if (position_edited_) {
    return;
  }
  edit_.monitor.x = live_.monitor.x;
  edit_.monitor.y = live_.monitor.y;
  edit_.monitor.target = live_.monitor.target;
  edit_.monitor.target_device_name = live_.monitor.target_device_name;
  edit_.monitor.target_friendly_name = live_.monitor.target_friendly_name;
}

void SettingsUi::changed() {
  copy_live_position_to_edit();
  record_history_if_needed();
  set_footer_state(FooterState::Previewing);
  if (callbacks_.preview_changed) {
    callbacks_.preview_changed(edit_);
  }
  if (callbacks_.native_preview_changed) {
    callbacks_.native_preview_changed(edit_, edit_analog_);
  }
  refresh_widget_preview();
}

void SettingsUi::record_history_if_needed() {
  if (applying_history_) {
    return;
  }
  const std::string key = snapshot(edit_);
  if (key == last_recorded_key_ && edit_analog_ == last_recorded_.analog) {
    return;
  }
  const bool coalescing = !active_slider_id_.empty() || active_map_marker_;
  if (!coalescing || !gesture_history_recorded_) {
    undo_history_.push_back(last_recorded_);
    if (undo_history_.size() > kMaxHistoryEntries) {
      undo_history_.erase(undo_history_.begin());
    }
    redo_history_.clear();
    if (coalescing) {
      gesture_history_recorded_ = true;
    }
  }
  last_recorded_ = HistoryState{edit_, edit_analog_};
  last_recorded_key_ = key;
}

void SettingsUi::clear_history() {
  undo_history_.clear();
  redo_history_.clear();
  gesture_history_recorded_ = false;
  applying_history_ = false;
  last_recorded_ = HistoryState{edit_, edit_analog_};
  last_recorded_key_ = snapshot(edit_);
}

bool SettingsUi::monitor_placement_differs_from_live() const {
  const cs::MonitorSettings& edit = edit_.monitor;
  const cs::MonitorSettings& live = live_.monitor;
  return edit.target != live.target || edit.target_device_name != live.target_device_name ||
         edit.target_friendly_name != live.target_friendly_name || edit.x != live.x ||
         edit.y != live.y;
}

void SettingsUi::apply_history_state(const HistoryState& state) {
  applying_history_ = true;
  edit_ = state.settings;
  edit_analog_ = state.analog;
  position_edited_ = monitor_placement_differs_from_live();
  changed();
  if (!has_unsaved_changes()) {
    set_footer_state(FooterState::Intro);
  }
  applying_history_ = false;
  last_recorded_ = HistoryState{edit_, edit_analog_};
  last_recorded_key_ = snapshot(edit_);
  gesture_history_recorded_ = false;
}

bool SettingsUi::undo() {
  if (undo_history_.empty()) {
    return false;
  }
  HistoryState previous = std::move(undo_history_.back());
  undo_history_.pop_back();
  redo_history_.push_back(HistoryState{edit_, edit_analog_});
  if (redo_history_.size() > kMaxHistoryEntries) {
    redo_history_.erase(redo_history_.begin());
  }
  apply_history_state(previous);
  return true;
}

bool SettingsUi::redo() {
  if (redo_history_.empty()) {
    return false;
  }
  HistoryState next = std::move(redo_history_.back());
  redo_history_.pop_back();
  undo_history_.push_back(HistoryState{edit_, edit_analog_});
  if (undo_history_.size() > kMaxHistoryEntries) {
    undo_history_.erase(undo_history_.begin());
  }
  apply_history_state(next);
  return true;
}

void SettingsUi::refresh_widget_preview() {
  if (!callbacks_.widget_preview_renderer) {
    widget_preview_.reset();
    return;
  }
  std::shared_ptr<const SceneImage> image =
      callbacks_.widget_preview_renderer(edit_, edit_analog_, dpi_);
  if (!image || image->width <= 0 || image->height <= 0 ||
      image->pixels.size() < static_cast<std::size_t>(image->width) *
                                 static_cast<std::size_t>(image->height) * 4u) {
    widget_preview_.reset();
    return;
  }
  widget_preview_ = std::move(image);
}

void SettingsUi::apply(bool close_after) {
  if (dialog_ != SettingsDialog::None) {
    return;
  }
  copy_live_position_to_edit();
  const bool position_edited = position_edited_;
  position_edited_ = false;
  cs::AppSettings applied = edit_;
  cs::AnalogClockSettings analog_applied = edit_analog_;
  bool ok = true;
  if (callbacks_.native_apply_requested) {
    ok = callbacks_.native_apply_requested(applied, analog_applied);
  } else if (callbacks_.apply_requested) {
    ok = callbacks_.apply_requested(applied);
  }
  if (position_edited && callbacks_.position_applied) {
    callbacks_.position_applied();
  }
  if (!ok) {
    set_footer_state(FooterState::SaveFailed);
    return;
  }
  live_ = edit_;
  live_analog_ = edit_analog_;
  saved_snapshot_ = snapshot(edit_);
  saved_analog_ = edit_analog_;
  clear_history();
  mark_saved();
  if (close_after) {
    close_approved_ = true;
    if (callbacks_.close_requested) {
      callbacks_.close_requested();
    }
  }
}

void SettingsUi::cancel() {
  edit_ = live_;
  edit_analog_ = live_analog_;
  position_edited_ = false;
  clear_history();
  close_approved_ = true;
  set_footer_state(FooterState::Intro);
  if (callbacks_.preview_changed) {
    callbacks_.preview_changed(live_);
  }
  if (callbacks_.native_preview_changed) {
    callbacks_.native_preview_changed(live_, live_analog_);
  }
  refresh_widget_preview();
  if (callbacks_.close_requested) {
    callbacks_.close_requested();
  }
}

void SettingsUi::close_dialog() {
  if (dialog_ == SettingsDialog::None) {
    return;
  }
  dialog_ = SettingsDialog::None;
  preset_dialog_rename_ = false;
  preset_rename_old_.clear();
  preset_name_input_.clear();
  remove_preset_name_.clear();
  message_dialog_ = MessageDialogState{};
  color_dialog_ = ColorDialogState{};
  color_drag_ = ColorDrag::None;
  focused_id_ = focus_before_dialog_;
  pressed_id_.clear();
  hover_id_.clear();
}

void SettingsUi::set_dpi(int dpi) {
  dpi_ = std::clamp(dpi, 48, 480);
  refresh_widget_preview();
}

void SettingsUi::set_high_contrast(bool enabled) {
  high_contrast_ = enabled;
}

void SettingsUi::set_high_contrast_colors(const HighContrastColors& colors) {
  high_contrast_colors_ = colors;
}

void SettingsUi::set_light_theme(bool light) {
  light_theme_ = light;
}

void SettingsUi::set_language(core::localization::Language language) {
  language_ = language;
  search_results_dirty_ = true;
}

bool SettingsUi::rtl() const noexcept {
  return language_ == Language::Persian;
}

void SettingsUi::show_page(SettingsPage page) {
  page_ = static_cast<SettingsPage>(std::clamp(static_cast<int>(page), 0, kSettingsPageCount - 1));
  const int tab_index = tab_index_for_page(page_);
  if (tab_index == 3) {
    window_page_ = page_;
  } else if (tab_index == 4) {
    system_page_ = page_;
  }
  scroll_y_ = 0;
  max_scroll_ = 0;
  close_combo();
  hover_id_.clear();
  pressed_id_.clear();
  behaviour_entry_.clear();
  behaviour_selected_ = -1;
  behaviour_list_scroll_ = 0;
  hotkey_modifier_pending_id_.clear();
  hotkey_probe_cache_.clear();
  focused_id_ = top_nav_id(page_);
  search_highlight_id_.clear();
  pending_search_jump_id_.clear();
  active_map_marker_ = false;
}

void SettingsUi::sync_window_from_live(const core::settings::AppSettings& live,
                                       unsigned window_fields) {
  const bool had_unsaved = has_unsaved_changes();
  auto copy_flags = [window_fields](cs::AppSettings& target, const cs::WindowSettings& source) {
    if ((window_fields & cs::kWindowFieldVisible) != 0) {
      target.window.visible = source.visible;
    }
    if ((window_fields & cs::kWindowFieldAlwaysOnTop) != 0) {
      target.window.always_on_top = source.always_on_top;
    }
    if ((window_fields & cs::kWindowFieldClickThrough) != 0) {
      target.window.click_through = source.click_through;
    }
    if ((window_fields & cs::kWindowFieldPositionLocked) != 0) {
      target.window.position_locked = source.position_locked;
    }
  };
  copy_flags(live_, live.window);
  copy_flags(edit_, live.window);
  for (HistoryState& state : undo_history_) {
    copy_flags(state.settings, live.window);
  }
  for (HistoryState& state : redo_history_) {
    copy_flags(state.settings, live.window);
  }
  copy_flags(last_recorded_.settings, live.window);
  last_recorded_key_ = snapshot(last_recorded_.settings);
  if (!had_unsaved) {
    saved_snapshot_ = snapshot(edit_);
  }
}

void SettingsUi::sync_position_from_live(const core::settings::AppSettings& live) {
  const bool had_unsaved = has_unsaved_changes();
  auto copy_drag = [](cs::MonitorSettings& target, const cs::MonitorSettings& source) {
    target.x = source.x;
    target.y = source.y;
    target.target_device_name = source.target_device_name;
    target.target_friendly_name = source.target_friendly_name;
  };
  copy_drag(live_.monitor, live.monitor);
  copy_drag(edit_.monitor, live.monitor);
  for (HistoryState& state : undo_history_) {
    copy_drag(state.settings.monitor, live.monitor);
  }
  for (HistoryState& state : redo_history_) {
    copy_drag(state.settings.monitor, live.monitor);
  }
  copy_drag(last_recorded_.settings.monitor, live.monitor);
  last_recorded_key_ = snapshot(last_recorded_.settings);
  position_edited_ = false;
  if (!had_unsaved) {
    saved_snapshot_ = snapshot(edit_);
  }
}

void SettingsUi::set_color_value(const std::string& control_id, std::string hex) {
  const auto parsed = cs::try_parse_color(hex);
  if (!parsed.has_value()) {
    return;
  }
  const std::string normalized = cs::color_to_hex(*parsed);
  if (control_id == "appearance.background.colour") {
    edit_.appearance.background_color = normalized;
  } else if (control_id == "appearance.clock.colour") {
    edit_.clock.color = normalized;
  } else if (control_id == "appearance.persian.colour") {
    edit_.dates.persian.color = normalized;
  } else if (control_id == "appearance.gregorian.colour") {
    edit_.dates.gregorian.color = normalized;
  } else if (control_id == "appearance.layout.border.colour") {
    edit_.appearance.border_color = normalized;
  } else {
    return;
  }
  changed();
}

core::settings::AppearancePreset* SettingsUi::selected_preset() {
  if (!edit_.active_preset.has_value() || edit_.active_preset->empty()) {
    return nullptr;
  }
  const std::string& name = *edit_.active_preset;
  for (cs::AppearancePreset& preset : edit_.presets) {
    if (equals_ignore_ascii_case(preset.name, name)) {
      return &preset;
    }
  }
  return nullptr;
}

const core::settings::AppearancePreset* SettingsUi::selected_preset() const {
  if (!edit_.active_preset.has_value() || edit_.active_preset->empty()) {
    return nullptr;
  }
  const std::string& name = *edit_.active_preset;
  for (const cs::AppearancePreset& preset : edit_.presets) {
    if (equals_ignore_ascii_case(preset.name, name)) {
      return &preset;
    }
  }
  return nullptr;
}

bool SettingsUi::is_built_in_preset_name(std::string_view name) {
  return equals_ignore_ascii_case(name, cs::kMinimalPresetName) ||
         equals_ignore_ascii_case(name, cs::kClassicPresetName) ||
         equals_ignore_ascii_case(name, cs::kCinemaPresetName);
}

std::string SettingsUi::preset_caption(const std::string& name) const {
  if (name == cs::kMinimalPresetName) {
    return t("preset.minimal");
  }
  if (name == cs::kClassicPresetName) {
    return t("preset.classic");
  }
  if (name == cs::kCinemaPresetName) {
    return t("preset.cinema");
  }
  return name;
}

void SettingsUi::reset_appearance_to_defaults() {
  const cs::AppSettings defaults = cs::create_default_settings();
  edit_.clock = defaults.clock;
  edit_.dates = defaults.dates;
  edit_.appearance = defaults.appearance;
  edit_.active_preset = defaults.active_preset;
  changed();
}

std::string SettingsUi::suggest_preset_name() const {
  for (int number = 1; number < 1000; ++number) {
    const std::string candidate = f("preset.customName", {std::to_string(number)});
    if (is_built_in_preset_name(candidate)) {
      continue;
    }
    bool exists = false;
    for (const cs::AppearancePreset& preset : edit_.presets) {
      if (equals_ignore_ascii_case(preset.name, candidate)) {
        exists = true;
        break;
      }
    }
    if (!exists) {
      return candidate;
    }
  }
  return f("preset.customName", {"1000"});
}

std::string SettingsUi::validate_preset_name(std::string_view name) const {
  const std::string candidate = trim_ascii(name);
  if (candidate.empty() || is_built_in_preset_name(candidate)) {
    return t("dialog.preset.name.invalid");
  }
  const std::string current = preset_dialog_rename_ ? preset_rename_old_ : std::string();
  for (const cs::AppearancePreset& preset : edit_.presets) {
    if (!equals_ignore_ascii_case(preset.name, current) &&
        equals_ignore_ascii_case(preset.name, candidate)) {
      return t("dialog.preset.name.invalid");
    }
  }
  return std::string();
}

void SettingsUi::open_preset_name_dialog(bool rename, const std::string& initial,
                                         const std::string& old_name) {
  focus_before_dialog_ = focused_id_;
  preset_dialog_rename_ = rename;
  preset_rename_old_ = old_name;
  preset_name_input_ = initial;
  dialog_ = SettingsDialog::PresetName;
  focused_id_ = "dialog.preset.input";
  pressed_id_.clear();
  hover_id_.clear();
  open_combo_id_.clear();
}

void SettingsUi::confirm_preset_name() {
  const std::string name = trim_ascii(preset_name_input_);
  if (!validate_preset_name(name).empty()) {
    return;
  }
  const bool rename = preset_dialog_rename_;
  const std::string old_name = preset_rename_old_;
  close_dialog();
  if (rename) {
    for (cs::AppearancePreset& preset : edit_.presets) {
      if (equals_ignore_ascii_case(preset.name, old_name)) {
        preset.name = name;
        break;
      }
    }
    if (edit_.active_preset.has_value() &&
        equals_ignore_ascii_case(*edit_.active_preset, old_name)) {
      edit_.active_preset = name;
    }
  } else {
    edit_.presets.push_back(cs::AppearancePreset::from_settings(name, edit_));
    edit_.active_preset = name;
  }
  changed();
}

void SettingsUi::open_remove_preset_dialog() {
  const cs::AppearancePreset* preset = selected_preset();
  if (preset == nullptr || preset->is_built_in) {
    return;
  }
  focus_before_dialog_ = focused_id_;
  remove_preset_name_ = preset->name;
  dialog_ = SettingsDialog::ConfirmRemovePreset;
  focused_id_ = "dialog.confirm.ok";
  pressed_id_.clear();
  hover_id_.clear();
  open_combo_id_.clear();
}

void SettingsUi::confirm_remove_preset() {
  const std::string name = remove_preset_name_;
  close_dialog();
  auto& presets = edit_.presets;
  presets.erase(std::remove_if(presets.begin(), presets.end(),
                               [&](const cs::AppearancePreset& preset) {
                                 return equals_ignore_ascii_case(preset.name, name);
                               }),
                presets.end());
  if (edit_.active_preset.has_value() &&
      equals_ignore_ascii_case(*edit_.active_preset, name)) {
    edit_.active_preset.reset();
  }
  changed();
}

void SettingsUi::handle_language_selected(int index) {
  const Language language = index == 1 ? Language::Persian : Language::English;
  if (language == language_) {
    return;
  }
  language_ = language;
  search_results_dirty_ = true;
  search_highlight_ = 0;
  search_scroll_ = 0;
  if (callbacks_.language_changed) {
    callbacks_.language_changed(language);
  }
}

void SettingsUi::handle_theme_selected(int index) {
  const core::settings::SettingsTheme theme =
      static_cast<core::settings::SettingsTheme>(std::clamp(index, 0, 2));
  if (theme == theme_) {
    return;
  }
  theme_ = theme;
  if (callbacks_.theme_changed) {
    callbacks_.theme_changed(theme);
  }
}

std::vector<int> SettingsUi::weight_choices(int selected) const {
  std::vector<int> choices = {100, 200, 300, 400, 500, 600, 700, 800, 900};
  if (std::find(choices.begin(), choices.end(), selected) == choices.end()) {
    choices.push_back(selected);
    std::sort(choices.begin(), choices.end());
  }
  return choices;
}

std::string SettingsUi::weight_caption(int weight) const {
  switch (weight) {
    case 100:
      return t("weight.thin");
    case 200:
      return t("weight.extraLight");
    case 300:
      return t("weight.light");
    case 400:
      return t("weight.regular");
    case 500:
      return t("weight.medium");
    case 600:
      return t("weight.semiBold");
    case 700:
      return t("weight.bold");
    case 800:
      return t("weight.extraBold");
    case 900:
      return t("weight.black");
    default:
      return f("weight.custom", {std::to_string(weight)});
  }
}

// ------------------------------------------------------------------ frame

void SettingsUi::build(int client_width, int client_height) {
  if (client_width <= 0 || client_height <= 0) {
    scene_.clear();
    hits_.clear();
    focusables_.clear();
    accessibles_.clear();
    has_page_host_ = false;
    return;
  }
  for (int pass = 0; pass < 2; ++pass) {
    const int before_scroll = scroll_y_;
    build_pass(client_width, client_height);
    if (scroll_y_ == before_scroll) {
      break;
    }
  }
  for (AccessibleItem& item : accessibles_) {
    if (item.role == AccessibleRole::Button) {
      item.invokable = actions_.find(item.id) != actions_.end();
    }
  }
}

void SettingsUi::build_pass(int client_width, int client_height) {
  client_width_ = client_width;
  client_height_ = client_height;
  scene_.clear();
  hits_.clear();
  focusables_.clear();
  accessibles_.clear();
  bounds_.clear();
  actions_.clear();
  sliders_.clear();
  combos_.clear();
  radio_groups_.clear();
  radio_group_of_.clear();
  row_labels_.clear();
  control_texts_.clear();
  active_clip_ = nullptr;
  has_page_host_ = false;
  focus_layer_ = kBaseLayer;
  combo_matched_ = false;
  scrollbar_track_ = Rect{};
  scrollbar_thumb_ = Rect{};
  behaviour_list_rect_ = Rect{};
  behaviour_list_item_height_ = 0;
  search_box_rect_ = Rect{};
  search_panel_rect_ = Rect{};
  palette_ = high_contrast_ ? high_contrast_palette(high_contrast_colors_)
                            : (light_theme_ ? light_palette() : dark_palette());

  const int nav_w = p(metrics::kNavWidth);
  const int preview_w_full = p(metrics::kPreviewWidth);
  const bool is_rtl = rtl();
  const int after_nav = std::max(0, client_width - nav_w);
  const int preview_w = std::min(preview_w_full, after_nav);
  const int main_w = std::max(0, after_nav - preview_w);
  Rect nav_rect;
  Rect preview_rect;
  Rect host_rect;
  if (is_rtl) {
    nav_rect = Rect{client_width - nav_w, 0, nav_w, client_height};
    preview_rect = Rect{0, 0, preview_w, client_height};
    host_rect = Rect{preview_w, 0, main_w, client_height};
  } else {
    nav_rect = Rect{0, 0, nav_w, client_height};
    preview_rect = Rect{client_width - preview_w, 0, preview_w, client_height};
    host_rect = Rect{nav_w, 0, main_w, client_height};
  }

  scene_.fill_rect(Rect{0, 0, client_width, client_height}, palette_.page, nullptr);
  scene_.fill_rect(nav_rect, palette_.card, nullptr);
  scene_.fill_rect(preview_rect, palette_.preview_page, nullptr);

  build_nav(nav_rect);
  build_page(host_rect);
  apply_pending_search_jump();
  draw_search_highlight();
  if (!open_combo_id_.empty() && !combo_matched_) {
    close_combo();
  }
  active_clip_ = nullptr;
  build_preview(preview_rect);
  build_search_results();
  if (dialog_ == SettingsDialog::None && !open_combo_id_.empty()) {
    build_dropdown();
  }

  if (dialog_ != SettingsDialog::None) {
    focusables_.clear();
    focus_layer_ = kDialogLayer;
    build_dialog(client_width, client_height);
  }

  if (scroll_y_ > max_scroll_) {
    scroll_y_ = max_scroll_;
  }
  if (scroll_y_ < 0) {
    scroll_y_ = 0;
  }
  normalize_focus();
}

void SettingsUi::normalize_focus() {
  if (focusables_.empty()) {
    return;
  }
  for (const Hit& hit : hits_) {
    if (hit.id == hover_id_ && (!hit.enabled || hit.layer < focus_layer_)) {
      hover_id_.clear();
      break;
    }
  }
  if (std::find(focusables_.begin(), focusables_.end(), focused_id_) == focusables_.end()) {
    if (dialog_ == SettingsDialog::None && focused_id_.empty()) {
      focused_id_ = focusables_.front();
    }
  }
}

void SettingsUi::build_nav(const Rect& nav_rect) {
  const int pad_left = p(metrics::kNavPaddingLeft);
  const int pad_top = p(metrics::kNavPaddingTop);
  const int pad_right = p(metrics::kNavPaddingRight);
  const int pad_bottom = p(metrics::kNavPaddingBottom);
  const int search_height = p(metrics::kNavSearchHeight);
  const int search_gap = p(metrics::kNavSearchGap);
  const int column_height =
      std::max(1, nav_rect.height - pad_top - pad_bottom - search_height - search_gap);
  const int button_height =
      metrics::nav_button_height_for(column_height, dpi_, kSettingsTabCount);
  const int button_width =
      std::min(p(metrics::kNavButtonWidth), std::max(p(80), nav_rect.width - pad_left - pad_right));
  const int gap = p(metrics::kNavGap);
  const int x = nav_rect.x + pad_left;
  const bool is_rtl = rtl();

  const Rect search_rect{x, nav_rect.y + pad_top, button_width, search_height};
  search_box_rect_ = search_rect;
  {
    const float radius = static_cast<float>(p(8));
    const bool focused = focused_id_ == "search.box";
    scene_.fill_rounded(search_rect, radius, palette_.field, nullptr);
    scene_.stroke_rounded(search_rect, radius,
                          focused ? palette_.accent : palette_.control_border,
                          static_cast<float>(std::max(1, p(1))), nullptr);
    const int icon_box = p(22);
    const Rect icon_rect =
        is_rtl ? Rect{search_rect.right() - icon_box - p(4), search_rect.y, icon_box,
                      search_rect.height}
               : Rect{search_rect.x + p(4), search_rect.y, icon_box, search_rect.height};
    scene_.text(icon_rect, utf8_codepoint(0xE721), glyph_font(), palette_.muted,
                TextAlign::Center, TextVAlign::Center, false, false, false, nullptr);
    const int text_width = std::max(0, search_rect.width - icon_box - p(14));
    const Rect text_rect =
        is_rtl ? Rect{search_rect.x + p(6), search_rect.y, text_width, search_rect.height}
               : Rect{search_rect.x + icon_box + p(8), search_rect.y, text_width,
                      search_rect.height};
    const bool has_query = !search_query_.empty();
    const bool text_rtl = has_query ? contains_rtl_text(search_query_) : is_rtl;
    const std::string shown = has_query ? search_query_ : t("search.placeholder");
    scene_.text(text_rect, shown, has_query ? body_font() : small_font(),
                has_query ? palette_.text : palette_.muted,
                text_rtl ? TextAlign::Right : TextAlign::Left, TextVAlign::Center, text_rtl,
                false, true, nullptr);
    if (focused) {
      const int text_w =
          has_query ? measurer_.measure(search_query_, body_font(), dpi_, 0, false).width : 0;
      const int caret_x =
          text_rtl
              ? std::clamp(text_rect.right() - text_w - p(1), text_rect.x + p(2),
                           text_rect.right() - p(2))
              : std::clamp(text_rect.x + text_w + p(1), text_rect.x + p(2),
                           text_rect.right() - p(2));
      const int caret_h = p(16);
      scene_.fill_rect(Rect{caret_x, search_rect.y + (search_rect.height - caret_h) / 2,
                            std::max(1, p(1)), caret_h},
                       palette_.text, nullptr);
      draw_focus_ring("search.box", metrics::button_focus_ring(search_rect, dpi_),
                      palette_.focus_ring,
                      std::max(1.0f, radius - static_cast<float>(p(metrics::kFocusRingInset))));
    }
    add_hit("search.box", search_rect, true, true, kBaseLayer);
    add_accessible("search.box", t("search.label"), AccessibleRole::Edit, search_rect, true, true);
    control_texts_["search.box"] = search_query_;
    row_labels_["search.box"] = t("search.label");
  }

  const int selected_tab = tab_index_for_page(page_);
  const float radius = static_cast<float>(p(8));
  int y = search_rect.bottom() + search_gap;

  for (int index = 0; index < kSettingsTabCount; ++index) {
    const TabDef& def = kTabDefs[index];
    const Rect rect{x, y, button_width, button_height};
    const std::string caption = t(def.title_key);
    const std::string id = std::string("nav.") + def.id;
    const bool selected = index == selected_tab;
    const bool hovered = hover_id_ == id;
    const bool pressed = pressed_id_ == id;

    std::uint32_t fill = palette_.card;
    if (selected) {
      fill = palette_.nav_selected;
    } else if (pressed) {
      fill = palette_.field_pressed;
    } else if (hovered) {
      fill = palette_.card_hover;
    }
    if (fill != palette_.card) {
      scene_.fill_rounded(rect, radius, fill, nullptr);
    }
    const int text_pad = p(14);
    const Rect caption_rect{rect.x + text_pad, rect.y, std::max(0, rect.width - text_pad * 2),
                            rect.height};
    scene_.text(caption_rect, caption, selected ? body_strong_font() : body_font(),
                selected || hovered || pressed ? palette_.text : palette_.muted,
                is_rtl ? TextAlign::Right : TextAlign::Left, TextVAlign::Center, is_rtl, false,
                true, nullptr);

    if (focused_id_ == id) {
      draw_focus_ring(id, metrics::button_focus_ring(rect, dpi_), palette_.focus_ring,
                      std::max(1.0f, radius - static_cast<float>(p(metrics::kFocusRingInset))));
    }
    add_hit(id, rect, true, true, kBaseLayer);
    add_action(id, [this, index] {
      SettingsPage target = kTabDefs[index].default_page;
      if (index == 3) {
        target = window_page_;
      } else if (index == 4) {
        target = system_page_;
      }
      show_page(target);
    });
    add_accessible(id, caption, AccessibleRole::Button, rect, true, true);
    control_texts_[id] = caption;
    row_labels_[id] = caption;
    y += button_height + gap;
  }
}

void SettingsUi::build_page(const Rect& host) {
  page_host_ = host;
  has_page_host_ = true;
  active_clip_ = nullptr;
  const bool is_rtl = rtl();
  page_width_ = metrics::content_width_for(dpi_, std::max(1, host.width));
  content_width_ = std::max(1, page_width_);
  content_x_ = host.x + (host.width - content_width_) / 2;
  page_left_ = content_x_;

  const int tab_index = tab_index_for_page(page_);
  const TabDef& tab = kTabDefs[tab_index];
  const int title_y = host.y + p(metrics::kMainPaddingTop);
  const std::string title = t(tab.title_key);
  const FontStyle heading = heading_font();
  const int title_h =
      std::max(1, measurer_.measure(title, heading, dpi_, content_width_, true).height);
  const int title_text_w =
      std::min(content_width_, std::max(1, measurer_.measure(title, heading, dpi_, 0, false).width));
  scene_.text(Rect{content_x_, title_y, content_width_, title_h}, title, heading, palette_.text,
              is_rtl ? TextAlign::Right : TextAlign::Left, TextVAlign::Top, is_rtl, true, false,
              nullptr);
  const std::string reset_caption = t("page.reset");
  const int reset_h = p(30);
  const int reset_gap = p(10);
  const int reset_available = std::max(p(60), content_width_ - title_text_w - reset_gap);
  const int reset_w = std::min(button_width_for(reset_caption, 84), reset_available);
  const int header_row_h = std::max(title_h, reset_h);
  const int reset_x = is_rtl ? content_x_ : content_x_ + content_width_ - reset_w;
  const int reset_y = title_y + (header_row_h - reset_h) / 2;
  add_button("page.reset", Rect{reset_x, reset_y, reset_w, reset_h}, reset_caption, false,
             page_has_resettable_fields(page_), [this] { reset_current_page(); });
  int header_bottom = title_y + header_row_h;

  if (tab.sub_count > 0) {
    std::vector<std::string> captions;
    std::vector<std::string> suffixes;
    captions.reserve(static_cast<std::size_t>(tab.sub_count));
    suffixes.reserve(static_cast<std::size_t>(tab.sub_count));
    int selected = 0;
    for (int j = 0; j < tab.sub_count; ++j) {
      const SubTabDef& sub = kSubTabDefs[tab.first_subtab + j];
      captions.push_back(t(sub.title_key));
      suffixes.push_back(sub.id);
      if (sub.page == page_) {
        selected = j;
      }
    }
    const int preferred = segmented_preferred_width(captions);
    const int bar_width = std::min(preferred, content_width_);
    const int bar_y = header_bottom + p(10);
    const int bar_x = is_rtl ? content_x_ + content_width_ - bar_width : content_x_;
    const Rect bar{bar_x, bar_y, bar_width, segmented_control_height()};
    const std::string group_id = std::string(tab.id) + ".tab";
    add_segmented_control(group_id, bar, captions, suffixes, selected, true,
                          [this, tab_index](int index) {
                            const TabDef& current = kTabDefs[tab_index];
                            if (index < 0 || index >= current.sub_count) {
                              return;
                            }
                            const SubTabDef& sub = kSubTabDefs[current.first_subtab + index];
                            show_page(sub.page);
                            focused_id_ = std::string(current.id) + ".tab." + sub.id;
                          });
    header_bottom = bar_y + bar.height;
  }

  const int content_top = header_bottom + p(14);
  page_host_ = Rect{host.x, content_top, host.width, std::max(0, host.bottom() - content_top)};
  page_cursor_y_ = page_host_.y - scroll_y_;
  active_clip_ = &page_host_;

  switch (page_) {
    case SettingsPage::General:
      build_general_page();
      break;
    case SettingsPage::Appearance:
      build_appearance_page();
      break;
    case SettingsPage::DateTime:
      build_datetime_page();
      break;
    case SettingsPage::Displays:
      build_displays_page();
      break;
    case SettingsPage::Behaviour:
      build_behaviour_page();
      break;
    case SettingsPage::Shortcuts:
      build_shortcuts_page();
      break;
    case SettingsPage::Startup:
      build_startup_page();
      break;
    case SettingsPage::Backup:
      build_backup_page();
      break;
    case SettingsPage::Language:
      build_language_page();
      break;
    case SettingsPage::About:
      build_about_page();
      break;
  }

  const int content_height_total = (page_cursor_y_ + scroll_y_) - page_host_.y;
  max_scroll_ =
      std::max(0, content_height_total + p(metrics::kMainPaddingBottom) - page_host_.height);
  if (max_scroll_ > 0) {
    build_scrollbar(page_host_);
  }
  active_clip_ = nullptr;
}

void SettingsUi::build_scrollbar(const Rect& host) {
  const int width = p(10);
  const int x = rtl() ? host.x + p(2) : host.right() - width - p(2);
  Rect track{x, host.y + p(4), width, std::max(1, host.height - p(8))};
  const int total = host.height + max_scroll_;
  const int thumb_height =
      std::max(p(24), static_cast<int>(std::llround(static_cast<double>(track.height) *
                                                    static_cast<double>(host.height) /
                                                    static_cast<double>(std::max(1, total)))));
  const int thumb_y =
      track.y + static_cast<int>(std::llround(static_cast<double>(track.height - thumb_height) *
                                              static_cast<double>(scroll_y_) /
                                              static_cast<double>(std::max(1, max_scroll_))));
  Rect thumb{x, thumb_y, width, std::min(track.height, thumb_height)};
  scrollbar_track_ = track;
  scrollbar_thumb_ = thumb;
  const float radius = static_cast<float>(width) / 2.0f;
  scene_.fill_rounded(track, radius, palette_.divider, nullptr);
  scene_.fill_rounded(thumb, radius, palette_.control_border, nullptr);
  add_hit("page.scrollbar", track, true, false, kBaseLayer);
}

void SettingsUi::build_preview(const Rect& preview_rect) {
  if (preview_rect.empty()) {
    return;
  }
  active_clip_ = nullptr;
  const bool is_rtl = rtl();
  const int pad_x = p(metrics::kPreviewPaddingX);
  const int pad_y = p(metrics::kPreviewPaddingY);
  const int inner_x = preview_rect.x + pad_x;
  const int inner_w = std::max(0, preview_rect.width - pad_x * 2);

  const std::string caption = t("preview.title");
  const int caption_h =
      std::max(1, measurer_.measure(caption, small_font(), dpi_, inner_w, true).height);
  scene_.text(Rect{inner_x, preview_rect.y + pad_y, inner_w, caption_h}, caption, small_font(),
              palette_.muted, is_rtl ? TextAlign::Right : TextAlign::Left, TextVAlign::Top,
              is_rtl, true, false, nullptr);
  const int content_top = preview_rect.y + pad_y + caption_h + p(metrics::kPreviewCardGap);

  const int button_h = p(metrics::kPreviewButtonHeight);
  const int button_y = preview_rect.bottom() - pad_y - button_h;
  const metrics::PreviewFooterPlacement placement =
      metrics::preview_footer(dpi_, inner_w, 3, is_rtl);

  const int icon_h = p(30);
  const int icon_gap = p(6);
  const int icons_w = icon_h * 2 + icon_gap;
  const int status_w = std::max(0, inner_w - icons_w - p(10));
  const std::string status = current_status_text();
  const int status_h =
      status.empty()
          ? 0
          : std::max(1, measurer_.measure(status, small_font(), dpi_, status_w, true).height);
  const int row_h = std::max(icon_h, status_h);
  const int row_y = button_y - p(10) - row_h;
  const int status_x = is_rtl ? inner_x + icons_w + p(10) : inner_x;
  if (status_h > 0) {
    scene_.text(Rect{status_x, row_y + (row_h - status_h) / 2, status_w, status_h}, status,
                small_font(),
                footer_state_ == FooterState::SaveFailed ? palette_.warning : palette_.muted,
                is_rtl ? TextAlign::Right : TextAlign::Left, TextVAlign::Top, is_rtl, true, false,
                nullptr);
  }
  for (int index = 0; index < 2; ++index) {
    const int icon_x =
        is_rtl ? inner_x + icons_w - icon_h - index * (icon_h + icon_gap)
               : inner_x + inner_w - icons_w + index * (icon_h + icon_gap);
    const Rect icon_rect{icon_x, row_y + (row_h - icon_h) / 2, icon_h, icon_h};
    if (index == 0) {
      add_icon_button("footer.undo", icon_rect, 0xE7A7, t("footer.undo"),
                      !undo_history_.empty(), [this] {
                        clear_search_highlight();
                        undo();
                      });
    } else {
      add_icon_button("footer.redo", icon_rect, 0xE7A6, t("footer.redo"),
                      !redo_history_.empty(), [this] {
                        clear_search_highlight();
                        redo();
                      });
    }
  }

  const int card_bottom = row_y - p(metrics::kPreviewCardGap);
  const Rect card{inner_x, content_top, inner_w, std::max(0, card_bottom - content_top)};
  if (!card.empty()) {
    draw_preview_card(card);
  }

  const std::string cancel_caption = t("footer.cancel");
  const std::string apply_caption = t("footer.apply");
  const std::string ok_caption = t("footer.ok");
  auto button_rect = [&](int index) {
    return Rect{inner_x + placement.button_x[static_cast<std::size_t>(index)], button_y,
                placement.button_width, button_h};
  };
  add_button("footer.cancel", button_rect(0), cancel_caption, false, true, [this] { cancel(); });
  add_button("footer.apply", button_rect(1), apply_caption, false, true, [this] { apply(false); });
  add_button("footer.ok", button_rect(2), ok_caption, true, true, [this] { apply(true); });
}

void SettingsUi::draw_preview_card(const Rect& card, const Rect* clip) {
  const cs::AppearanceSettings& appearance = edit_.appearance;
  const std::uint32_t backdrop = palette_.preview_backdrop;
  auto blend_channel = [](int foreground, int background, double alpha) {
    const double value = static_cast<double>(background) * (1.0 - alpha) +
                         static_cast<double>(foreground) * alpha;
    return std::clamp(static_cast<int>(std::lround(value)), 0, 255);
  };
  std::uint32_t card_color = backdrop;
  if (appearance.background_mode != cs::BackgroundMode::Transparent) {
    const std::uint32_t source = cs::parse_color_or(appearance.background_color, 0xFF16181Du);
    const double alpha =
        appearance.background_mode == cs::BackgroundMode::Solid
            ? 1.0
            : std::clamp(static_cast<double>(appearance.background_opacity) / 100.0, 0.0, 1.0);
    card_color = cs::color_from_argb(
        255,
        static_cast<std::uint8_t>(blend_channel(cs::color_red(source), cs::color_red(backdrop), alpha)),
        static_cast<std::uint8_t>(
            blend_channel(cs::color_green(source), cs::color_green(backdrop), alpha)),
        static_cast<std::uint8_t>(
            blend_channel(cs::color_blue(source), cs::color_blue(backdrop), alpha)));
  }
  const int max_radius = std::max(0, std::min(card.width, card.height) / 2);
  const int radius = std::clamp(p(edit_.appearance.corner_radius), 0, max_radius);
  const float f_radius = static_cast<float>(radius);
  scene_.fill_rounded(card, f_radius, card_color, clip);
  if (appearance.show_border && appearance.border_thickness > 0) {
    const std::uint32_t border = cs::parse_color_or(appearance.border_color, 0x33FFFFFFu);
    scene_.stroke_rounded(card, f_radius, border,
                          static_cast<float>(std::max(1, p(appearance.border_thickness))), clip);
  }

  const core::DateTime now =
      callbacks_.now_provider ? callbacks_.now_provider() : core::DateTime(2026, 1, 1);
  const core::formatting::ClockLines clock_lines =
      core::formatting::build_clock_lines(now, edit_);
  struct PreviewLine {
    std::string text;
    FontStyle font;
    std::uint32_t color = 0xFFFFFFFFu;
    TextAlign align = TextAlign::Center;
    bool rtl = false;
  };
  std::vector<PreviewLine> lines;
  auto add_line = [&](const std::optional<std::string>& text, const std::string& family,
                      double size, int weight, const std::string& colour, TextAlign align,
                      bool right_to_left) {
    if (!text.has_value() || text->empty()) {
      return;
    }
    PreviewLine line;
    line.text = *text;
    line.font.family = family.empty() ? "Segoe UI" : family;
    line.font.size_dip = std::max(6.0, size);
    line.font.weight = std::clamp(weight, 1, 999);
    line.font.italic = false;
    line.color = cs::parse_color_or(colour, 0xFFFFFFFFu);
    line.align = align;
    line.rtl = right_to_left;
    lines.push_back(std::move(line));
  };
  const cs::ClockSettings& clock = edit_.clock;
  const cs::PersianDateSettings& persian = edit_.dates.persian;
  const cs::GregorianDateSettings& gregorian = edit_.dates.gregorian;
  auto add_clock_line = [&] {
    add_line(clock_lines.time, clock.font_family, clock.font_size, clock.font_weight, clock.color,
             to_text_align(clock.alignment), false);
  };
  auto add_persian_line = [&] {
    add_line(clock_lines.persian_date, persian.font_family, persian.font_size,
             persian.font_weight, persian.color, TextAlign::Center, true);
  };
  auto add_gregorian_line = [&] {
    add_line(clock_lines.gregorian_date, gregorian.font_family, gregorian.font_size,
             gregorian.font_weight, gregorian.color, TextAlign::Center, false);
  };
  const bool analog_mode = edit_analog_.display == cs::ClockDisplayMode::Analog;
  if (analog_mode) {
    switch (edit_.dates.order) {
      case cs::StackOrder::GregorianFirst:
        add_gregorian_line();
        add_persian_line();
        break;
      case cs::StackOrder::PersianFirst:
      default:
        add_persian_line();
        add_gregorian_line();
        break;
    }
  } else {
    switch (edit_.dates.order) {
      case cs::StackOrder::PersianFirst:
        add_persian_line();
        add_clock_line();
        add_gregorian_line();
        break;
      case cs::StackOrder::GregorianFirst:
        add_gregorian_line();
        add_clock_line();
        add_persian_line();
        break;
      default:
        add_clock_line();
        add_persian_line();
        add_gregorian_line();
        break;
    }
  }

  auto draw_placeholder = [&] {
    const Rect content{card.x + p(12), card.y + p(12), std::max(1, card.width - p(24)),
                       std::max(1, card.height - p(24))};
    scene_.text(content, t("preview.empty"), small_font(), palette_.muted, TextAlign::Center,
                TextVAlign::Center, rtl(), true, false, clip);
  };

  if (analog_mode) {
    const bool face_visible = edit_.clock.show_clock;
    if (lines.empty() && !face_visible) {
      draw_placeholder();
      return;
    }
    const int margin =
        std::clamp(p(16), 0, std::max(0, std::min(card.width, card.height) / 3));
    const Rect content{card.x + margin, card.y + margin, std::max(1, card.width - margin * 2),
                       std::max(1, card.height - margin * 2)};
    double gap = std::max(0.0, appearance.line_gap) * static_cast<double>(dpi_) / 96.0;
    auto measure_lines = [&]() {
      double widest = 1.0;
      double total_height = 0.0;
      for (const PreviewLine& line : lines) {
        const TextMetrics metrics = measurer_.measure(line.text, line.font, dpi_, 0, false);
        widest = std::max(widest, static_cast<double>(std::max(1, metrics.width)));
        total_height += static_cast<double>(std::max(1, metrics.height));
      }
      total_height += gap * static_cast<double>(lines.size() > 0 ? lines.size() - 1 : 0);
      return std::pair<double, double>{widest, total_height};
    };
    auto scale_lines = [&](double factor) {
      if (factor >= 1.0) {
        return;
      }
      factor = std::max(0.15, factor);
      for (PreviewLine& line : lines) {
        line.font.size_dip = std::max(4.0, line.font.size_dip * factor);
      }
      gap *= factor;
    };
    auto [widest, date_height] = measure_lines();
    if (widest > content.width) {
      scale_lines(static_cast<double>(content.width) / widest);
      const auto remeasured = measure_lines();
      widest = remeasured.first;
      date_height = remeasured.second;
    }
    (void)widest;
    const int gap_face = std::max(static_cast<int>(std::lround(gap)), p(8));
    auto draw_date_lines = [&](int start_y) {
      int y = start_y;
      const int line_gap = static_cast<int>(std::lround(gap));
      for (const PreviewLine& line : lines) {
        const TextMetrics metrics = measurer_.measure(line.text, line.font, dpi_, 0, false);
        const int line_h = std::max(1, metrics.height);
        scene_.text(Rect{content.x, y, content.width, line_h}, line.text, line.font, line.color,
                    line.align, TextVAlign::Center, line.rtl, false, true, clip);
        y += line_h + line_gap;
      }
    };
    if (!face_visible) {
      if (date_height > content.height && date_height > 0.0) {
        scale_lines(static_cast<double>(content.height) / date_height);
        const auto remeasured = measure_lines();
        date_height = remeasured.second;
      }
      draw_date_lines(content.y +
                      std::max(0, static_cast<int>((content.height - date_height) / 2.0)));
      return;
    }
    if (!lines.empty() && date_height > content.height * 0.4) {
      scale_lines((content.height * 0.4) / date_height);
      const auto remeasured = measure_lines();
      date_height = remeasured.second;
    }
    const int face_gap = lines.empty() ? 0 : gap_face;
    const double available_for_face = content.height - (lines.empty() ? 0.0 : date_height + face_gap);
    const double requested = p(edit_analog_.size_px);
    const double diameter =
        std::max(1.0, std::min({requested, static_cast<double>(content.width),
                                std::max(1.0, available_for_face)}));
    const int face_size = std::max(1, static_cast<int>(std::lround(diameter)));
    const double total_block = face_size + (lines.empty() ? 0.0 : date_height + face_gap);
    const int start_y =
        content.y + std::max(0, static_cast<int>((content.height - total_block) / 2.0));
    const Rect face_rect{content.x + (content.width - face_size) / 2, start_y, face_size,
                         face_size};
    draw_preview_analog_face(face_rect, now, clip);
    if (!lines.empty()) {
      draw_date_lines(start_y + face_size + face_gap);
    }
    return;
  }

  if (lines.empty()) {
    draw_placeholder();
    return;
  }

  const int padding = std::clamp(p(appearance.padding), 0, std::max(0, std::min(card.width, card.height) / 3));
  const Rect content{card.x + padding, card.y + padding, std::max(1, card.width - padding * 2),
                     std::max(1, card.height - padding * 2)};
  double gap = std::max(0.0, appearance.line_gap) * static_cast<double>(dpi_) / 96.0;
  auto measure_lines = [&]() {
    double widest = 1.0;
    double total_height = 0.0;
    for (const PreviewLine& line : lines) {
      const TextMetrics metrics = measurer_.measure(line.text, line.font, dpi_, 0, false);
      widest = std::max(widest, static_cast<double>(std::max(1, metrics.width)));
      total_height += static_cast<double>(std::max(1, metrics.height));
    }
    total_height += gap * static_cast<double>(lines.size() > 0 ? lines.size() - 1 : 0);
    return std::pair<double, double>{widest, total_height};
  };
  auto [widest, total_height] = measure_lines();
  double scale = 1.0;
  if (widest > content.width) {
    scale = std::min(scale, static_cast<double>(content.width) / widest);
  }
  if (total_height > content.height && total_height > 0.0) {
    scale = std::min(scale, static_cast<double>(content.height) / total_height);
  }
  scale = std::max(0.15, scale);
  if (scale < 1.0) {
    for (PreviewLine& line : lines) {
      line.font.size_dip = std::max(4.0, line.font.size_dip * scale);
    }
    gap *= scale;
    const auto remeasured = measure_lines();
    widest = remeasured.first;
    total_height = remeasured.second;
  }
  (void)widest;
  int y = content.y + std::max(0, static_cast<int>((content.height - total_height) / 2.0));
  const int line_gap = static_cast<int>(std::lround(gap));
  for (const PreviewLine& line : lines) {
    const TextMetrics metrics = measurer_.measure(line.text, line.font, dpi_, 0, false);
    const int line_h = std::max(1, metrics.height);
    scene_.text(Rect{content.x, y, content.width, line_h}, line.text, line.font, line.color,
                line.align, TextVAlign::Center, line.rtl, false, true, clip);
    y += line_h + line_gap;
  }
}

void SettingsUi::draw_preview_analog_face(const Rect& bounds, const core::DateTime& now,
                                          const Rect* clip) {
  if (bounds.empty()) {
    return;
  }
  const cs::AnalogFacePalette palette = cs::analog_face_palette(edit_analog_);
  const float diameter = static_cast<float>(std::min(bounds.width, bounds.height));
  const float radius = diameter / 2.0f;
  const float cx = static_cast<float>(bounds.x) + static_cast<float>(bounds.width) / 2.0f;
  const float cy = static_cast<float>(bounds.y) + static_cast<float>(bounds.height) / 2.0f;
  const float pi = 3.14159265358979323846f;
  const float face_radius = diameter / 2.0f;
  scene_.fill_rounded(bounds, face_radius, palette.face_argb, clip);
  scene_.stroke_rounded(bounds, face_radius, palette.ring_argb,
                        std::max(1.0f, diameter * static_cast<float>(cs::kAnalogRingWidth)), clip);
  const std::vector<int> numeral_hours = cs::analog_numeral_hours(edit_analog_.numbers);
  auto has_numeral = [&](int hour) {
    return std::find(numeral_hours.begin(), numeral_hours.end(), hour) != numeral_hours.end();
  };
  for (int hour = 1; hour <= 12; ++hour) {
    if (has_numeral(hour)) {
      continue;
    }
    const float radians = static_cast<float>(hour % 12) * 30.0f * pi / 180.0f;
    const float inner = radius * static_cast<float>(cs::kAnalogTickInner);
    const float outer = radius * static_cast<float>(cs::kAnalogTickOuter);
    ScenePoint points[2] = {
        ScenePoint{cx + std::sin(radians) * inner, cy - std::cos(radians) * inner},
        ScenePoint{cx + std::sin(radians) * outer, cy - std::cos(radians) * outer}};
    const float width =
        (hour % 3 == 0)
            ? std::max(1.0f, diameter * static_cast<float>(cs::kAnalogQuarterTickWidth))
            : std::max(1.0f, diameter * static_cast<float>(cs::kAnalogTickWidth));
    scene_.polyline(points, 2, width, palette.tick_argb, clip);
  }
  for (const int hour : numeral_hours) {
    const float radians = static_cast<float>(hour % 12) * 30.0f * pi / 180.0f;
    const float px = cx + std::sin(radians) * radius * static_cast<float>(cs::kAnalogNumeralRadius);
    const float py = cy - std::cos(radians) * radius * static_cast<float>(cs::kAnalogNumeralRadius);
    const int box = std::max(1, static_cast<int>(std::lround(diameter * 0.30f)));
    FontStyle style;
    style.family = "Segoe UI";
    style.size_dip =
        static_cast<double>(diameter) * cs::kAnalogNumeralSize * 96.0 / static_cast<double>(dpi_);
    style.weight = 600;
    scene_.text(Rect{static_cast<int>(std::lround(px)) - box / 2,
                     static_cast<int>(std::lround(py)) - box / 2, box, box},
                cs::analog_numeral_text(hour, edit_.clock.numerals), style, palette.numeral_argb,
                TextAlign::Center, TextVAlign::Center, false, false, false, clip);
  }
  const cs::AnalogHandAngles angles = cs::analog_hand_angles(now);
  auto draw_hand = [&](double degrees, double length_ratio, double width_ratio,
                       std::uint32_t color) {
    const float radians = static_cast<float>(degrees) * pi / 180.0f;
    const float length = radius * static_cast<float>(length_ratio);
    ScenePoint points[2] = {ScenePoint{cx, cy},
                            ScenePoint{cx + std::sin(radians) * length,
                                       cy - std::cos(radians) * length}};
    scene_.polyline(points, 2, std::max(1.0f, diameter * static_cast<float>(width_ratio)), color,
                    clip);
  };
  draw_hand(angles.hour_degrees, cs::kAnalogHourLength, cs::kAnalogHourWidth,
            palette.hand_argb);
  draw_hand(angles.minute_degrees, cs::kAnalogMinuteLength, cs::kAnalogMinuteWidth,
            palette.hand_argb);
  if (edit_analog_.show_second_hand) {
    draw_hand(angles.second_degrees, cs::kAnalogSecondLength, cs::kAnalogSecondWidth,
              palette.accent_argb);
  }
  const float hub = std::max(1.0f, diameter * static_cast<float>(cs::kAnalogHubRadius));
  const int hub_size = std::max(2, static_cast<int>(std::lround(hub * 2.0f)));
  scene_.fill_rounded(
      Rect{static_cast<int>(std::lround(cx)) - hub_size / 2,
           static_cast<int>(std::lround(cy)) - hub_size / 2, hub_size, hub_size},
      static_cast<float>(hub_size) / 2.0f, palette.accent_argb, clip);
}

void SettingsUi::build_dropdown() {
  if (open_combo_id_.empty() || open_combo_info_.options.empty()) {
    close_combo();
    return;
  }
  const int count = static_cast<int>(open_combo_info_.options.size());
  const int visible = std::min(count, std::max(1, open_combo_info_.max_visible));
  const int item_height = p(metrics::kRowHeight);
  const bool preview_fonts = open_combo_info_.preview_fonts;
  const std::string font_sample = "12:34";
  auto font_row_style = [](const std::string& family) {
    FontStyle style = body_font();
    style.family = family;
    return style;
  };
  int widest = 0;
  for (const std::string& option : open_combo_info_.options) {
    if (preview_fonts) {
      const FontStyle style = font_row_style(option);
      const int name_width = measurer_.measure(option, style, dpi_, 0, false).width;
      const int sample_width = measurer_.measure(font_sample, style, dpi_, 0, false).width;
      widest = std::max(widest, name_width + p(12) + sample_width + p(2));
    } else {
      widest = std::max(widest, measurer_.measure(option, body_font(), dpi_, 0, false).width);
    }
  }
  int drop_width =
      metrics::drop_down_width(open_combo_rect_.width, widest, p(metrics::kComboDropDownExtra));
  drop_width = std::min(drop_width, std::max(p(80), client_width_));
  const int drop_height = visible * item_height;

  int x = std::clamp(open_combo_rect_.x, 0, std::max(0, client_width_ - drop_width));
  int y = open_combo_rect_.bottom() + p(2);
  if (y + drop_height > client_height_) {
    const int above = open_combo_rect_.y - drop_height - p(2);
    y = above >= 0 ? above : std::max(0, client_height_ - drop_height);
  }
  y = std::clamp(y, 0, std::max(0, client_height_ - drop_height));

  combo_scroll_ = std::clamp(combo_scroll_, 0, std::max(0, count - visible));
  if (combo_highlight_ < combo_scroll_) {
    combo_scroll_ = combo_highlight_;
  }
  if (combo_highlight_ >= combo_scroll_ + visible) {
    combo_scroll_ = combo_highlight_ - visible + 1;
  }
  combo_scroll_ = std::clamp(combo_scroll_, 0, std::max(0, count - visible));

  const Rect panel{x, y, drop_width, drop_height};
  const float radius = static_cast<float>(p(metrics::kButtonRadius));
  scene_.fill_rounded(panel, radius, palette_.card, nullptr);
  scene_.stroke_rounded(panel, radius, palette_.control_border,
                        static_cast<float>(std::max(1, p(1))), nullptr);

  for (int row = 0; row < visible; ++row) {
    const int index = combo_scroll_ + row;
    if (index < 0 || index >= count) {
      continue;
    }
    const Rect item{x, y + row * item_height, drop_width, item_height};
    const bool highlighted = index == combo_highlight_;
    if (highlighted) {
      scene_.fill_rect(item, palette_.accent_fill, nullptr);
    }
    const std::string& option_text = open_combo_info_.options[static_cast<std::size_t>(index)];
    if (preview_fonts) {
      const FontStyle style = font_row_style(option_text);
      const std::uint32_t name_color = highlighted ? palette_.on_accent : palette_.text;
      const std::uint32_t sample_color = highlighted ? palette_.on_accent : palette_.muted;
      const int pad = p(8);
      const int gap_px = p(12);
      const int sample_width = measurer_.measure(font_sample, style, dpi_, 0, false).width;
      const int sample_box = sample_width + p(2);
      const Rect sample_rect =
          rtl() ? Rect{x + pad, item.y, sample_box, item_height}
                : Rect{x + drop_width - pad - sample_box, item.y, sample_box, item_height};
      const Rect name_rect =
          rtl() ? Rect{x + pad + sample_box + gap_px, item.y,
                       std::max(0, drop_width - pad * 2 - sample_box - gap_px), item_height}
                : Rect{x + pad, item.y,
                       std::max(0, drop_width - pad * 2 - sample_box - gap_px), item_height};
      scene_.text(name_rect, option_text, style, name_color,
                  rtl() ? TextAlign::Right : TextAlign::Left, TextVAlign::Center, rtl(), false,
                  true, nullptr);
      scene_.text(sample_rect, font_sample, style, sample_color,
                  rtl() ? TextAlign::Left : TextAlign::Right, TextVAlign::Center, false, false,
                  true, nullptr);
    } else {
      const Rect text_rect{x + p(8), item.y, std::max(0, drop_width - p(16)), item_height};
      scene_.text(text_rect, option_text, body_font(),
                  highlighted ? palette_.on_accent : palette_.text,
                  rtl() ? TextAlign::Right : TextAlign::Left, TextVAlign::Center, rtl(), false,
                  true, nullptr);
    }
    const std::string item_id =
        "combo.item." + open_combo_id_ + "." + std::to_string(index);
    add_hit(item_id, item, true, false, kDropdownLayer);
    add_action(item_id, [this, index] { handle_combo_selected(index); });
  }
}

bool SettingsUi::search_results_visible() const noexcept {
  return dialog_ == SettingsDialog::None && open_combo_id_.empty() &&
         focused_id_ == "search.box" && !search_query_.empty();
}

bool SettingsUi::clear_search_highlight() {
  if (search_highlight_id_.empty()) {
    return false;
  }
  search_highlight_id_.clear();
  return true;
}

void SettingsUi::refresh_search_results() {
  search_results_dirty_ = false;
  search_results_.clear();
  if (search_query_.empty()) {
    search_highlight_ = 0;
    search_scroll_ = 0;
    return;
  }
  const std::vector<std::string> tokens = search_query_tokens(search_query_);
  if (tokens.empty()) {
    search_highlight_ = 0;
    search_scroll_ = 0;
    return;
  }
  for (const SettingSearchEntry& entry : settings_search_index()) {
    const std::string label = t(entry.label_key);
    const std::string hint = (entry.hint_key != nullptr && entry.hint_key[0] != '\0')
                                 ? t(entry.hint_key)
                                 : std::string();
    const std::string keywords =
        entry.keywords != nullptr ? std::string(entry.keywords) : std::string();
    const std::string haystack = normalize_search_text(label + " " + hint + " " + keywords);
    if (!search_tokens_match(haystack, tokens)) {
      continue;
    }
    SearchResult result;
    result.entry = &entry;
    result.label = label;
    result.page_name = t(search_page_name_key(entry.page));
    result.accessible_name = f("search.resultName", {result.label, result.page_name});
    search_results_.push_back(std::move(result));
  }
  const int count = static_cast<int>(search_results_.size());
  if (count <= 0) {
    search_highlight_ = 0;
    search_scroll_ = 0;
  } else {
    search_highlight_ = std::clamp(search_highlight_, 0, count - 1);
  }
}

void SettingsUi::ensure_search_results() {
  if (search_results_dirty_) {
    refresh_search_results();
  }
}

void SettingsUi::focus_search_box() {
  close_combo();
  focused_id_ = "search.box";
  pressed_id_.clear();
  hover_id_.clear();
  search_highlight_id_.clear();
  search_results_dirty_ = true;
}

void SettingsUi::build_search_results() {
  search_panel_rect_ = Rect{};
  if (!search_results_visible()) {
    return;
  }
  ensure_search_results();
  const bool is_rtl = rtl();
  const int pad = p(4);
  const int row_height = p(40);
  const int panel_width = std::min(p(420), std::max(p(160), client_width_ - p(16)));
  int x = is_rtl ? search_box_rect_.right() - panel_width : search_box_rect_.x;
  x = std::clamp(x, p(8), std::max(p(8), client_width_ - p(8) - panel_width));
  const int y = search_box_rect_.bottom() + p(4);
  const int max_height = std::max(p(40), client_height_ - y - p(8));
  const int count = static_cast<int>(search_results_.size());
  const int max_visible = std::max(1, std::min(8, (max_height - pad * 2) / row_height));
  const int visible = count > 0 ? std::min(count, max_visible) : 0;
  const int panel_height = count > 0 ? pad * 2 + visible * row_height : p(38);
  const Rect panel{x, y, panel_width, panel_height};
  search_panel_rect_ = panel;
  const float radius = static_cast<float>(p(8));
  scene_.fill_rounded(panel, radius, palette_.card, nullptr);
  scene_.stroke_rounded(panel, radius, palette_.control_border,
                        static_cast<float>(std::max(1, p(1))), nullptr);
  if (count == 0) {
    const std::string message = f("search.empty", {search_query_});
    const bool text_rtl = is_rtl || contains_rtl_text(search_query_);
    const Rect text_rect{panel.x + p(12), panel.y, std::max(0, panel.width - p(24)), panel.height};
    scene_.text(text_rect, message, small_font(), palette_.muted,
                text_rtl ? TextAlign::Right : TextAlign::Left, TextVAlign::Center, text_rtl, false,
                true, nullptr);
    return;
  }
  search_highlight_ = std::clamp(search_highlight_, 0, count - 1);
  if (search_highlight_ < search_scroll_) {
    search_scroll_ = search_highlight_;
  }
  if (search_highlight_ >= search_scroll_ + visible) {
    search_scroll_ = search_highlight_ - visible + 1;
  }
  search_scroll_ = std::clamp(search_scroll_, 0, std::max(0, count - visible));
  for (int row = 0; row < visible; ++row) {
    const int index = search_scroll_ + row;
    const SearchResult& result = search_results_[static_cast<std::size_t>(index)];
    const Rect item{panel.x + pad, panel.y + pad + row * row_height,
                    std::max(1, panel.width - pad * 2), row_height};
    const bool highlighted = index == search_highlight_;
    if (highlighted) {
      scene_.fill_rounded(item, static_cast<float>(p(6)), palette_.accent_fill, nullptr);
    }
    const TextAlign align = is_rtl ? TextAlign::Right : TextAlign::Left;
    const Rect label_rect{item.x + p(8), item.y + p(4), std::max(0, item.width - p(16)), p(18)};
    const Rect page_rect{item.x + p(8), item.y + p(22), std::max(0, item.width - p(16)), p(15)};
    scene_.text(label_rect, result.label, body_font(),
                highlighted ? palette_.on_accent : palette_.text, align, TextVAlign::Center,
                is_rtl || contains_rtl_text(result.label), false, true, nullptr);
    scene_.text(page_rect, result.page_name, small_font(),
                highlighted ? palette_.on_accent : palette_.muted, align, TextVAlign::Center,
                is_rtl || contains_rtl_text(result.page_name), false, true, nullptr);
    const std::string item_id = "search.result." + std::to_string(index);
    add_hit(item_id, item, true, false, kDropdownLayer);
    add_action(item_id, [this, index] { activate_search_result(index); });
    add_accessible(item_id, result.accessible_name, AccessibleRole::Button, item, true, false);
    control_texts_[item_id] = result.label;
    row_labels_[item_id] = result.label;
  }
}

void SettingsUi::draw_search_highlight() {
  if (search_highlight_id_.empty()) {
    return;
  }
  const auto found = bounds_.find(search_highlight_id_);
  if (found == bounds_.end()) {
    return;
  }
  const int outset = p(3);
  const Rect ring{found->second.x - outset, found->second.y - outset,
                  found->second.width + outset * 2, found->second.height + outset * 2};
  if (ring.width <= 2 || ring.height <= 2) {
    return;
  }
  const Rect* clip = nullptr;
  if (has_page_host_) {
    const Rect clipped = intersect_rect(ring, page_host_);
    if (clipped.width <= 0 || clipped.height <= 0) {
      return;
    }
    clip = &page_host_;
  }
  scene_.stroke_rounded(ring, static_cast<float>(p(8)), palette_.accent,
                        static_cast<float>(std::max(2, p(2))), clip);
}

std::string SettingsUi::resolve_search_target(const std::string& control_id) const {
  for (const AccessibleItem& item : accessibles_) {
    if (item.id == control_id && item.focusable && item.enabled) {
      return item.id;
    }
  }
  for (const AccessibleItem& item : accessibles_) {
    if (item.id.rfind(control_id + ".", 0) == 0 && item.focusable && item.enabled) {
      return item.id;
    }
  }
  if (bounds_.find(control_id) != bounds_.end()) {
    return control_id;
  }
  for (const auto& entry : bounds_) {
    if (entry.first.rfind(control_id + ".", 0) == 0) {
      return entry.first;
    }
  }
  return std::string();
}

void SettingsUi::prepare_search_target(const std::string& control_id) {
  if (control_id == "appearance.preview") {
    appearance_preview_expanded_ = true;
  }
  if (control_id == "appearance.advanced" ||
      control_id.rfind("appearance.layout.", 0) == 0 ||
      control_id.rfind("appearance.shadows.", 0) == 0) {
    appearance_advanced_expanded_ = true;
  }
  if (control_id.rfind("appearance.persian.", 0) == 0) {
    appearance_text_section_ = AppearanceTextSection::Persian;
  } else if (control_id.rfind("appearance.gregorian.", 0) == 0) {
    appearance_text_section_ = AppearanceTextSection::Gregorian;
  } else if (control_id == "appearance.clock.font" ||
             control_id == "appearance.clock.size" ||
             control_id == "appearance.clock.weight" ||
             control_id == "appearance.clock.colour" ||
             control_id == "appearance.clock.alignment") {
    appearance_text_section_ = AppearanceTextSection::Clock;
  }
  if (control_id.rfind("clock.analog.", 0) == 0 &&
      edit_analog_.display != cs::ClockDisplayMode::Analog) {
    edit_analog_.display = cs::ClockDisplayMode::Analog;
    changed();
  }
}

void SettingsUi::apply_pending_search_jump() {
  if (pending_search_jump_id_.empty()) {
    return;
  }
  const std::string wanted = pending_search_jump_id_;
  pending_search_jump_id_.clear();
  const std::string target = resolve_search_target(wanted);
  if (target.empty()) {
    return;
  }
  for (const AccessibleItem& item : accessibles_) {
    if (item.id == target && item.focusable && item.enabled) {
      focused_id_ = target;
      hover_id_.clear();
      pressed_id_.clear();
      hotkey_modifier_pending_id_.clear();
      break;
    }
  }
  if (bounds_.find(target) != bounds_.end()) {
    ensure_focus_visible(target);
    search_highlight_id_ = target;
  }
}

void SettingsUi::activate_search_result(int index) {
  ensure_search_results();
  if (index < 0 || index >= static_cast<int>(search_results_.size())) {
    return;
  }
  const SettingSearchEntry* entry = search_results_[static_cast<std::size_t>(index)].entry;
  if (entry == nullptr) {
    return;
  }
  close_combo();
  search_highlight_id_.clear();
  show_page(entry->page);
  prepare_search_target(entry->control_id);
  pending_search_jump_id_ = entry->control_id;
  if (client_width_ > 0 && client_height_ > 0) {
    build(client_width_, client_height_);
    build(client_width_, client_height_);
  }
}

bool SettingsUi::search_key(UiKey key, bool ctrl, bool shift, bool alt) {
  (void)ctrl;
  (void)alt;
  if (key == UiKey::Escape) {
    if (!search_query_.empty()) {
      search_query_.clear();
      search_results_dirty_ = true;
      search_highlight_ = 0;
      search_scroll_ = 0;
      search_highlight_id_.clear();
      return true;
    }
    focused_id_ = top_nav_id(page_);
    return true;
  }
  if (key == UiKey::Backspace) {
    if (utf8_pop_back(search_query_)) {
      search_results_dirty_ = true;
      search_highlight_ = 0;
      search_scroll_ = 0;
      return true;
    }
    return false;
  }
  if (key == UiKey::Delete) {
    if (!search_query_.empty()) {
      search_query_.clear();
      search_results_dirty_ = true;
      search_highlight_ = 0;
      search_scroll_ = 0;
      return true;
    }
    return false;
  }
  if (key != UiKey::Up && key != UiKey::Down && key != UiKey::PageUp &&
      key != UiKey::PageDown && key != UiKey::Home && key != UiKey::End && key != UiKey::Enter &&
      key != UiKey::Tab && key != UiKey::Space) {
    return false;
  }
  if (key == UiKey::Tab || key == UiKey::Space) {
    return false;
  }
  ensure_search_results();
  const int count = static_cast<int>(search_results_.size());
  if (key == UiKey::Enter) {
    if (count > 0) {
      activate_search_result(std::clamp(search_highlight_, 0, count - 1));
    }
    return true;
  }
  if (count <= 0) {
    return false;
  }
  const int previous = search_highlight_;
  if (key == UiKey::Down) {
    search_highlight_ = std::min(count - 1, search_highlight_ + 1);
  } else if (key == UiKey::Up) {
    search_highlight_ = std::max(0, search_highlight_ - 1);
  } else if (key == UiKey::PageDown) {
    search_highlight_ = std::min(count - 1, search_highlight_ + 5);
  } else if (key == UiKey::PageUp) {
    search_highlight_ = std::max(0, search_highlight_ - 5);
  } else if (key == UiKey::Home) {
    search_highlight_ = 0;
  } else if (key == UiKey::End) {
    search_highlight_ = count - 1;
  }
  (void)shift;
  return search_highlight_ != previous;
}

bool SettingsUi::search_char_input(std::string_view utf8) {
  if (focused_id_ != "search.box") {
    return false;
  }
  if (utf8.empty() || utf8_length(search_query_) >= 64) {
    return false;
  }
  for (const char c : utf8) {
    if (static_cast<unsigned char>(c) < 0x20) {
      return false;
    }
  }
  search_query_.append(utf8);
  search_results_dirty_ = true;
  search_highlight_ = 0;
  search_scroll_ = 0;
  search_highlight_id_.clear();
  return true;
}

void SettingsUi::build_dialog(int client_width, int client_height) {
  switch (dialog_) {
    case SettingsDialog::UnsavedChanges:
      build_unsaved_dialog(client_width, client_height);
      break;
    case SettingsDialog::PresetName:
      build_preset_name_dialog(client_width, client_height);
      break;
    case SettingsDialog::ConfirmRemovePreset:
      build_remove_preset_dialog(client_width, client_height);
      break;
    case SettingsDialog::Message:
      build_message_dialog(client_width, client_height);
      break;
    case SettingsDialog::Color:
      build_color_dialog(client_width, client_height);
      break;
    default:
      break;
  }
}

void SettingsUi::build_unsaved_dialog(int client_width, int client_height) {
  scene_.fill_rect(Rect{0, 0, client_width, client_height}, palette_.scrim, nullptr);
  const std::string title = t("dialog.unsaved.title");
  const std::string message = t("dialog.unsaved.message");
  const std::string save_caption = t("dialog.unsaved.save");
  const std::string discard_caption = t("dialog.unsaved.discard");
  const std::string back_caption = t("dialog.unsaved.cancel");
  const int padding = p(22);
  const int gap = p(8);
  const int button_gap = p(10);
  const int button_height = p(34);
  const int save_w = button_width_for(save_caption, 92);
  const int discard_w = button_width_for(discard_caption, 92);
  const int back_w = button_width_for(back_caption, 92);
  const int total_buttons = save_w + back_w + discard_w + gap * 2;
  int message_width = p(430);
  int panel_width = std::max(message_width, total_buttons) + padding * 2;
  panel_width = std::min(panel_width, std::max(p(240), client_width - p(24)));
  const int inner_width = std::max(p(120), panel_width - padding * 2);
  message_width = std::min(message_width, inner_width);
  const int title_h = std::max(1, measurer_.measure(title, body_strong_font(), dpi_, inner_width,
                                                    true).height);
  const int message_h = std::max(1, measurer_.measure(message, body_font(), dpi_, message_width,
                                                      true).height);
  const int panel_height =
      padding + title_h + p(8) + message_h + button_gap + button_height + padding;
  const int panel_x = (client_width - panel_width) / 2;
  const int panel_y = std::max(p(8), (client_height - panel_height) / 2);
  const Rect panel{panel_x, panel_y, panel_width, panel_height};
  scene_.fill_rounded(panel, static_cast<float>(p(10)), palette_.page, nullptr);
  scene_.stroke_rounded(panel, static_cast<float>(p(10)), palette_.divider,
                        static_cast<float>(std::max(1, p(1))), nullptr);
  const TextAlign align = rtl() ? TextAlign::Right : TextAlign::Left;
  scene_.text(Rect{panel_x + padding, panel_y + padding, inner_width, title_h}, title,
              body_strong_font(), palette_.text, align, TextVAlign::Top, rtl(), true, false,
              nullptr);
  const int message_y = panel_y + padding + title_h + p(8);
  scene_.text(Rect{panel_x + padding, message_y, message_width, message_h}, message, body_font(),
              palette_.text, align, TextVAlign::Top, rtl(), true, false, nullptr);
  const int button_y = message_y + message_h + button_gap;

  Rect save_rect;
  Rect discard_rect;
  Rect back_rect;
  if (rtl()) {
    save_rect = Rect{panel_x + padding, button_y, save_w, button_height};
    back_rect = Rect{panel_x + padding + save_w + gap, button_y, back_w, button_height};
    discard_rect = Rect{panel_x + padding + save_w + gap + back_w + gap, button_y, discard_w,
                        button_height};
  } else {
    const int start = panel_x + panel_width - padding - total_buttons;
    discard_rect = Rect{start, button_y, discard_w, button_height};
    back_rect = Rect{start + discard_w + gap, button_y, back_w, button_height};
    save_rect = Rect{start + discard_w + gap + back_w + gap, button_y, save_w, button_height};
  }

  // Tab order: Close without saving, Back, Save; focus starts on Save.
  add_button("dialog.unsaved.discard", discard_rect, discard_caption, false, true,
             [this] {
               close_dialog();
               cancel();
             },
             kDialogLayer);
  add_button("dialog.unsaved.back", back_rect, back_caption, false, true,
             [this] { close_dialog(); }, kDialogLayer);
  add_button("dialog.unsaved.save", save_rect, save_caption, true, true,
             [this] {
               close_dialog();
               apply(true);
             },
             kDialogLayer);
}

void SettingsUi::build_preset_name_dialog(int client_width, int client_height) {
  scene_.fill_rect(Rect{0, 0, client_width, client_height}, palette_.scrim, nullptr);
  const std::string title =
      preset_dialog_rename_ ? t("dialog.preset.rename.title") : t("dialog.preset.save.title");
  const std::string prompt = t("dialog.preset.name");
  const std::string error = validate_preset_name(preset_name_input_);
  const std::string error_reserve = t("dialog.preset.name.invalid");
  const std::string ok_caption = t("footer.ok");
  const std::string cancel_caption = t("footer.cancel");
  const int padding = p(22);
  const int gap = p(8);
  const int field_height = p(30);
  const int button_height = p(34);
  int field_width = p(420);
  const int button_w = std::max(button_width_for(ok_caption, 92), button_width_for(cancel_caption, 92));
  int panel_width = std::max(field_width, button_w * 2 + gap) + padding * 2;
  panel_width = std::min(panel_width, std::max(p(240), client_width - p(24)));
  const int inner_width = std::max(p(120), panel_width - padding * 2);
  field_width = std::min(field_width, inner_width);
  const int title_h = std::max(1, measurer_.measure(title, body_strong_font(), dpi_, inner_width,
                                                    true).height);
  const int prompt_h =
      std::max(1, measurer_.measure(prompt, body_font(), dpi_, field_width, true).height);
  const int error_h =
      std::max(p(18), measurer_.measure(error_reserve, small_font(), dpi_, field_width, true).height);
  const int panel_height = padding + title_h + p(8) + prompt_h + gap + field_height + p(4) +
                           error_h + gap + button_height + padding;
  const int panel_x = (client_width - panel_width) / 2;
  const int panel_y = std::max(p(8), (client_height - panel_height) / 2);
  const Rect panel{panel_x, panel_y, panel_width, panel_height};
  scene_.fill_rounded(panel, static_cast<float>(p(10)), palette_.page, nullptr);
  scene_.stroke_rounded(panel, static_cast<float>(p(10)), palette_.divider,
                        static_cast<float>(std::max(1, p(1))), nullptr);
  const TextAlign align = rtl() ? TextAlign::Right : TextAlign::Left;
  scene_.text(Rect{panel_x + padding, panel_y + padding, inner_width, title_h}, title,
              body_strong_font(), palette_.text, align, TextVAlign::Top, rtl(), true, false,
              nullptr);
  const int prompt_y = panel_y + padding + title_h + p(8);
  scene_.text(Rect{panel_x + padding, prompt_y, field_width, prompt_h}, prompt, body_font(),
              palette_.text, align, TextVAlign::Top, rtl(), true, false, nullptr);
  const int field_y = prompt_y + prompt_h + gap;
  const Rect field{panel_x + padding, field_y, field_width, field_height};
  const float field_radius = static_cast<float>(p(6));
  scene_.fill_rounded(field, field_radius, palette_.field, nullptr);
  scene_.stroke_rounded(field, field_radius,
                        focused_id_ == "dialog.preset.input" ? palette_.accent
                                                             : palette_.control_border,
                        static_cast<float>(std::max(1, p(1))), nullptr);
  const bool input_rtl = contains_rtl_text(preset_name_input_);
  const Rect input_text_rect{field.x + p(8), field.y, std::max(0, field.width - p(16)),
                             field.height};
  if (!preset_name_input_.empty()) {
    scene_.text(input_text_rect, preset_name_input_, body_font(), palette_.text,
                input_rtl ? TextAlign::Right : TextAlign::Left, TextVAlign::Center, input_rtl,
                false, true, nullptr);
  }
  if (focused_id_ == "dialog.preset.input") {
    const int text_w = measurer_.measure(preset_name_input_, body_font(), dpi_, 0, false).width;
    const int caret_x =
        input_rtl ? std::clamp(field.right() - p(8) - text_w - p(1), field.x + p(4), field.right() - p(5))
                  : std::clamp(field.x + p(8) + text_w + p(1), field.x + p(4), field.right() - p(5));
    const int caret_h = p(18);
    scene_.fill_rect(Rect{caret_x, field.y + (field.height - caret_h) / 2, std::max(1, p(1)),
                          caret_h},
                     palette_.text, nullptr);
    draw_focus_ring("dialog.preset.input", field, palette_.focus_ring, field_radius);
  }
  add_hit("dialog.preset.input", field, true, true, kDialogLayer);
  add_accessible("dialog.preset.input", prompt, AccessibleRole::Edit, field, true, true);

  const int error_y = field_y + field_height + p(4);
  if (!error.empty()) {
    scene_.text(Rect{panel_x + padding, error_y, field_width, error_h}, error, small_font(),
                palette_.warning, align, TextVAlign::Top, rtl(), true, false, nullptr);
  }
  const int button_y = error_y + error_h + gap;
  Rect ok_rect;
  Rect cancel_rect;
  if (rtl()) {
    ok_rect = Rect{panel_x + padding, button_y, button_w, button_height};
    cancel_rect = Rect{panel_x + padding + button_w + gap, button_y, button_w, button_height};
  } else {
    const int start = panel_x + panel_width - padding - (button_w * 2 + gap);
    cancel_rect = Rect{start, button_y, button_w, button_height};
    ok_rect = Rect{start + button_w + gap, button_y, button_w, button_height};
  }
  // Tab order: the name box, Cancel, OK; focus starts in the name box.
  add_button("dialog.preset.cancel", cancel_rect, cancel_caption, false, true,
             [this] { close_dialog(); }, kDialogLayer);
  add_button("dialog.preset.ok", ok_rect, ok_caption, true, error.empty(), [this] { confirm_preset_name(); },
             kDialogLayer);
  if (focused_id_ != "dialog.preset.input" && focused_id_ != "dialog.preset.cancel" &&
      focused_id_ != "dialog.preset.ok") {
    focused_id_ = "dialog.preset.input";
  }
}

void SettingsUi::build_remove_preset_dialog(int client_width, int client_height) {
  scene_.fill_rect(Rect{0, 0, client_width, client_height}, palette_.scrim, nullptr);
  const std::string title = t("dialog.preset.delete.title");
  const std::string message = f("dialog.preset.delete.confirm", {remove_preset_name_});
  const std::string ok_caption = t("footer.ok");
  const std::string cancel_caption = t("footer.cancel");
  const int padding = p(22);
  const int gap = p(8);
  const int button_gap = p(10);
  const int button_height = p(34);
  const int ok_w = button_width_for(ok_caption, 92);
  const int cancel_w = button_width_for(cancel_caption, 92);
  const int total_buttons = ok_w + cancel_w + gap;
  int message_width = p(430);
  int panel_width = std::max(message_width, total_buttons) + padding * 2;
  panel_width = std::min(panel_width, std::max(p(240), client_width - p(24)));
  const int inner_width = std::max(p(120), panel_width - padding * 2);
  message_width = std::min(message_width, inner_width);
  const int title_h = std::max(1, measurer_.measure(title, body_strong_font(), dpi_, inner_width,
                                                    true).height);
  const int message_h = std::max(1, measurer_.measure(message, body_font(), dpi_, message_width,
                                                      true).height);
  const int panel_height =
      padding + title_h + p(8) + message_h + button_gap + button_height + padding;
  const int panel_x = (client_width - panel_width) / 2;
  const int panel_y = std::max(p(8), (client_height - panel_height) / 2);
  const Rect panel{panel_x, panel_y, panel_width, panel_height};
  scene_.fill_rounded(panel, static_cast<float>(p(10)), palette_.page, nullptr);
  scene_.stroke_rounded(panel, static_cast<float>(p(10)), palette_.divider,
                        static_cast<float>(std::max(1, p(1))), nullptr);
  const TextAlign align = rtl() ? TextAlign::Right : TextAlign::Left;
  scene_.text(Rect{panel_x + padding, panel_y + padding, inner_width, title_h}, title,
              body_strong_font(), palette_.text, align, TextVAlign::Top, rtl(), true, false,
              nullptr);
  const int message_y = panel_y + padding + title_h + p(8);
  scene_.text(Rect{panel_x + padding, message_y, message_width, message_h}, message, body_font(),
              palette_.text, align, TextVAlign::Top, rtl(), true, false, nullptr);
  const int button_y = message_y + message_h + button_gap;

  Rect ok_rect;
  Rect cancel_rect;
  if (rtl()) {
    ok_rect = Rect{panel_x + padding, button_y, ok_w, button_height};
    cancel_rect = Rect{panel_x + padding + ok_w + gap, button_y, cancel_w, button_height};
  } else {
    const int start = panel_x + panel_width - padding - total_buttons;
    cancel_rect = Rect{start, button_y, cancel_w, button_height};
    ok_rect = Rect{start + cancel_w + gap, button_y, ok_w, button_height};
  }
  // Tab order: Cancel then OK; focus starts on OK.
  add_button("dialog.confirm.cancel", cancel_rect, cancel_caption, false, true,
             [this] { close_dialog(); }, kDialogLayer);
  add_button("dialog.confirm.ok", ok_rect, ok_caption, true, true, [this] { confirm_remove_preset(); },
             kDialogLayer);
}

// ------------------------------------------------------------------ pages

void SettingsUi::add_page_header(const char* title_key, const char* description_key) {
  add_page_header_text(t(title_key), t(description_key));
}

void SettingsUi::add_page_header_text(const std::string& title, const std::string& description) {
  const TextAlign align = rtl() ? TextAlign::Right : TextAlign::Left;
  const FontStyle heading = heading_font();
  const int title_h = std::max(1, measurer_.measure(title, heading, dpi_, content_width_, true).height);
  scene_.text(Rect{content_x_, page_cursor_y_, content_width_, title_h}, title, heading,
              palette_.text, align, TextVAlign::Top, rtl(), true, false, active_clip_);
  page_cursor_y_ += title_h + p(14);
  const FontStyle small = small_font();
  const int desc_h =
      std::max(1, measurer_.measure(description, small, dpi_, content_width_, true).height);
  scene_.text(Rect{content_x_, page_cursor_y_, content_width_, desc_h}, description, small,
              palette_.muted, align, TextVAlign::Top, rtl(), true, false, active_clip_);
  page_cursor_y_ += desc_h + p(14);
}

SettingsUi::CardContext SettingsUi::begin_card() {
  CardContext card;
  card.x = content_x_;
  card.top = page_cursor_y_;
  card.width = content_width_;
  card.inner_x = content_x_ + kCardPaddingLeft;
  card.inner_width = std::max(1, content_width_ - kCardPaddingLeft - kCardPaddingRight);
  card.y = card.top + kCardPaddingTop;
  card.has_item = false;
  card.scene_start = scene_.command_count();
  return card;
}

void SettingsUi::end_card(CardContext& card) {
  const int height = (card.y - card.top) + kCardPaddingBottom;
  SceneCommand background;
  background.type = SceneCommandType::FillRoundedRect;
  background.rect = Rect{card.x, card.top, card.width, height};
  background.radius = static_cast<float>(kCardRadius);
  background.color = palette_.card;
  SceneCommand border;
  border.type = SceneCommandType::StrokeRoundedRect;
  border.rect = background.rect;
  border.radius = static_cast<float>(kCardRadius);
  border.color = palette_.divider;
  border.stroke_width = 1.0f;
  if (active_clip_ != nullptr) {
    background.clip_active = true;
    background.clip = *active_clip_;
    border.clip_active = true;
    border.clip = *active_clip_;
  }
  scene_.insert_commands(card.scene_start, {background, border});
  page_cursor_y_ = card.top + height + p(14);
}

int SettingsUi::place_item(CardContext& card, int item_height) {
  if (card.has_item) {
    card.y += kCardGap;
  }
  const int placed_y = card.y;
  card.y += item_height;
  card.has_item = true;
  return placed_y;
}

void SettingsUi::add_section_title(CardContext& card, const std::string& title) {
  const std::string upper = ascii_upper(title);
  const FontStyle font = section_heading_font();
  const int height = std::max(1, measurer_.measure(upper, font, dpi_, card.inner_width, true).height);
  const int y = place_item(card, height);
  scene_.text(Rect{card.inner_x, y, card.inner_width, height}, upper, font, palette_.accent,
              rtl() ? TextAlign::Right : TextAlign::Left, TextVAlign::Top, rtl(), true, false,
              active_clip_);
}

void SettingsUi::add_paragraph(CardContext& card, const std::string& text, bool warning) {
  const FontStyle font = small_font();
  const int height = std::max(1, measurer_.measure(text, font, dpi_, card.inner_width, true).height);
  const int y = place_item(card, height);
  scene_.text(Rect{card.inner_x, y, card.inner_width, height}, text, font,
              warning ? palette_.warning : palette_.muted,
              rtl() ? TextAlign::Right : TextAlign::Left, TextVAlign::Top, rtl(), true, false,
              active_clip_);
}

void SettingsUi::build_general_page() {
  {
    CardContext card = begin_card();
    add_section_title(card, t("clock.type"));
    const std::vector<std::string> display_captions = {t("clock.display.digital"),
                                                       t("clock.display.analog")};
    add_row_segmented(card, "clock.display", t("clock.display"), "", display_captions,
                      {"digital", "analog"}, static_cast<int>(edit_analog_.display), true,
                      [this](int index) {
                        edit_analog_.display = static_cast<cs::ClockDisplayMode>(
                            std::clamp(index, 0, 1));
                        changed();
                      });
    end_card(card);
  }

  if (edit_analog_.display == cs::ClockDisplayMode::Analog) {
    CardContext card = begin_card();
    add_section_title(card, t("clock.analog.title"));
    const std::vector<std::string> face_captions = {t("clock.analog.face.minimal"),
                                                    t("clock.analog.face.classic"),
                                                    t("clock.analog.face.luxury")};
    add_row_segmented(card, "clock.analog.face", t("clock.analog.face"), "", face_captions,
                      {"minimal", "classic", "luxury"}, static_cast<int>(edit_analog_.face), true,
                      [this](int index) {
                        edit_analog_.face = static_cast<cs::AnalogFaceDesign>(
                            std::clamp(index, 0, 2));
                        changed();
                      });
    const std::vector<std::string> number_captions = {t("clock.analog.numbers.none"),
                                                      t("clock.analog.numbers.four"),
                                                      t("clock.analog.numbers.twelve")};
    add_row_combo(card, "clock.analog.numbers", t("clock.analog.numbers"), "", number_captions,
                  static_cast<int>(edit_analog_.numbers), 16, true, [this](int index) {
                    edit_analog_.numbers = static_cast<cs::AnalogNumberMode>(
                        std::clamp(index, 0, 2));
                    changed();
                  });
    std::vector<int> sizes = {120, 160, 200, 220, 260, 320, 400};
    if (std::find(sizes.begin(), sizes.end(), edit_analog_.size_px) == sizes.end()) {
      sizes.push_back(std::clamp(edit_analog_.size_px, cs::kMinAnalogSize, cs::kMaxAnalogSize));
      std::sort(sizes.begin(), sizes.end());
    }
    std::vector<std::string> size_captions;
    int selected_size = 0;
    const formatting::NumeralSystem size_digits =
        language_ == Language::Persian ? formatting::NumeralSystem::Persian
                                       : formatting::NumeralSystem::Latin;
    for (int i = 0; i < static_cast<int>(sizes.size()); ++i) {
      size_captions.push_back(f("clock.analog.sizeOption",
                                {formatting::digits(sizes[static_cast<std::size_t>(i)], 0,
                                                    size_digits)}));
      if (sizes[static_cast<std::size_t>(i)] == edit_analog_.size_px) {
        selected_size = i;
      }
    }
    add_row_combo(card, "clock.analog.size", t("clock.analog.size"), "", size_captions,
                  selected_size, 16, true, [this, sizes](int index) {
                    if (index >= 0 && index < static_cast<int>(sizes.size())) {
                      edit_analog_.size_px = sizes[static_cast<std::size_t>(index)];
                      changed();
                    }
                  });
    const std::vector<std::string> second_captions = {t("clock.analog.secondHand.off"),
                                                      t("clock.analog.secondHand.on")};
    add_row_segmented(card, "clock.analog.secondHand", t("clock.analog.secondHand"), "",
                      second_captions, {"off", "on"}, edit_analog_.show_second_hand ? 1 : 0, true,
                      [this](int index) {
                        edit_analog_.show_second_hand = index == 1;
                        changed();
                      });
    const auto& accents = cs::analog_accent_colors();
    std::vector<std::string> accent_captions;
    const std::string current_accent =
        cs::normalize_analog_accent(edit_analog_.accent_color);
    int selected_accent = 0;
    for (int i = 0; i < static_cast<int>(accents.size()); ++i) {
      accent_captions.push_back(t(accents[static_cast<std::size_t>(i)].name_key));
      if (equals_ignore_ascii_case(cs::normalize_analog_accent(
                                       accents[static_cast<std::size_t>(i)].hex),
                                   current_accent)) {
        selected_accent = i;
      }
    }
    add_row_combo(card, "clock.analog.accent", t("clock.analog.accent"), "", accent_captions,
                  selected_accent, 16, true, [this, accents](int index) {
                    if (index >= 0 && index < static_cast<int>(accents.size())) {
                      edit_analog_.accent_color =
                          accents[static_cast<std::size_t>(index)].hex;
                      changed();
                    }
                  });
    end_card(card);
  }

  {
    CardContext card = begin_card();
    add_section_title(card, t("section.time"));
    const std::vector<std::string> digit_captions = {
        describe(formatting::NumeralSystem::Persian, language_),
        describe(formatting::NumeralSystem::Latin, language_)};
    add_row_segmented(card, "clock.digits", t("clock.digits"), "", digit_captions,
                      {"persian", "latin"},
                      edit_.clock.numerals == formatting::NumeralSystem::Persian ? 0 : 1, true,
                      [this](int index) {
                        edit_.clock.numerals = index == 0 ? formatting::NumeralSystem::Persian
                                                          : formatting::NumeralSystem::Latin;
                        changed();
                      });
    end_card(card);
  }

  CardContext clock_card = begin_card();
  add_section_title(clock_card, t("section.clock"));
  add_toggle_block(clock_card, "general.showClock", t("general.showClock"), "",
                   edit_.clock.show_clock, true, [this](bool value) {
                     edit_.clock.show_clock = value;
                     changed();
                   });
  end_card(clock_card);

  CardContext window_card = begin_card();
  add_section_title(window_card, t("section.window"));
  add_toggle_block(window_card, "general.alwaysOnTop", t("general.alwaysOnTop"),
                   t("general.alwaysOnTop.hint"), edit_.window.always_on_top, true,
                   [this](bool value) {
                     edit_.window.always_on_top = value;
                     changed();
                   });
  add_toggle_block(window_card, "general.raiseOverFullscreen", t("general.raiseOverFullscreen"),
                   t("general.raiseOverFullscreen.hint"), edit_.startup.raise_over_fullscreen,
                   edit_.window.always_on_top, [this](bool value) {
                     edit_.startup.raise_over_fullscreen = value;
                     changed();
                   });
  add_toggle_block(window_card, "general.clickThrough", t("general.clickThrough"),
                   t("general.clickThrough.hint"), edit_.window.click_through, true,
                   [this](bool value) {
                     edit_.window.click_through = value;
                     changed();
                   });
  add_toggle_block(window_card, "general.lockPosition", t("general.lockPosition"),
                   t("general.lockPosition.hint"), edit_.window.position_locked, true,
                   [this](bool value) {
                     edit_.window.position_locked = value;
                     changed();
                   });
  end_card(window_card);

  CardContext position_card = begin_card();
  add_section_title(position_card, t("section.position"));
  const std::string x_text = edit_.monitor.x.has_value()
                                 ? std::to_string(*edit_.monitor.x)
                                 : t("general.position.automatic");
  const std::string y_text = edit_.monitor.y.has_value()
                                 ? std::to_string(*edit_.monitor.y)
                                 : t("general.position.automatic");
  const std::string display_text = edit_.monitor.target_friendly_name.has_value() &&
                                           !edit_.monitor.target_friendly_name->empty()
                                       ? *edit_.monitor.target_friendly_name
                                       : t("general.position.lastDisplay");
  add_paragraph(position_card,
                f("general.position.remembered", {x_text, y_text, display_text}));
  add_action_row(position_card, "general.showClockNow", t("general.showClockNow"), true, [this] {
    if (callbacks_.reveal_clock_requested) {
      callbacks_.reveal_clock_requested();
    }
  });
  end_card(position_card);

  CardContext theme_card = begin_card();
  add_section_title(theme_card, t("section.settingsTheme"));
  add_row_combo(theme_card, "general.theme", t("general.theme"), t("general.theme.hint"),
                {t("theme.dark"), t("theme.light"), t("theme.system")},
                static_cast<int>(theme_), 16, true,
                [this](int index) { handle_theme_selected(index); });
  end_card(theme_card);
}

void SettingsUi::build_appearance_preview_card() {
  const bool is_rtl = rtl();
  const int card_x = content_x_;
  const int card_top = page_cursor_y_;
  const int card_width = content_width_;
  const int header_h = p(38);
  const int top_pad = p(6);
  const int bottom_pad = p(10);
  const int gap = p(8);
  const int inner_w = std::max(1, card_width - kCardPaddingLeft - kCardPaddingRight);
  const int inner_x = card_x + kCardPaddingLeft;
  const int area_w = std::min(p(440), inner_w);
  const int area_h = p(180);
  const bool expanded = appearance_preview_expanded_;
  const int card_height = top_pad + header_h + (expanded ? gap + area_h : 0) + bottom_pad;
  const float radius = static_cast<float>(kCardRadius);
  const Rect card_rect{card_x, card_top, card_width, card_height};
  scene_.fill_rounded(card_rect, radius, palette_.card, active_clip_);
  scene_.stroke_rounded(card_rect, radius, palette_.divider, 1.0f, active_clip_);

  const Rect header{inner_x, card_top + top_pad, inner_w, header_h};
  const std::string caption = t("appearance.preview.title");
  const int glyph_size = p(18);
  const int text_gap = p(8);
  const Rect text_rect =
      is_rtl ? Rect{header.x + glyph_size + text_gap, header.y,
                    std::max(0, header.width - glyph_size - text_gap), header.height}
             : Rect{header.x, header.y,
                    std::max(0, header.width - glyph_size - text_gap), header.height};
  const bool hovered = hover_id_ == "appearance.preview";
  const bool pressed = pressed_id_ == "appearance.preview";
  scene_.text(text_rect, caption, body_font(),
              (hovered || pressed) ? palette_.accent : palette_.text,
              is_rtl ? TextAlign::Right : TextAlign::Left, TextVAlign::Center, is_rtl, false, true,
              active_clip_);
  const std::uint32_t glyph = expanded ? 0xE70D : (is_rtl ? 0xE76B : 0xE76C);
  const int glyph_x = is_rtl ? header.x : header.right() - glyph_size;
  scene_.text(Rect{glyph_x, header.y, glyph_size, header.height}, utf8_codepoint(glyph),
              glyph_font(), palette_.muted, TextAlign::Center, TextVAlign::Center, false, false,
              false, active_clip_);
  if (focused_id_ == "appearance.preview") {
    draw_focus_ring("appearance.preview", metrics::button_focus_ring(header, dpi_),
                    palette_.focus_ring,
                    std::max(1.0f, radius - static_cast<float>(p(metrics::kFocusRingInset))));
  }
  add_hit("appearance.preview", header, true, true, kBaseLayer);
  add_action("appearance.preview",
             [this] { appearance_preview_expanded_ = !appearance_preview_expanded_; });
  add_accessible("appearance.preview", caption, AccessibleRole::Button, header, true, true);
  control_texts_["appearance.preview"] = caption;
  row_labels_["appearance.preview"] = caption;

  if (expanded) {
    const Rect area{card_x + (card_width - area_w) / 2, header.bottom() + gap, area_w, area_h};
    if (widget_preview_) {
      scene_.fill_rounded(area, static_cast<float>(p(8)), palette_.preview_backdrop,
                          active_clip_);
      scene_.stroke_rounded(area, static_cast<float>(p(8)), palette_.divider, 1.0f,
                            active_clip_);
      const double sw = static_cast<double>(widget_preview_->width);
      const double sh = static_cast<double>(widget_preview_->height);
      const double scale = std::min(static_cast<double>(area.width) / sw,
                                    static_cast<double>(area.height) / sh);
      const int dw = std::max(1, static_cast<int>(std::lround(sw * scale)));
      const int dh = std::max(1, static_cast<int>(std::lround(sh * scale)));
      const Rect dest{area.x + (area.width - dw) / 2, area.y + (area.height - dh) / 2, dw, dh};
      scene_.image(dest, widget_preview_, active_clip_);
    } else {
      draw_preview_card(area, active_clip_);
    }
  }
  page_cursor_y_ = card_top + card_height + p(14);
}

void SettingsUi::build_appearance_page() {
  build_appearance_preview_card();
  // Preset card.
  {
    CardContext card = begin_card();
    add_section_title(card, t("section.preset"));
    std::vector<std::string> preset_captions;
    preset_captions.reserve(edit_.presets.size());
    int selected = 0;
    for (int i = 0; i < static_cast<int>(edit_.presets.size()); ++i) {
      const cs::AppearancePreset& preset = edit_.presets[static_cast<std::size_t>(i)];
      preset_captions.push_back(preset_caption(preset.name));
      if (edit_.active_preset.has_value() &&
          equals_ignore_ascii_case(preset.name, *edit_.active_preset)) {
        selected = i;
      }
    }
    if (preset_captions.empty()) {
      preset_captions.push_back(preset_caption(std::string(cs::kClassicPresetName)));
    }
    add_row_combo(card, "appearance.preset", t("appearance.preset"), t("appearance.preset.hint"),
                  preset_captions, selected, 16, true, [this](int index) {
                    if (index >= 0 &&
                        index < static_cast<int>(edit_.presets.size())) {
                      cs::AppearancePreset preset = edit_.presets[static_cast<std::size_t>(index)];
                      preset.apply_to(edit_);
                      changed();
                    }
                  });
    struct PresetAction {
      const char* id;
      std::string caption;
      bool enabled;
      std::function<void()> action;
    };
    const cs::AppearancePreset* active = selected_preset();
    const bool custom_preset = active != nullptr && !active->is_built_in;
    std::vector<PresetAction> actions;
    actions.push_back({"appearance.preset.default", t("appearance.preset.default"), true,
                       [this] { reset_appearance_to_defaults(); }});
    actions.push_back({"appearance.preset.save", t("appearance.preset.save"), true, [this] {
                        open_preset_name_dialog(false, suggest_preset_name(), std::string());
                      }});
    actions.push_back({"appearance.preset.rename", t("appearance.preset.rename"), custom_preset,
                       [this] {
                         const cs::AppearancePreset* preset = selected_preset();
                         if (preset != nullptr && !preset->is_built_in) {
                           open_preset_name_dialog(true, preset->name, preset->name);
                         }
                       }});
    actions.push_back({"appearance.preset.delete", t("appearance.preset.delete"), custom_preset,
                       [this] { open_remove_preset_dialog(); }});
    const int action_gap = p(6);
    const int action_height = p(32);
    const int action_y = place_item(card, action_height + p(8));
    const int action_count = static_cast<int>(actions.size());
    std::vector<int> action_widths(static_cast<std::size_t>(action_count), p(44));
    int action_total = 0;
    for (int i = 0; i < action_count; ++i) {
      const int text_w = measurer_.measure(actions[static_cast<std::size_t>(i)].caption,
                                           body_font(), dpi_, 0, false)
                             .width;
      action_widths[static_cast<std::size_t>(i)] = std::max(p(44), text_w + p(16));
      action_total += action_widths[static_cast<std::size_t>(i)];
    }
    const int action_available =
        std::max(p(44), card.inner_width - action_gap * (action_count - 1));
    if (action_total <= action_available) {
      const int extra = action_available - action_total;
      for (int i = 0; i < action_count; ++i) {
        action_widths[static_cast<std::size_t>(i)] += extra / action_count;
        if (i < extra % action_count) {
          action_widths[static_cast<std::size_t>(i)] += 1;
        }
      }
    } else {
      int assigned = 0;
      for (int i = 0; i < action_count; ++i) {
        const int width = std::max(
            p(24), static_cast<int>((static_cast<long long>(action_available) *
                                     action_widths[static_cast<std::size_t>(i)]) /
                                    action_total));
        action_widths[static_cast<std::size_t>(i)] = width;
        assigned += width;
      }
      action_widths[static_cast<std::size_t>(action_count - 1)] +=
          std::max(0, action_available - assigned);
    }
    int cursor = rtl() ? card.inner_x + card.inner_width : card.inner_x;
    for (int i = 0; i < action_count; ++i) {
      const PresetAction& entry = actions[static_cast<std::size_t>(i)];
      const int width = action_widths[static_cast<std::size_t>(i)];
      Rect rect;
      if (rtl()) {
        cursor -= width;
        rect = Rect{cursor, action_y, width, action_height};
        cursor -= action_gap;
      } else {
        rect = Rect{cursor, action_y, width, action_height};
        cursor += width + action_gap;
      }
      add_button(entry.id, rect, entry.caption, false, entry.enabled, entry.action);
    }
    end_card(card);
  }

  // Single text card with the Clock / Persian / Gregorian section switch.
  {
    CardContext card = begin_card();
    add_section_title(card, t("appearance.text"));
    const std::vector<std::string> section_captions = {
        t("appearance.text.clock"), t("appearance.text.persian"), t("appearance.text.gregorian")};
    add_row_segmented(card, "appearance.text.section", t("appearance.text.section"), "",
                      section_captions, {"clock", "persian", "gregorian"},
                      static_cast<int>(appearance_text_section_), true, [this](int index) {
                        appearance_text_section_ = static_cast<AppearanceTextSection>(
                            std::clamp(index, 0, 2));
                      });
    switch (appearance_text_section_) {
      case AppearanceTextSection::Persian:
        add_row_font(card, "appearance.persian.font", t("typography.persianFont"),
                     edit_.dates.persian.font_family, true, [this](const std::string& family) {
                       edit_.dates.persian.font_family = family;
                     });
        add_row_slider(card, "appearance.persian.size", t("typography.persianSize"), "",
                       cs::kMinFontSize, cs::kMaxFontSize, edit_.dates.persian.font_size, " px",
                       true, [this](double value) {
                         edit_.dates.persian.font_size = static_cast<double>(round_px(value));
                       });
        add_row_weight(card, "appearance.persian.weight", t("typography.persianWeight"),
                       edit_.dates.persian.font_weight, true,
                       [this](int weight) { edit_.dates.persian.font_weight = weight; });
        add_row_color(card, "appearance.persian.colour", t("typography.persianColour"),
                      edit_.dates.persian.color, true);
        break;
      case AppearanceTextSection::Gregorian:
        add_row_font(card, "appearance.gregorian.font", t("typography.gregorianFont"),
                     edit_.dates.gregorian.font_family, true, [this](const std::string& family) {
                       edit_.dates.gregorian.font_family = family;
                     });
        add_row_slider(card, "appearance.gregorian.size", t("typography.gregorianSize"), "",
                       cs::kMinFontSize, cs::kMaxFontSize, edit_.dates.gregorian.font_size, " px",
                       true, [this](double value) {
                         edit_.dates.gregorian.font_size = static_cast<double>(round_px(value));
                       });
        add_row_weight(card, "appearance.gregorian.weight", t("typography.gregorianWeight"),
                       edit_.dates.gregorian.font_weight, true,
                       [this](int weight) { edit_.dates.gregorian.font_weight = weight; });
        add_row_color(card, "appearance.gregorian.colour", t("typography.gregorianColour"),
                      edit_.dates.gregorian.color, true);
        break;
      case AppearanceTextSection::Clock:
      default:
        add_row_font(card, "appearance.clock.font", t("typography.clockFont"),
                     edit_.clock.font_family, true, [this](const std::string& family) {
                       edit_.clock.font_family = family;
                     });
        add_row_slider(card, "appearance.clock.size", t("typography.clockSize"), "",
                       cs::kMinFontSize, cs::kMaxFontSize, edit_.clock.font_size, " px", true,
                       [this](double value) {
                         edit_.clock.font_size = static_cast<double>(round_px(value));
                       });
        add_row_weight(card, "appearance.clock.weight", t("typography.clockWeight"),
                       edit_.clock.font_weight, true,
                       [this](int weight) { edit_.clock.font_weight = weight; });
        add_row_color(card, "appearance.clock.colour", t("typography.clockColour"),
                      edit_.clock.color, true);
        {
          std::vector<std::string> alignment_captions;
          for (const cs::TextAlignment value :
               {cs::TextAlignment::Left, cs::TextAlignment::Center, cs::TextAlignment::Right}) {
            alignment_captions.push_back(describe(value, language_));
          }
          add_row_radio_group(card, "appearance.clock.alignment", t("typography.clockAlignment"),
                              t("typography.clockAlignment.hint"), alignment_captions,
                              {"left", "center", "right"}, static_cast<int>(edit_.clock.alignment),
                              true, [this](int index) {
                                edit_.clock.alignment = static_cast<cs::TextAlignment>(index);
                              });
        }
        break;
    }
    end_card(card);
  }

  // Background card.
  {
    CardContext card = begin_card();
    add_section_title(card, t("section.background"));
    const cs::BackgroundMode mode = edit_.appearance.background_mode;
    std::vector<std::string> mode_captions;
    for (const cs::BackgroundMode value :
         {cs::BackgroundMode::Transparent, cs::BackgroundMode::Solid,
          cs::BackgroundMode::SemiTransparent}) {
      mode_captions.push_back(describe(value, language_));
    }
    add_row_segmented(card, "appearance.background.mode", t("background.mode"),
                      t("background.mode.hint"), mode_captions,
                      {"transparent", "solid", "semiTransparent"}, static_cast<int>(mode), true,
                      [this](int index) {
                        edit_.appearance.background_mode = static_cast<cs::BackgroundMode>(index);
                        changed();
                      });
    add_row_color(card, "appearance.background.colour", t("background.colour"),
                  edit_.appearance.background_color, mode != cs::BackgroundMode::Transparent);
    add_row_slider(card, "appearance.background.opacity", t("background.opacity"),
                   t("background.opacity.hint"), cs::kMinBackgroundOpacity,
                   cs::kMaxBackgroundOpacity, edit_.appearance.background_opacity, "%",
                   mode == cs::BackgroundMode::SemiTransparent, [this](double value) {
                     edit_.appearance.background_opacity = round_px(value);
                   });
    add_row_slider(card, "appearance.background.windowOpacity", t("background.windowOpacity"),
                   t("background.windowOpacity.hint"), cs::kMinWindowOpacity,
                   cs::kMaxWindowOpacity, edit_.appearance.window_opacity, "%", true,
                   [this](double value) { edit_.appearance.window_opacity = round_px(value); });
    add_toggle_block(card, "appearance.background.fixedSize", t("background.fixedSize"),
                     t("background.fixedSize.hint"), edit_.appearance.fixed_size, true,
                     [this](bool value) {
                       edit_.appearance.fixed_size = value;
                       changed();
                     });
    end_card(card);
  }

  add_disclosure_row("appearance.advanced", t("appearance.advanced"),
                     appearance_advanced_expanded_, [this] {
                       appearance_advanced_expanded_ = !appearance_advanced_expanded_;
                     });

  if (!appearance_advanced_expanded_) {
    return;
  }

  // Layout card.
  {
    CardContext card = begin_card();
    add_section_title(card, t("section.layout"));
    add_row_slider(card, "appearance.layout.padding", t("layout.padding"),
                   t("layout.padding.hint"), cs::kMinPadding, cs::kMaxPadding,
                   edit_.appearance.padding, " px", true,
                   [this](double value) { edit_.appearance.padding = round_px(value); });
    add_row_slider(card, "appearance.layout.lineSpacing", t("layout.lineSpacing"),
                   t("layout.lineSpacing.hint"), cs::kMinLineGap, cs::kMaxLineGap,
                   edit_.appearance.line_gap, " px", true, [this](double value) {
                     edit_.appearance.line_gap = static_cast<double>(round_px(value));
                   });
    add_row_slider(card, "appearance.layout.cornerRadius", t("layout.cornerRadius"),
                   t("layout.cornerRadius.hint"), cs::kMinCornerRadius, cs::kMaxCornerRadius,
                   edit_.appearance.corner_radius, " px", true,
                   [this](double value) { edit_.appearance.corner_radius = round_px(value); });
    add_check_block(card, "appearance.layout.showBorder", t("layout.showBorder"),
                    edit_.appearance.show_border, true, [this](bool value) {
                      edit_.appearance.show_border = value;
                      changed();
                    });
    add_row_color(card, "appearance.layout.border.colour", t("layout.borderColour"),
                  edit_.appearance.border_color, edit_.appearance.show_border);
    std::vector<std::string> style_captions;
    for (const cs::TextStyle value :
         {cs::TextStyle::Normal, cs::TextStyle::Outline, cs::TextStyle::Shadow}) {
      style_captions.push_back(describe(value, language_));
    }
    add_row_radio_group(card, "appearance.layout.textStyle", t("layout.textStyle"),
                        t("layout.textStyle.hint"), style_captions,
                        {"normal", "outline", "shadow"}, static_cast<int>(edit_.appearance.text_style),
                        true, [this](int index) {
                          edit_.appearance.text_style = static_cast<cs::TextStyle>(index);
                        });
    end_card(card);
  }

  // Shadows card.
  {
    CardContext card = begin_card();
    add_section_title(card, t("section.shadows"));
    add_paragraph(card, t("shadows.paragraph"));
    add_row_slider(card, "appearance.shadows.textOpacity", t("shadows.textOpacity"),
                   t("shadows.textOpacity.hint"), cs::kMinShadowOpacity, cs::kMaxShadowOpacity,
                   edit_.appearance.shadow_opacity, "%", true,
                   [this](double value) { edit_.appearance.shadow_opacity = round_px(value); });
    add_row_slider(card, "appearance.shadows.card", t("shadows.card"), t("shadows.card.hint"),
                   cs::kMinCardShadow, cs::kMaxCardShadow, edit_.appearance.card_shadow, "%", true,
                   [this](double value) { edit_.appearance.card_shadow = round_px(value); });
    end_card(card);
  }
}

// --------------------------------------------------------------- controls

void SettingsUi::add_hit(const std::string& id, const Rect& bounds, bool enabled, bool focusable,
                         int layer) {
  bounds_[id] = bounds;
  if (focusable && enabled && layer == focus_layer_) {
    focusables_.push_back(id);
  }
  Rect hit_bounds = active_clip_ != nullptr && layer == kBaseLayer ? intersect_rect(bounds, *active_clip_)
                                                                  : bounds;
  if (!hit_bounds.empty()) {
    hits_.push_back(Hit{id, hit_bounds, enabled, focusable, layer});
  }
}

void SettingsUi::add_action(const std::string& id, std::function<void()> action) {
  actions_[id] = std::move(action);
}

void SettingsUi::add_accessible(const std::string& id, const std::string& name, AccessibleRole role,
                                const Rect& bounds, bool enabled, bool focusable) {
  AccessibleItem item;
  item.id = id;
  item.name = name;
  item.role = role;
  item.bounds = bounds;
  item.enabled = enabled;
  item.focusable = focusable;
  item.focused = id == focused_id_;
  accessibles_.push_back(std::move(item));
}

void SettingsUi::draw_focus_ring(const std::string& id, const Rect& outer, std::uint32_t color,
                                 float radius) {
  if (focused_id_ != id || outer.width <= 2 || outer.height <= 2) {
    return;
  }
  scene_.stroke_rounded(outer, radius, color,
                        static_cast<float>(std::max(1, p(metrics::kFocusRingWidth))), active_clip_);
}

void SettingsUi::add_button(const std::string& id, const Rect& rect, const std::string& caption,
                            bool primary, bool enabled, std::function<void()> action, int layer) {
  const bool hovered = enabled && hover_id_ == id;
  const bool pressed = enabled && pressed_id_ == id;
  std::uint32_t fill = palette_.field;
  std::uint32_t border = palette_.control_border;
  std::uint32_t text_color = palette_.text;
  std::uint32_t focus_color = palette_.focus_ring;
  if (!enabled) {
    fill = palette_.disabled_fill;
    border = palette_.disabled_border;
    text_color = palette_.disabled_text;
  } else if (primary) {
    fill = pressed ? palette_.accent_fill_pressed
                   : hovered ? palette_.accent_fill_hover : palette_.accent_fill;
    border = fill;
    text_color = palette_.on_accent;
    focus_color = palette_.focus_ring_on_primary;
  } else {
    fill = pressed ? palette_.field_pressed : hovered ? palette_.field_hover : palette_.field;
    border = hovered && !pressed ? palette_.control_border_hover : palette_.control_border;
  }
  const float radius = static_cast<float>(p(metrics::kButtonRadius));
  const int edge = std::max(1, p(1));
  scene_.fill_rounded(rect, radius, border, active_clip_);
  scene_.fill_rounded(inset_rect(rect, edge, edge),
                      std::max(1.0f, radius - static_cast<float>(edge)), fill, active_clip_);
  scene_.text(rect, caption, body_font(), text_color, TextAlign::Center, TextVAlign::Center, rtl(),
              false, true, active_clip_);
  if (enabled) {
    draw_focus_ring(id, metrics::button_focus_ring(rect, dpi_), focus_color,
                    std::max(1.0f, radius - static_cast<float>(p(metrics::kFocusRingInset))));
  }
  add_hit(id, rect, enabled, true, layer);
  add_accessible(id, caption, AccessibleRole::Button, rect, enabled, true);
  add_action(id, std::move(action));
  control_texts_[id] = caption;
  row_labels_[id] = caption;
}

void SettingsUi::add_icon_button(const std::string& id, const Rect& rect, std::uint32_t glyph,
                                 const std::string& accessible_name, bool enabled,
                                 std::function<void()> action) {
  const bool hovered = enabled && hover_id_ == id;
  const bool pressed = enabled && pressed_id_ == id;
  std::uint32_t fill = palette_.field;
  std::uint32_t border = palette_.control_border;
  std::uint32_t text_color = palette_.text;
  if (!enabled) {
    fill = palette_.disabled_fill;
    border = palette_.disabled_border;
    text_color = palette_.disabled_text;
  } else if (pressed) {
    fill = palette_.field_pressed;
    border = palette_.control_border_hover;
  } else if (hovered) {
    fill = palette_.field_hover;
    border = palette_.control_border_hover;
  }
  const float radius = static_cast<float>(p(metrics::kButtonRadius));
  const int edge = std::max(1, p(1));
  scene_.fill_rounded(rect, radius, border, active_clip_);
  scene_.fill_rounded(inset_rect(rect, edge, edge), std::max(1.0f, radius - static_cast<float>(edge)),
                      fill, active_clip_);
  scene_.text(rect, utf8_codepoint(glyph), glyph_font(), text_color, TextAlign::Center,
              TextVAlign::Center, false, false, false, active_clip_);
  if (enabled) {
    draw_focus_ring(id, metrics::button_focus_ring(rect, dpi_), palette_.focus_ring,
                    std::max(1.0f, radius - static_cast<float>(p(metrics::kFocusRingInset))));
  }
  add_hit(id, rect, enabled, true, kBaseLayer);
  add_accessible(id, accessible_name, AccessibleRole::Button, rect, enabled, true);
  add_action(id, std::move(action));
  control_texts_[id] = accessible_name;
  row_labels_[id] = accessible_name;
}

void SettingsUi::add_action_row(CardContext& card, const std::string& id,
                                const std::string& caption, bool enabled,
                                std::function<void()> action) {
  int width = button_width_for(caption, 170);
  width = std::min(width, std::max(p(40), card.inner_width));
  const int height = p(metrics::kButtonHeight);
  const int row_height = height + p(4);
  const int y = place_item(card, row_height);
  const int x = card.inner_x + (rtl() ? std::max(0, card.inner_width - width) : 0);
  add_button(id, Rect{x, y, width, height}, caption, false, enabled, std::move(action));
}

void SettingsUi::draw_row_label(const std::string& label, const std::string& hint, int x, int y,
                                int width, bool enabled, int& out_label_height,
                                int& out_hint_height) {
  const FontStyle label_font = body_font();
  const FontStyle hint_font = small_font();
  out_label_height = std::max(1, measurer_.measure(label, label_font, dpi_, width, true).height);
  out_hint_height =
      hint.empty() ? 0 : std::max(1, measurer_.measure(hint, hint_font, dpi_, width, true).height);
  const TextAlign align = rtl() ? TextAlign::Right : TextAlign::Left;
  scene_.text(Rect{x, y, width, out_label_height}, label, label_font,
              enabled ? palette_.text : palette_.disabled_text, align, TextVAlign::Top, rtl(), true,
              false, active_clip_);
  if (!hint.empty()) {
    scene_.text(Rect{x, y + out_label_height + p(2), width, out_hint_height}, hint, hint_font,
                enabled ? palette_.muted : palette_.disabled_text, align, TextVAlign::Top, rtl(),
                true, false, active_clip_);
  }
}

void SettingsUi::add_row_toggle_control(const std::string& id, const Rect& rect,
                                        const std::string& caption, bool on, bool enabled,
                                        std::function<void(bool)> on_change) {
  const bool hovered = enabled && hover_id_ == id;
  const bool pressed = enabled && pressed_id_ == id;
  Rect pill = metrics::toggle_pill(rect.width, rect.height, dpi_, rtl());
  pill.x += rect.x;
  pill.y += rect.y;
  const Rect knob = metrics::toggle_knob(pill, on, dpi_, rtl());
  std::uint32_t fill = palette_.field;
  std::uint32_t border = palette_.control_border;
  std::uint32_t knob_color = palette_.text;
  if (!enabled) {
    fill = palette_.disabled_fill;
    border = palette_.disabled_border;
    knob_color = palette_.disabled_text;
  } else if (on) {
    fill = pressed ? palette_.accent_fill_pressed
                   : hovered ? palette_.accent_fill_hover : palette_.accent_fill;
    border = fill;
    knob_color = palette_.on_accent;
  } else {
    fill = pressed ? palette_.field_pressed : hovered ? palette_.field_hover : palette_.field;
    border = (hovered || pressed) ? palette_.control_border_hover : palette_.control_border;
    knob_color = palette_.text;
  }
  const float radius = static_cast<float>(std::max(1, pill.height / 2));
  scene_.fill_rounded(pill, radius, fill, active_clip_);
  scene_.stroke_rounded(pill, radius, border,
                        static_cast<float>(std::max(1, p(metrics::kIndicatorBorderWidth))),
                        active_clip_);
  scene_.fill_rounded(knob, static_cast<float>(std::max(1, knob.height / 2)), knob_color,
                      active_clip_);
  Rect caption_rect = metrics::toggle_text(rect.width, rect.height, dpi_, rtl());
  caption_rect.x += rect.x;
  caption_rect.y += rect.y;
  scene_.text(caption_rect, caption, body_font(), enabled ? palette_.text : palette_.disabled_text,
              rtl() ? TextAlign::Right : TextAlign::Left, TextVAlign::Center, rtl(), false, true,
              active_clip_);
  if (enabled) {
    draw_focus_ring(id, metrics::focus_ring(pill, dpi_),
                    on ? palette_.focus_ring_on_primary : palette_.focus_ring,
                    radius + static_cast<float>(p(metrics::kFocusRingInset)));
  }
  add_hit(id, rect, enabled, true, kBaseLayer);
  add_accessible(id, caption, AccessibleRole::CheckBox, rect, enabled, true);
  accessibles_.back().togglable = true;
  accessibles_.back().toggle_on = on;
  add_action(id, [on, on_change = std::move(on_change)] {
    if (on_change) {
      on_change(!on);
    }
  });
  row_labels_[id] = caption;
}

void SettingsUi::add_toggle_block(CardContext& card, const std::string& id,
                                  const std::string& caption, const std::string& hint, bool value,
                                  bool enabled, std::function<void(bool)> on_change) {
  const int width = std::max(p(200), card.inner_width);
  const int control_height = p(metrics::kRowHeight);
  const metrics::CheckHintPlacement hint_place = metrics::check_hint(dpi_, width, rtl());
  const int hint_h =
      hint.empty() ? 0 : std::max(1, measurer_.measure(hint, small_font(), dpi_, hint_place.width,
                                                       true).height);
  const int block_height = control_height + (hint_h > 0 ? p(2) + hint_h : 0) + p(8);
  const int y = place_item(card, block_height);
  add_row_toggle_control(id, Rect{card.inner_x, y, width, control_height}, caption, value, enabled,
                         std::move(on_change));
  if (!hint.empty()) {
    scene_.text(Rect{card.inner_x + hint_place.x, y + control_height + p(2), hint_place.width,
                     hint_h},
                hint, small_font(), enabled ? palette_.muted : palette_.disabled_text,
                rtl() ? TextAlign::Right : TextAlign::Left, TextVAlign::Top, rtl(), true, false,
                active_clip_);
  }
}

void SettingsUi::add_control_checkbox(const std::string& id, const Rect& rect,
                                      const std::string& caption, bool checked, bool enabled,
                                      std::function<void(bool)> on_change) {
  const bool hovered = enabled && hover_id_ == id;
  const bool pressed = enabled && pressed_id_ == id;
  Rect box = metrics::indicator(rect.width, rect.height, dpi_, rtl());
  box.x += rect.x;
  box.y += rect.y;
  std::uint32_t fill = palette_.field;
  std::uint32_t border = palette_.control_border;
  std::uint32_t tick_color = palette_.on_accent;
  if (!enabled) {
    fill = palette_.disabled_fill;
    border = palette_.disabled_border;
    tick_color = palette_.disabled_text;
  } else if (checked) {
    fill = pressed ? palette_.accent_fill_pressed
                   : hovered ? palette_.accent_fill_hover : palette_.accent_fill;
    border = fill;
    tick_color = palette_.on_accent;
  } else {
    fill = pressed ? palette_.field_pressed : hovered ? palette_.field_hover : palette_.field;
    border = (hovered || pressed) ? palette_.control_border_hover : palette_.control_border;
  }
  const float radius = static_cast<float>(p(metrics::kIndicatorRadius));
  scene_.fill_rounded(box, radius, fill, active_clip_);
  scene_.stroke_rounded(box, radius, border,
                        static_cast<float>(std::max(1, p(metrics::kIndicatorBorderWidth))),
                        active_clip_);
  if (checked) {
    metrics::Point tick[3];
    metrics::check_tick(box, dpi_, tick);
    const ScenePoint points[3] = {ScenePoint{static_cast<float>(tick[0].x),
                                             static_cast<float>(tick[0].y)},
                                  ScenePoint{static_cast<float>(tick[1].x),
                                             static_cast<float>(tick[1].y)},
                                  ScenePoint{static_cast<float>(tick[2].x),
                                             static_cast<float>(tick[2].y)}};
    scene_.polyline(points, 3, static_cast<float>(std::max(1, p(metrics::kTickWidth))), tick_color,
                    active_clip_);
  }
  Rect caption_rect = metrics::caption_text(rect.width, rect.height, dpi_, rtl());
  caption_rect.x += rect.x;
  caption_rect.y += rect.y;
  scene_.text(caption_rect, caption, body_font(),
              enabled ? palette_.text : palette_.disabled_text,
              rtl() ? TextAlign::Right : TextAlign::Left, TextVAlign::Center, rtl(), false, true,
              active_clip_);
  if (enabled) {
    draw_focus_ring(id, metrics::focus_ring(box, dpi_),
                    checked ? palette_.focus_ring_on_primary : palette_.focus_ring,
                    static_cast<float>(p(metrics::kIndicatorRadius) + p(metrics::kFocusRingInset)));
  }
  add_hit(id, rect, enabled, true, kBaseLayer);
  add_accessible(id, caption, AccessibleRole::CheckBox, rect, enabled, true);
  accessibles_.back().togglable = true;
  accessibles_.back().toggle_on = checked;
  add_action(id, [checked, on_change = std::move(on_change)] {
    if (on_change) {
      on_change(!checked);
    }
  });
  row_labels_[id] = caption;
}

void SettingsUi::add_check_block(CardContext& card, const std::string& id,
                                 const std::string& caption, bool value, bool enabled,
                                 std::function<void(bool)> on_change) {
  const int width = std::max(p(200), card.inner_width);
  const int control_height = p(metrics::kRowHeight);
  const int block_height = control_height + p(8);
  const int y = place_item(card, block_height);
  add_control_checkbox(id, Rect{card.inner_x, y, width, control_height}, caption, value, enabled,
                       std::move(on_change));
}

void SettingsUi::add_slider_control(const std::string& id, const Rect& rect,
                                    const std::string& accessible_name, double minimum,
                                    double maximum, double value, const std::string& suffix,
                                    bool enabled, std::function<void(double)> setter) {
  const metrics::SliderPlacement placement = metrics::slider(dpi_, rtl());
  const Rect track{rect.x + placement.track_x, rect.y, placement.track_width,
                   p(metrics::kSliderTrackHeight)};
  const Rect readout{rect.x + placement.readout_x, rect.y + p(metrics::kSliderReadoutOffsetY),
                     placement.readout_width, p(metrics::kSliderReadoutHeight)};
  const double range = maximum - minimum;
  const double fraction = range > 0 ? std::clamp((value - minimum) / range, 0.0, 1.0) : 0.0;
  const int thumb_d = p(18);
  const int groove_h = p(4);
  const int center_y = track.y + track.height / 2;
  const int left = track.x + thumb_d / 2;
  const int right = std::max(left, track.right() - thumb_d / 2);
  const int thumb_x = left + round_px(fraction * static_cast<double>(right - left));
  const std::uint32_t groove_color =
      enabled ? palette_.control_border : palette_.disabled_border;
  const std::uint32_t fill_color = enabled ? palette_.accent_fill : palette_.disabled_border;
  const Rect groove{track.x + thumb_d / 2, center_y - groove_h / 2,
                    std::max(1, track.width - thumb_d), groove_h};
  scene_.fill_rounded(groove, static_cast<float>(groove_h) / 2.0f, groove_color, active_clip_);
  if (thumb_x > groove.x) {
    const Rect filled{groove.x, groove.y, thumb_x - groove.x, groove.height};
    scene_.fill_rounded(filled, static_cast<float>(groove_h) / 2.0f, fill_color, active_clip_);
  }
  const Rect thumb{thumb_x - thumb_d / 2, center_y - thumb_d / 2, thumb_d, thumb_d};
  scene_.fill_rounded(thumb, static_cast<float>(thumb_d) / 2.0f,
                      enabled ? palette_.field : palette_.disabled_fill, active_clip_);
  scene_.stroke_rounded(thumb, static_cast<float>(thumb_d) / 2.0f,
                        enabled ? (hover_id_ == id || focused_id_ == id ? palette_.accent
                                                                        : palette_.accent_fill)
                                : palette_.disabled_border,
                        static_cast<float>(std::max(1, p(2))), active_clip_);
  const std::string readout_text =
      std::to_string(static_cast<long long>(std::nearbyint(value))) + suffix;
  scene_.text(readout, readout_text, small_font(),
              enabled ? palette_.muted : palette_.disabled_text,
              rtl() ? TextAlign::Left : TextAlign::Right, TextVAlign::Center, false, false, true,
              active_clip_);
  if (enabled) {
    draw_focus_ring(id, track, palette_.focus_ring, static_cast<float>(p(6)));
  }
  add_hit(id, track, enabled, true, kBaseLayer);
  add_accessible(id, accessible_name, AccessibleRole::Slider, track, enabled, true);
  {
    AccessibleItem& accessible = accessibles_.back();
    accessible.range_supported = true;
    accessible.range_min = minimum;
    accessible.range_max = maximum;
    accessible.range_value = value;
    accessible.range_small_change = 1.0;
    accessible.range_large_change = std::max(1.0, std::round((maximum - minimum) / 10.0));
    accessible.range_read_only = !enabled;
  }
  auto info = std::make_shared<SliderInfo>();
  info->track = track;
  info->minimum = minimum;
  info->maximum = maximum;
  info->value = value;
  info->integral = true;
  info->enabled = enabled;
  info->setter = std::move(setter);
  sliders_[id] = std::move(info);
  row_labels_[id] = accessible_name;
  control_texts_[id] = readout_text;
}

void SettingsUi::add_row_slider(CardContext& card, const std::string& id,
                                const std::string& label, const std::string& hint, double minimum,
                                double maximum, double value, const std::string& suffix,
                                bool enabled, std::function<void(double)> setter) {
  const int inner = std::max(p(metrics::kMinRowWidth), card.inner_width);
  const metrics::RowPlacement place = metrics::row(dpi_, inner, p(300), rtl());
  const int control_height = p(34);
  const int label_h = std::max(1, measurer_.measure(label, body_font(), dpi_, place.label_width,
                                                    true).height);
  const int hint_h =
      hint.empty() ? 0
                   : std::max(1, measurer_.measure(hint, small_font(), dpi_, place.label_width,
                                                   true).height);
  const int text_h = label_h + (hint_h > 0 ? p(2) + hint_h : 0);
  const int row_height = std::max(std::max(control_height, text_h), p(24)) + p(8);
  const int y = place_item(card, row_height);
  int drawn_label = 0;
  int drawn_hint = 0;
  draw_row_label(label, hint, card.inner_x + place.label_x, y, place.label_width, enabled,
                 drawn_label, drawn_hint);
  const Rect control_rect{card.inner_x + place.control_x, y, place.control_width, control_height};
  add_slider_control(id, control_rect, label, minimum, maximum, value, suffix, enabled,
                     std::move(setter));
}

void SettingsUi::add_combo_control(const std::string& id, const Rect& rect,
                                   const std::string& accessible_name,
                                   const std::vector<std::string>& options, int selected_index,
                                   int max_visible, bool enabled,
                                   std::function<void(int)> on_select, bool preview_fonts) {
  const int count = static_cast<int>(options.size());
  const int selected = count > 0 ? std::clamp(selected_index, 0, count - 1) : 0;
  const std::string caption = count > 0 ? options[static_cast<std::size_t>(selected)] : std::string();
  const bool hovered = enabled && hover_id_ == id;
  const bool is_open = open_combo_id_ == id;
  const float radius = static_cast<float>(p(metrics::kButtonRadius));
  scene_.fill_rounded(rect, radius, enabled ? palette_.field : palette_.disabled_fill, active_clip_);
  scene_.stroke_rounded(rect, radius,
                        !enabled ? palette_.disabled_border
                                 : (hovered || is_open ? palette_.control_border_hover
                                                       : palette_.control_border),
                        static_cast<float>(std::max(1, p(1))), active_clip_);
  const int chevron_w = p(26);
  const int lead = rtl() ? chevron_w + p(2) : p(8);
  const int tail = rtl() ? p(8) : chevron_w + p(2);
  const Rect caption_rect{rect.x + lead, rect.y, std::max(0, rect.width - lead - tail),
                          rect.height};
  scene_.text(caption_rect, caption, body_font(),
              enabled ? palette_.text : palette_.disabled_text,
              rtl() ? TextAlign::Right : TextAlign::Left, TextVAlign::Center, rtl(), false, true,
              active_clip_);
  const Rect chevron_rect{rtl() ? rect.x + p(2) : rect.right() - chevron_w - p(2), rect.y,
                          chevron_w, rect.height};
  scene_.text(chevron_rect, utf8_codepoint(0xE70D), glyph_font(),
              enabled ? palette_.muted : palette_.disabled_text, TextAlign::Center,
              TextVAlign::Center, false, false, false, active_clip_);
  if (enabled) {
    draw_focus_ring(id, metrics::button_focus_ring(rect, dpi_), palette_.focus_ring,
                    std::max(1.0f, radius - static_cast<float>(p(metrics::kFocusRingInset))));
  }
  add_hit(id, rect, enabled, true, kBaseLayer);
  add_accessible(id, accessible_name, AccessibleRole::ComboBox, rect, enabled, true);
  ComboInfo info;
  info.options = options;
  info.selected_index = selected;
  info.max_visible = max_visible;
  info.preview_fonts = preview_fonts;
  info.on_select = std::move(on_select);
  combos_[id] = info;
  add_action(id, [this, id] {
    if (open_combo_id_ == id) {
      close_combo();
    } else {
      open_combo(id);
    }
  });
  control_texts_[id] = caption;
  row_labels_[id] = accessible_name;
  if (is_open) {
    combo_matched_ = true;
    open_combo_rect_ = rect;
    if (open_combo_needs_init_) {
      open_combo_info_ = info;
      combo_highlight_ = selected;
      combo_scroll_ = 0;
      open_combo_needs_init_ = false;
    } else {
      open_combo_info_.options = info.options;
      open_combo_info_.selected_index = selected;
      open_combo_info_.max_visible = info.max_visible;
      open_combo_info_.preview_fonts = info.preview_fonts;
      open_combo_info_.on_select = info.on_select;
    }
  }
}

void SettingsUi::add_row_combo(CardContext& card, const std::string& id,
                               const std::string& label, const std::string& hint,
                               const std::vector<std::string>& options, int selected_index,
                               int max_visible, bool enabled, std::function<void(int)> on_select,
                               bool preview_fonts) {
  const int inner = std::max(p(metrics::kMinRowWidth), card.inner_width);
  int widest_option = 0;
  for (const std::string& option : options) {
    widest_option =
        std::max(widest_option, measurer_.measure(option, body_font(), dpi_, 0, false).width);
  }
  const int requested_width =
      std::max(p(190), widest_option + p(metrics::kComboDropDownExtra) + p(20));
  const int gap = p(metrics::kRowGap);
  const int label_natural =
      measurer_.measure(label, body_font(), dpi_, 0, false).width;
  const int label_preferred =
      std::clamp(label_natural, p(44), std::max(p(44), inner / 2));
  const int max_control_width =
      std::max(p(metrics::kMinControlWidth), inner - gap - label_preferred);
  const int control_width = std::min(requested_width, max_control_width);
  const int label_width = std::max(p(44), inner - control_width - gap);
  metrics::RowPlacement place;
  place.label_width = label_width;
  place.control_width = control_width;
  place.label_x = rtl() ? control_width + gap : 0;
  place.control_x = rtl() ? 0 : label_width + gap;
  const int control_height = combo_control_height();
  const int label_h = std::max(1, measurer_.measure(label, body_font(), dpi_, place.label_width,
                                                    true).height);
  const int hint_h =
      hint.empty() ? 0
                   : std::max(1, measurer_.measure(hint, small_font(), dpi_, place.label_width,
                                                   true).height);
  const int text_h = label_h + (hint_h > 0 ? p(2) + hint_h : 0);
  const int row_height = std::max(std::max(control_height, text_h), p(24)) + p(8);
  const int y = place_item(card, row_height);
  int drawn_label = 0;
  int drawn_hint = 0;
  draw_row_label(label, hint, card.inner_x + place.label_x, y, place.label_width, enabled,
                 drawn_label, drawn_hint);
  const Rect control_rect{card.inner_x + place.control_x, y, place.control_width, control_height};
  add_combo_control(id, control_rect, label, options, selected_index, max_visible, enabled,
                    std::move(on_select), preview_fonts);
}

void SettingsUi::ensure_fonts_loaded() {
  if (fonts_loaded_) {
    return;
  }
  fonts_loaded_ = true;
  font_families_.clear();
  if (callbacks_.installed_fonts_provider) {
    for (const std::string& family : callbacks_.installed_fonts_provider()) {
      if (!family.empty()) {
        font_families_.push_back(family);
      }
    }
  }
}

void SettingsUi::add_row_font(CardContext& card, const std::string& id, const std::string& label,
                              const std::string& current, bool enabled,
                              std::function<void(const std::string&)> setter) {
  std::vector<std::string> options;
  if (!fonts_loaded_) {
    options.push_back(current.empty() ? "Segoe UI" : current);
  } else {
    options = font_families_;
    bool found = false;
    for (const std::string& family : options) {
      if (equals_ignore_ascii_case(family, current)) {
        found = true;
        break;
      }
    }
    if (!found) {
      options.insert(options.begin(), current.empty() ? std::string("Segoe UI") : current);
    }
  }
  int selected = 0;
  for (int i = 0; i < static_cast<int>(options.size()); ++i) {
    if (equals_ignore_ascii_case(options[static_cast<std::size_t>(i)], current)) {
      selected = i;
      break;
    }
  }
  add_row_combo(card, id, label, "", options, selected, 20, enabled,
                [this, setter = std::move(setter), options](int index) {
                  if (index >= 0 && index < static_cast<int>(options.size())) {
                    setter(options[static_cast<std::size_t>(index)]);
                    changed();
                  }
                },
                /*preview_fonts=*/true);
}

void SettingsUi::add_row_weight(CardContext& card, const std::string& id, const std::string& label,
                                int current, bool enabled, std::function<void(int)> setter) {
  const std::vector<int> weights = weight_choices(current);
  std::vector<std::string> captions;
  captions.reserve(weights.size());
  int selected = 0;
  for (int i = 0; i < static_cast<int>(weights.size()); ++i) {
    captions.push_back(weight_caption(weights[static_cast<std::size_t>(i)]));
    if (weights[static_cast<std::size_t>(i)] == current) {
      selected = i;
    }
  }
  add_row_combo(card, id, label, "", captions, selected, 16, enabled,
                [this, setter = std::move(setter), weights](int index) {
                  if (index >= 0 && index < static_cast<int>(weights.size())) {
                    setter(weights[static_cast<std::size_t>(index)]);
                    changed();
                  }
                });
}

void SettingsUi::add_swatch_control(const std::string& id, const Rect& rect,
                                    const std::string& accessible_name, const std::string& hex,
                                    bool enabled) {
  const bool hovered = enabled && hover_id_ == id;
  const bool pressed = enabled && pressed_id_ == id;
  const float radius = static_cast<float>(p(metrics::kButtonRadius));
  const int edge = std::max(1, p(1));
  const std::uint32_t fill = !enabled ? palette_.disabled_fill
                                      : pressed ? palette_.field_pressed
                                                : hovered ? palette_.field_hover : palette_.field;
  const std::uint32_t border = !enabled ? palette_.disabled_border
                                        : (hovered && !pressed ? palette_.control_border_hover
                                                               : palette_.control_border);
  scene_.fill_rounded(rect, radius, border, active_clip_);
  scene_.fill_rounded(inset_rect(rect, edge, edge),
                      std::max(1.0f, radius - static_cast<float>(edge)), fill, active_clip_);
  Rect sw = metrics::swatch(rect.width, rect.height, dpi_, rtl());
  sw.x += rect.x;
  sw.y += rect.y;
  const std::uint32_t argb = cs::parse_color_or(hex, 0xFFFFFFFFu);
  const int alpha = std::max(40, static_cast<int>(cs::color_alpha(argb)));
  const std::uint32_t shown =
      cs::color_from_argb(static_cast<std::uint8_t>(alpha), cs::color_red(argb),
                          cs::color_green(argb), cs::color_blue(argb));
  scene_.fill_rounded(sw, static_cast<float>(p(metrics::kSwatchRadius)), shown, active_clip_);
  scene_.stroke_rounded(sw, static_cast<float>(p(metrics::kSwatchRadius)), palette_.divider,
                        static_cast<float>(std::max(1, p(1))), active_clip_);
  Rect text_rect = metrics::swatch_text(rect.width, rect.height, dpi_, rtl());
  text_rect.x += rect.x;
  text_rect.y += rect.y;
  const std::string display_hex = cs::color_to_hex(argb);
  scene_.text(text_rect, display_hex, body_font(),
              enabled ? palette_.text : palette_.disabled_text,
              rtl() ? TextAlign::Right : TextAlign::Left, TextVAlign::Center, false, false, true,
              active_clip_);
  if (enabled) {
    draw_focus_ring(id, metrics::button_focus_ring(rect, dpi_), palette_.focus_ring,
                    std::max(1.0f, radius - static_cast<float>(p(metrics::kFocusRingInset))));
  }
  add_hit(id, rect, enabled, true, kBaseLayer);
  add_accessible(id, accessible_name, AccessibleRole::Button, rect, enabled, true);
  add_action(id, [this, id, display_hex] { open_color_dialog(id, display_hex); });
  control_texts_[id] = display_hex;
  row_labels_[id] = accessible_name;
}

void SettingsUi::add_row_color(CardContext& card, const std::string& id, const std::string& label,
                               const std::string& hex, bool enabled) {
  const int inner = std::max(p(metrics::kMinRowWidth), card.inner_width);
  const metrics::RowPlacement place = metrics::row(dpi_, inner, p(150), rtl());
  const int control_height = p(30);
  const int label_h = std::max(1, measurer_.measure(label, body_font(), dpi_, place.label_width,
                                                    true).height);
  const int text_h = label_h;
  const int row_height = std::max(std::max(control_height, text_h), p(24)) + p(8);
  const int y = place_item(card, row_height);
  int drawn_label = 0;
  int drawn_hint = 0;
  draw_row_label(label, "", card.inner_x + place.label_x, y, place.label_width, enabled,
                 drawn_label, drawn_hint);
  const Rect control_rect{card.inner_x + place.control_x, y, place.control_width, control_height};
  add_swatch_control(id, control_rect, label, hex, enabled);
}

void SettingsUi::add_radio_option(const std::string& group_id, const std::string& option_id,
                                  const Rect& rect, const std::string& caption, bool selected,
                                  bool enabled, std::function<void()> select) {
  const bool hovered = enabled && hover_id_ == option_id;
  const bool pressed = enabled && pressed_id_ == option_id;
  Rect ring = metrics::indicator(rect.width, rect.height, dpi_, rtl());
  ring.x += rect.x;
  ring.y += rect.y;
  const float ring_radius = static_cast<float>(std::max(1, std::min(ring.width, ring.height) / 2));
  std::uint32_t fill = palette_.field;
  std::uint32_t border = palette_.control_border;
  std::uint32_t dot = palette_.accent_fill;
  if (!enabled) {
    fill = palette_.disabled_fill;
    border = palette_.disabled_border;
    dot = palette_.disabled_text;
  } else if (selected) {
    fill = palette_.field;
    const std::uint32_t accent = pressed ? palette_.accent_fill_pressed
                                         : hovered ? palette_.accent_fill_hover
                                                   : palette_.accent_fill;
    border = accent;
    dot = accent;
  } else {
    border = (hovered || pressed) ? palette_.control_border_hover : palette_.control_border;
  }
  scene_.fill_rounded(ring, ring_radius, fill, active_clip_);
  scene_.stroke_rounded(ring, ring_radius, border,
                        static_cast<float>(std::max(1, p(metrics::kIndicatorBorderWidth))),
                        active_clip_);
  if (selected) {
    const Rect centre = metrics::radio_dot(ring, dpi_);
    scene_.fill_rounded(centre,
                        static_cast<float>(std::max(1, std::min(centre.width, centre.height) / 2)),
                        dot, active_clip_);
  }
  Rect caption_rect = metrics::caption_text(rect.width, rect.height, dpi_, rtl());
  caption_rect.x += rect.x;
  caption_rect.y += rect.y;
  scene_.text(caption_rect, caption, body_font(),
              enabled ? palette_.text : palette_.disabled_text,
              rtl() ? TextAlign::Right : TextAlign::Left, TextVAlign::Center, rtl(), false, true,
              active_clip_);
  if (enabled) {
    draw_focus_ring(option_id, metrics::focus_ring(ring, dpi_), palette_.focus_ring,
                    static_cast<float>(p(metrics::kIndicatorRadius) + p(metrics::kFocusRingInset)));
  }
  add_hit(option_id, rect, enabled, selected, kBaseLayer);
  add_accessible(option_id, caption, AccessibleRole::RadioButton, rect, enabled, selected);
  add_action(option_id, std::move(select));
  row_labels_[option_id] = caption;
  radio_groups_[group_id].push_back(option_id);
  radio_group_of_[option_id] = group_id;
}

void SettingsUi::add_row_radio_group(CardContext& card, const std::string& group_id,
                                     const std::string& label, const std::string& hint,
                                     const std::vector<std::string>& captions,
                                     const std::vector<std::string>& option_suffixes, int selected,
                                     bool enabled, std::function<void(int)> on_select) {
  const int inner = std::max(p(metrics::kMinRowWidth), card.inner_width);
  const metrics::RowPlacement place = metrics::row(dpi_, inner, p(380), rtl());
  const int count = static_cast<int>(captions.size());
  const int control_height = metrics::radio_group_height(dpi_, count);
  const int label_h = std::max(1, measurer_.measure(label, body_font(), dpi_, place.label_width,
                                                    true).height);
  const int hint_h =
      hint.empty() ? 0
                   : std::max(1, measurer_.measure(hint, small_font(), dpi_, place.label_width,
                                                   true).height);
  const int text_h = label_h + (hint_h > 0 ? p(2) + hint_h : 0);
  const int row_height = std::max(std::max(control_height, text_h), p(24)) + p(8);
  const int y = place_item(card, row_height);
  int drawn_label = 0;
  int drawn_hint = 0;
  draw_row_label(label, hint, card.inner_x + place.label_x, y, place.label_width, enabled,
                 drawn_label, drawn_hint);
  const Rect group_rect{card.inner_x + place.control_x, y, place.control_width, control_height};
  for (int i = 0; i < count; ++i) {
    const Rect row = metrics::radio_row(i, group_rect.width, dpi_);
    const Rect rect{group_rect.x + row.x, group_rect.y + row.y, row.width, row.height};
    const std::string option_id = group_id + "." + option_suffixes[static_cast<std::size_t>(i)];
    const bool is_selected = i == selected;
    add_radio_option(group_id, option_id, rect, captions[static_cast<std::size_t>(i)], is_selected,
                     enabled, [this, on_select, i, is_selected, option_id] {
                       focused_id_ = option_id;
                       if (is_selected) {
                         return;
                       }
                       if (on_select) {
                         on_select(i);
                       }
                       changed();
                     });
  }
}

int SettingsUi::segmented_control_height() {
  const int line_height = measurer_.measure("Ag", body_font(), dpi_, 0, false).height;
  return std::max(p(32), line_height + p(14));
}

int SettingsUi::segmented_preferred_width(const std::vector<std::string>& captions) {
  int total = p(6);
  for (int i = 0; i < static_cast<int>(captions.size()); ++i) {
    const int text_w =
        measurer_.measure(captions[static_cast<std::size_t>(i)], body_font(), dpi_, 0, false).width;
    total += std::max(p(56), text_w + p(28));
    if (i + 1 < static_cast<int>(captions.size())) {
      total += p(2);
    }
  }
  return total;
}

void SettingsUi::add_segmented_control(const std::string& group_id, const Rect& rect,
                                       const std::vector<std::string>& captions,
                                       const std::vector<std::string>& option_suffixes,
                                       int selected, bool enabled,
                                       std::function<void(int)> on_select) {
  const int count = static_cast<int>(captions.size());
  if (count <= 0) {
    return;
  }
  const int chosen = std::clamp(selected, 0, count - 1);
  const int pad = p(3);
  const int gap = p(2);
  const float outer_radius = static_cast<float>(p(8));
  scene_.fill_rounded(rect, outer_radius, palette_.page, active_clip_);
  scene_.stroke_rounded(rect, outer_radius, palette_.divider, 1.0f, active_clip_);

  const int inner_width = std::max(0, rect.width - pad * 2);
  const int usable = std::max(1, inner_width - gap * (count - 1));
  std::vector<int> preferred(static_cast<std::size_t>(count), p(56));
  int preferred_total = 0;
  for (int i = 0; i < count; ++i) {
    const int text_w =
        measurer_.measure(captions[static_cast<std::size_t>(i)], body_font(), dpi_, 0, false).width;
    preferred[static_cast<std::size_t>(i)] = std::max(p(56), text_w + p(28));
    preferred_total += preferred[static_cast<std::size_t>(i)];
  }
  std::vector<int> widths(static_cast<std::size_t>(count), 1);
  if (preferred_total <= usable) {
    widths = preferred;
  } else {
    int assigned = 0;
    for (int i = 0; i < count; ++i) {
      widths[static_cast<std::size_t>(i)] =
          std::max(1, static_cast<int>((static_cast<long long>(usable) *
                                        preferred[static_cast<std::size_t>(i)]) /
                                       preferred_total));
      assigned += widths[static_cast<std::size_t>(i)];
    }
    widths[static_cast<std::size_t>(count - 1)] += usable - assigned;
    if (widths[static_cast<std::size_t>(count - 1)] < 1) {
      widths[static_cast<std::size_t>(count - 1)] = 1;
    }
  }

  int cursor = rtl() ? rect.right() - pad : rect.x + pad;
  const int option_height = std::max(1, rect.height - pad * 2);
  const int option_y = rect.y + pad;
  const float option_radius = static_cast<float>(p(6));
  for (int i = 0; i < count; ++i) {
    const int width = widths[static_cast<std::size_t>(i)];
    Rect option_rect;
    if (rtl()) {
      option_rect = Rect{cursor - width, option_y, width, option_height};
      cursor -= width + gap;
    } else {
      option_rect = Rect{cursor, option_y, width, option_height};
      cursor += width + gap;
    }
    const std::string option_id =
        group_id + "." + option_suffixes[static_cast<std::size_t>(i)];
    const std::string& caption = captions[static_cast<std::size_t>(i)];
    const bool is_selected = i == chosen;
    const bool hovered = enabled && hover_id_ == option_id;
    const bool pressed = enabled && pressed_id_ == option_id;
    if (!enabled) {
      scene_.fill_rounded(option_rect, option_radius, palette_.disabled_fill, active_clip_);
    } else if (is_selected) {
      const std::uint32_t fill = pressed ? palette_.accent_fill_pressed
                                         : hovered ? palette_.accent_fill_hover
                                                   : palette_.accent_fill;
      scene_.fill_rounded(option_rect, option_radius, fill, active_clip_);
    } else if (pressed) {
      scene_.fill_rounded(option_rect, option_radius, palette_.field_pressed, active_clip_);
    } else if (hovered) {
      scene_.fill_rounded(option_rect, option_radius, palette_.field_hover, active_clip_);
    }
    const std::uint32_t text_color =
        !enabled ? palette_.disabled_text : (is_selected ? palette_.on_accent : palette_.text);
    scene_.text(option_rect, caption, body_font(), text_color, TextAlign::Center,
                TextVAlign::Center, rtl(), false, true, active_clip_);
    if (enabled && focused_id_ == option_id) {
      draw_focus_ring(option_id, metrics::button_focus_ring(option_rect, dpi_),
                      palette_.focus_ring,
                      std::max(1.0f, option_radius - static_cast<float>(p(metrics::kFocusRingInset))));
    }
    add_hit(option_id, option_rect, enabled, is_selected, kBaseLayer);
    add_accessible(option_id, caption, AccessibleRole::RadioButton, option_rect, enabled,
                   is_selected);
    add_action(option_id, [this, option_id, is_selected, i, on_select] {
      focused_id_ = option_id;
      if (is_selected) {
        return;
      }
      if (on_select) {
        on_select(i);
      }
    });
    control_texts_[option_id] = caption;
    row_labels_[option_id] = caption;
    radio_groups_[group_id].push_back(option_id);
    radio_group_of_[option_id] = group_id;
  }
}

void SettingsUi::add_row_segmented(CardContext& card, const std::string& group_id,
                                   const std::string& label, const std::string& hint,
                                   const std::vector<std::string>& captions,
                                   const std::vector<std::string>& option_suffixes, int selected,
                                   bool enabled, std::function<void(int)> on_select) {
  const int inner = std::max(p(metrics::kMinRowWidth), card.inner_width);
  const int requested_width = segmented_preferred_width(captions);
  const metrics::RowPlacement place = metrics::row(dpi_, inner, requested_width, rtl());
  const int control_height = segmented_control_height();
  const int label_h = std::max(1, measurer_.measure(label, body_font(), dpi_, place.label_width,
                                                    true).height);
  const int hint_h =
      hint.empty() ? 0
                   : std::max(1, measurer_.measure(hint, small_font(), dpi_, place.label_width,
                                                   true).height);
  const int text_h = label_h + (hint_h > 0 ? p(2) + hint_h : 0);
  const int row_height = std::max(std::max(control_height, text_h), p(24)) + p(8);
  const int y = place_item(card, row_height);
  int drawn_label = 0;
  int drawn_hint = 0;
  draw_row_label(label, hint, card.inner_x + place.label_x, y, place.label_width, enabled,
                 drawn_label, drawn_hint);
  const Rect group_rect{card.inner_x + place.control_x, y, place.control_width, control_height};
  add_segmented_control(group_id, group_rect, captions, option_suffixes, selected, enabled,
                        std::move(on_select));
}

void SettingsUi::add_disclosure_row(const std::string& id, const std::string& caption,
                                    bool expanded, std::function<void()> toggle) {
  const int height = p(48);
  const Rect rect{content_x_, page_cursor_y_, content_width_, height};
  const float radius = static_cast<float>(kCardRadius);
  scene_.fill_rounded(rect, radius, palette_.card, active_clip_);
  scene_.stroke_rounded(rect, radius, palette_.divider, 1.0f, active_clip_);
  const bool is_rtl = rtl();
  const int pad = p(16);
  const int glyph_size = p(18);
  const Rect text_rect =
      is_rtl ? Rect{rect.x + pad + glyph_size + p(8), rect.y,
                    std::max(0, rect.width - pad * 2 - glyph_size - p(8)), rect.height}
             : Rect{rect.x + pad, rect.y,
                    std::max(0, rect.width - pad * 2 - glyph_size - p(8)), rect.height};
  const bool hovered = hover_id_ == id;
  const bool pressed = pressed_id_ == id;
  const std::uint32_t text_color =
      (hovered || pressed) ? palette_.accent : palette_.text;
  scene_.text(text_rect, caption, body_font(), text_color,
              is_rtl ? TextAlign::Right : TextAlign::Left, TextVAlign::Center, is_rtl, false,
              true, active_clip_);
  const std::uint32_t glyph =
      expanded ? 0xE70D : (is_rtl ? 0xE76B : 0xE76C);
  const int glyph_x = is_rtl ? rect.x + pad : rect.right() - pad - glyph_size;
  scene_.text(Rect{glyph_x, rect.y, glyph_size, rect.height}, utf8_codepoint(glyph),
              glyph_font(), palette_.muted, TextAlign::Center, TextVAlign::Center, false, false,
              false, active_clip_);
  if (focused_id_ == id) {
    draw_focus_ring(id, metrics::button_focus_ring(rect, dpi_), palette_.focus_ring,
                    radius - static_cast<float>(p(metrics::kFocusRingInset)));
  }
  add_hit(id, rect, true, true, kBaseLayer);
  add_action(id, std::move(toggle));
  add_accessible(id, caption, AccessibleRole::Button, rect, true, true);
  control_texts_[id] = caption;
  row_labels_[id] = caption;
  page_cursor_y_ += height + p(14);
}

// ------------------------------------------------------------- interaction

const SettingsUi::Hit* SettingsUi::hit_at(int x, int y, int layer) const {
  for (auto it = hits_.rbegin(); it != hits_.rend(); ++it) {
    if (it->layer == layer && it->bounds.contains(x, y)) {
      return &*it;
    }
  }
  return nullptr;
}

const SettingsUi::Hit* SettingsUi::top_hit_at(int x, int y) const {
  if (dialog_ != SettingsDialog::None) {
    return hit_at(x, y, kDialogLayer);
  }
  if (!open_combo_id_.empty() || search_results_visible()) {
    if (const Hit* item = hit_at(x, y, kDropdownLayer)) {
      return item;
    }
  }
  return hit_at(x, y, kBaseLayer);
}

void SettingsUi::activate(const std::string& id) {
  auto it = actions_.find(id);
  if (it == actions_.end()) {
    return;
  }
  auto action = it->second;
  action();
}

bool SettingsUi::activate_action(const std::string& id) {
  auto it = actions_.find(id);
  if (it == actions_.end()) {
    return false;
  }
  auto action = it->second;
  action();
  return true;
}

void SettingsUi::close_combo() {
  open_combo_id_.clear();
  open_combo_needs_init_ = false;
  open_combo_info_ = ComboInfo{};
  open_combo_rect_ = Rect{};
  combo_highlight_ = 0;
  combo_scroll_ = 0;
}

void SettingsUi::open_combo(const std::string& id) {
  if (combos_.find(id) == combos_.end()) {
    return;
  }
  if (id.find(".font") != std::string::npos) {
    ensure_fonts_loaded();
  }
  open_combo_id_ = id;
  open_combo_needs_init_ = true;
  pressed_id_.clear();
  hover_id_.clear();
}

void SettingsUi::handle_combo_selected(int index) {
  ComboInfo info = open_combo_info_;
  close_combo();
  if (info.on_select) {
    info.on_select(index);
  }
}

void SettingsUi::move_focus(int direction) {
  if (focusables_.empty()) {
    return;
  }
  int index = -1;
  for (int i = 0; i < static_cast<int>(focusables_.size()); ++i) {
    if (focusables_[static_cast<std::size_t>(i)] == focused_id_) {
      index = i;
      break;
    }
  }
  if (index < 0) {
    index = direction >= 0 ? 0 : static_cast<int>(focusables_.size()) - 1;
  } else {
    index = (index + direction + static_cast<int>(focusables_.size())) %
            static_cast<int>(focusables_.size());
  }
  focused_id_ = focusables_[static_cast<std::size_t>(index)];
  hover_id_.clear();
  hotkey_modifier_pending_id_.clear();
  ensure_focus_visible(focused_id_);
}

void SettingsUi::ensure_focus_visible(const std::string& id) {
  if (!has_page_host_ || page_host_.height <= 0) {
    return;
  }
  if (id.rfind("nav.", 0) == 0 || id.rfind("footer.", 0) == 0 ||
      id.find(".tab.") != std::string::npos) {
    return;
  }
  const auto found = bounds_.find(id);
  if (found == bounds_.end()) {
    return;
  }
  const Rect& rect = found->second;
  if (rect.x < page_host_.x || rect.right() > page_host_.right()) {
    return;
  }
  if (rect.y < page_host_.y) {
    scroll_page_to(scroll_y_ - (page_host_.y - rect.y) - p(16));
  } else if (rect.bottom() > page_host_.bottom()) {
    scroll_page_to(scroll_y_ + (rect.bottom() - page_host_.bottom()) + p(16));
  }
}

bool SettingsUi::slider_key(const std::string& id, UiKey key, bool ctrl, bool shift, bool alt) {
  (void)ctrl;
  (void)shift;
  (void)alt;
  const auto it = sliders_.find(id);
  if (it == sliders_.end() || !it->second->enabled) {
    return false;
  }
  SliderInfo& info = *it->second;
  const double range = info.maximum - info.minimum;
  const double large_step = std::max(1.0, std::round(range / 10.0));
  double value = info.value;
  switch (key) {
    case UiKey::Left:
    case UiKey::Down:
      value -= 1.0;
      break;
    case UiKey::Right:
    case UiKey::Up:
      value += 1.0;
      break;
    case UiKey::PageUp:
      value += large_step;
      break;
    case UiKey::PageDown:
      value -= large_step;
      break;
    case UiKey::Home:
      value = info.minimum;
      break;
    case UiKey::End:
      value = info.maximum;
      break;
    default:
      return false;
  }
  if (info.integral) {
    value = std::nearbyint(value);
  }
  value = std::clamp(value, info.minimum, info.maximum);
  if (value == info.value) {
    return false;
  }
  info.value = value;
  if (info.setter) {
    info.setter(value);
  }
  changed();
  return true;
}

bool SettingsUi::combo_key(const std::string& id, UiKey key, bool ctrl, bool shift, bool alt) {
  (void)shift;
  const auto it = combos_.find(id);
  if (it == combos_.end() || it->second.options.empty()) {
    return false;
  }
  const ComboInfo& info = it->second;
  switch (key) {
    case UiKey::F4:
      open_combo(id);
      return true;
    case UiKey::Down:
    case UiKey::Up:
      if (alt) {
        open_combo(id);
        return true;
      }
      if (key == UiKey::Up && ctrl && alt) {
        open_combo(id);
        return true;
      }
      break;
    case UiKey::Space:
    case UiKey::Enter:
      open_combo(id);
      return true;
    case UiKey::PageUp:
    case UiKey::PageDown:
    case UiKey::Home:
    case UiKey::End:
      break;
    default:
      return false;
  }
  const int count = static_cast<int>(info.options.size());
  if (count <= 1) {
    return false;
  }
  int index = info.selected_index;
  if (key == UiKey::Down || key == UiKey::PageDown) {
    index = std::min(count - 1, index + 1);
  } else if (key == UiKey::Up || key == UiKey::PageUp) {
    index = std::max(0, index - 1);
  } else if (key == UiKey::Home) {
    index = 0;
  } else if (key == UiKey::End) {
    index = count - 1;
  } else {
    return false;
  }
  if (index == info.selected_index) {
    return false;
  }
  if (info.on_select) {
    info.on_select(index);
  }
  return true;
}

bool SettingsUi::radio_key(const std::string& id, UiKey key) {
  const auto group_it = radio_group_of_.find(id);
  if (group_it == radio_group_of_.end()) {
    return false;
  }
  const auto members = radio_groups_.find(group_it->second);
  if (members == radio_groups_.end() || members->second.empty()) {
    return false;
  }
  const std::vector<std::string>& ids = members->second;
  int index = -1;
  for (int i = 0; i < static_cast<int>(ids.size()); ++i) {
    if (ids[static_cast<std::size_t>(i)] == id) {
      index = i;
      break;
    }
  }
  if (index < 0) {
    return false;
  }
  const int count = static_cast<int>(ids.size());
  if (key == UiKey::Space || key == UiKey::Enter) {
    activate(id);
    return true;
  }
  int next = index;
  const bool forward = key == UiKey::Down || key == (rtl() ? UiKey::Left : UiKey::Right);
  const bool backward = key == UiKey::Up || key == (rtl() ? UiKey::Right : UiKey::Left);
  if (forward) {
    next = (index + 1) % count;
  } else if (backward) {
    next = (index - 1 + count) % count;
  } else if (key == UiKey::Home) {
    next = 0;
  } else if (key == UiKey::End) {
    next = count - 1;
  } else {
    return false;
  }
  if (next == index) {
    return false;
  }
  const std::string target = ids[static_cast<std::size_t>(next)];
  focused_id_ = target;
  activate(target);
  return true;
}

bool SettingsUi::dropdown_key(UiKey key, bool ctrl, bool shift, bool alt) {
  (void)ctrl;
  (void)alt;
  if (open_combo_id_.empty()) {
    return false;
  }
  const int count = static_cast<int>(open_combo_info_.options.size());
  const int visible = std::min(count, std::max(1, open_combo_info_.max_visible));
  switch (key) {
    case UiKey::Escape:
    case UiKey::F4:
      close_combo();
      return true;
    case UiKey::Tab:
      close_combo();
      move_focus(shift ? -1 : 1);
      return true;
    case UiKey::Up:
      combo_highlight_ = std::max(0, combo_highlight_ - 1);
      return true;
    case UiKey::Down:
      combo_highlight_ = std::min(std::max(0, count - 1), combo_highlight_ + 1);
      return true;
    case UiKey::PageUp:
      combo_highlight_ = std::max(0, combo_highlight_ - visible);
      return true;
    case UiKey::PageDown:
      combo_highlight_ = std::min(std::max(0, count - 1), combo_highlight_ + visible);
      return true;
    case UiKey::Home:
      combo_highlight_ = 0;
      return true;
    case UiKey::End:
      combo_highlight_ = std::max(0, count - 1);
      return true;
    case UiKey::Enter:
    case UiKey::Space:
      if (combo_highlight_ >= 0 && combo_highlight_ < count) {
        handle_combo_selected(combo_highlight_);
        return true;
      }
      close_combo();
      return true;
    default:
      return false;
  }
}

bool SettingsUi::dialog_key(UiKey key, bool ctrl, bool shift, bool alt) {
  (void)ctrl;
  (void)alt;
  if (dialog_ == SettingsDialog::None) {
    return false;
  }
  if (key == UiKey::Tab) {
    if (focusables_.empty()) {
      return false;
    }
    int index = -1;
    for (int i = 0; i < static_cast<int>(focusables_.size()); ++i) {
      if (focusables_[static_cast<std::size_t>(i)] == focused_id_) {
        index = i;
        break;
      }
    }
    if (index < 0) {
      index = 0;
    } else {
      index = (index + (shift ? -1 : 1) + static_cast<int>(focusables_.size())) %
              static_cast<int>(focusables_.size());
    }
    const std::string& next = focusables_[static_cast<std::size_t>(index)];
    if (next != focused_id_) {
      focused_id_ = next;
      return true;
    }
    return false;
  }
  if (key == UiKey::Escape) {
    if (dialog_ == SettingsDialog::UnsavedChanges) {
      return activate_action("dialog.unsaved.back");
    }
    if (dialog_ == SettingsDialog::PresetName) {
      return activate_action("dialog.preset.cancel");
    }
    if (dialog_ == SettingsDialog::ConfirmRemovePreset) {
      return activate_action("dialog.confirm.cancel");
    }
    if (dialog_ == SettingsDialog::Message) {
      if (!message_dialog_.cancel_caption.empty()) {
        return activate_action("dialog.message.cancel");
      }
      return activate_action("dialog.message.ok");
    }
    if (dialog_ == SettingsDialog::Color) {
      return activate_action("dialog.color.cancel");
    }
    close_dialog();
    return true;
  }
  if (dialog_ == SettingsDialog::Color && focused_id_ == "dialog.color.hex") {
    if (key == UiKey::Backspace) {
      if (utf8_pop_back(color_dialog_.hex_input)) {
        validate_color_hex_input();
        return true;
      }
      return false;
    }
    if (key == UiKey::Delete) {
      color_dialog_.hex_input.clear();
      validate_color_hex_input();
      return true;
    }
    if (key == UiKey::Space) {
      return false;
    }
    if (key == UiKey::Enter) {
      if (color_dialog_.hex_valid) {
        apply_color_dialog();
      }
      return true;
    }
    return false;
  }
  if (dialog_ == SettingsDialog::Color && color_dialog_key(key, shift)) {
    return true;
  }
  if (dialog_ == SettingsDialog::PresetName && focused_id_ == "dialog.preset.input") {
    if (key == UiKey::Backspace) {
      if (utf8_pop_back(preset_name_input_)) {
        return true;
      }
      return false;
    }
    if (key == UiKey::Delete) {
      return false;
    }
    if (key == UiKey::Space) {
      return false;
    }
    if (key == UiKey::Enter) {
      if (validate_preset_name(preset_name_input_).empty()) {
        confirm_preset_name();
        return true;
      }
      return true;
    }
    return false;
  }
  if (key == UiKey::Enter || key == UiKey::Space) {
    if (!focused_id_.empty() && activate_action(focused_id_)) {
      return true;
    }
    if (dialog_ == SettingsDialog::UnsavedChanges) {
      return activate_action("dialog.unsaved.save");
    }
    if (dialog_ == SettingsDialog::ConfirmRemovePreset) {
      return activate_action("dialog.confirm.ok");
    }
    if (dialog_ == SettingsDialog::Message) {
      return activate_action("dialog.message.ok");
    }
    if (dialog_ == SettingsDialog::PresetName &&
        validate_preset_name(preset_name_input_).empty()) {
      confirm_preset_name();
      return true;
    }
    if (dialog_ == SettingsDialog::Color) {
      if (color_dialog_.hex_valid) {
        apply_color_dialog();
      }
      return true;
    }
    return false;
  }
  return false;
}

bool SettingsUi::dialog_char_input(std::string_view utf8) {
  if (dialog_ == SettingsDialog::Color) {
    if (focused_id_ != "dialog.color.hex" || utf8.empty() ||
        color_dialog_.hex_input.size() + utf8.size() > 9) {
      return false;
    }
    for (const char c : utf8) {
      const bool valid = (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') ||
                         (c >= 'A' && c <= 'F') || c == '#';
      if (!valid) {
        return false;
      }
    }
    color_dialog_.hex_input.append(utf8);
    validate_color_hex_input();
    return true;
  }
  if (dialog_ != SettingsDialog::PresetName || focused_id_ != "dialog.preset.input") {
    return false;
  }
  if (utf8.empty() || utf8_length(preset_name_input_) >= 64) {
    return false;
  }
  for (const char c : utf8) {
    if (static_cast<unsigned char>(c) < 0x20) {
      return false;
    }
  }
  preset_name_input_.append(utf8);
  return true;
}

void SettingsUi::update_slider_from_x(const std::string& id, int x) {
  const auto it = sliders_.find(id);
  if (it == sliders_.end() || !it->second->enabled) {
    return;
  }
  SliderInfo& info = *it->second;
  const double width = static_cast<double>(std::max(1, info.track.width));
  double fraction = std::clamp(static_cast<double>(x - info.track.x) / width, 0.0, 1.0);
  double value = info.minimum + fraction * (info.maximum - info.minimum);
  if (info.integral) {
    value = std::nearbyint(value);
  }
  value = std::clamp(value, info.minimum, info.maximum);
  if (value == info.value) {
    return;
  }
  info.value = value;
  if (info.setter) {
    info.setter(value);
  }
  changed();
}

bool SettingsUi::scroll_page_to(int value) {
  const int clamped = std::clamp(value, 0, std::max(0, max_scroll_));
  if (clamped == scroll_y_) {
    return false;
  }
  scroll_y_ = clamped;
  return true;
}

void SettingsUi::update_scroll_from_y(int y) {
  if (max_scroll_ <= 0 || scrollbar_track_.height <= scrollbar_thumb_.height) {
    return;
  }
  const int travel = scrollbar_track_.height - scrollbar_thumb_.height;
  const double fraction = std::clamp(
      static_cast<double>(y - scrollbar_track_.y - scrollbar_thumb_.height / 2) /
          static_cast<double>(std::max(1, travel)),
      0.0, 1.0);
  scroll_page_to(round_px(fraction * static_cast<double>(max_scroll_)));
}

bool SettingsUi::page_contains_point(int x, int y) const {
  return has_page_host_ && page_host_.contains(x, y);
}

bool SettingsUi::mouse_move(int x, int y) {
  if (color_drag_ != ColorDrag::None) {
    update_color_drag(x, y);
    return true;
  }
  if (!active_slider_id_.empty()) {
    update_slider_from_x(active_slider_id_, x);
    return true;
  }
  if (active_scrollbar_) {
    update_scroll_from_y(y);
    return true;
  }
  if (active_map_marker_) {
    return update_map_drag(x, y);
  }
  std::string new_hover;
  if (dialog_ != SettingsDialog::None) {
    if (const Hit* hit = hit_at(x, y, kDialogLayer)) {
      new_hover = hit->id;
    }
  } else if (!open_combo_id_.empty()) {
    new_hover.clear();
    if (const Hit* item = hit_at(x, y, kDropdownLayer)) {
      const std::size_t dot = item->id.rfind('.');
      int index = -1;
      if (dot != std::string::npos && parse_index_suffix(item->id.substr(dot + 1), index)) {
        if (index != combo_highlight_ && index >= 0 &&
            index < static_cast<int>(open_combo_info_.options.size())) {
          combo_highlight_ = index;
          if (!hover_id_.empty()) {
            hover_id_.clear();
          }
          return true;
        }
      }
    }
  } else if (search_results_visible()) {
    new_hover.clear();
    if (const Hit* item = hit_at(x, y, kDropdownLayer)) {
      const std::string prefix = "search.result.";
      if (item->id.rfind(prefix, 0) == 0) {
        ensure_search_results();
        int index = -1;
        if (parse_index_suffix(std::string_view(item->id).substr(prefix.size()), index) &&
            index != search_highlight_ && index >= 0 &&
            index < static_cast<int>(search_results_.size())) {
          search_highlight_ = index;
          if (!hover_id_.empty()) {
            hover_id_.clear();
          }
          return true;
        }
      }
    }
  } else {
    if (const Hit* hit = hit_at(x, y, kBaseLayer)) {
      new_hover = hit->id;
    }
  }
  if (new_hover != hover_id_) {
    hover_id_ = new_hover;
    return true;
  }
  return false;
}

bool SettingsUi::mouse_leave() {
  if (!hover_id_.empty()) {
    hover_id_.clear();
    return true;
  }
  return false;
}

bool SettingsUi::mouse_down(int x, int y) {
  clear_search_highlight();
  if (dialog_ != SettingsDialog::None) {
    const Hit* hit = hit_at(x, y, kDialogLayer);
    if (hit == nullptr) {
      return false;
    }
    pressed_id_ = hit->id;
    if (hit->focusable && hit->enabled) {
      focused_id_ = hit->id;
    }
    if (hit->enabled) {
      if (hit->id == "dialog.color.sv") {
        color_drag_ = ColorDrag::SaturationValue;
        update_color_drag(x, y);
      } else if (hit->id == "dialog.color.hue") {
        color_drag_ = ColorDrag::Hue;
        update_color_drag(x, y);
      } else if (hit->id == "dialog.color.alpha") {
        color_drag_ = ColorDrag::Alpha;
        update_color_drag(x, y);
      }
    }
    return true;
  }
  if (!open_combo_id_.empty()) {
    if (const Hit* item = hit_at(x, y, kDropdownLayer)) {
      pressed_id_ = item->id;
      return true;
    }
    if (const Hit* base = hit_at(x, y, kBaseLayer);
        base != nullptr && base->id == open_combo_id_) {
      close_combo();
      return true;
    }
    close_combo();
    return true;
  }
  const Hit* hit = hit_at(x, y, kBaseLayer);
  if (search_results_visible()) {
    if (const Hit* item = hit_at(x, y, kDropdownLayer)) {
      pressed_id_ = item->id;
      return true;
    }
    if (search_panel_rect_.contains(x, y)) {
      return true;
    }
  }
  if (hit == nullptr) {
    pressed_id_.clear();
    return false;
  }
  pressed_id_ = hit->id;
  if (hit->focusable && hit->enabled && focused_id_ != hit->id) {
    hotkey_modifier_pending_id_.clear();
  }
  if (hit->focusable && hit->enabled) {
    focused_id_ = hit->id;
  }
  if (hit->enabled) {
    if (hit->id == "displays.map.marker") {
      active_map_marker_ = true;
      gesture_history_recorded_ = false;
      map_drag_offset_x_ = x - map_marker_screen_x_;
      map_drag_offset_y_ = y - map_marker_screen_y_;
    } else if (hit->id == "behaviour.list") {
      const int index = behaviour_index_at_y(y);
      if (index >= 0) {
        update_behaviour_selection(index);
      }
    } else if (sliders_.find(hit->id) != sliders_.end()) {
      active_slider_id_ = hit->id;
      gesture_history_recorded_ = false;
      update_slider_from_x(hit->id, x);
    } else if (hit->id == "page.scrollbar") {
      active_scrollbar_ = true;
      update_scroll_from_y(y);
    }
  }
  return true;
}

bool SettingsUi::mouse_up(int x, int y) {
  if (color_drag_ != ColorDrag::None) {
    color_drag_ = ColorDrag::None;
    pressed_id_.clear();
    return true;
  }
  if (!active_slider_id_.empty()) {
    active_slider_id_.clear();
    gesture_history_recorded_ = false;
    pressed_id_.clear();
    return true;
  }
  if (active_scrollbar_) {
    active_scrollbar_ = false;
    pressed_id_.clear();
    return true;
  }
  if (active_map_marker_) {
    active_map_marker_ = false;
    gesture_history_recorded_ = false;
    pressed_id_.clear();
    return true;
  }
  const std::string id = pressed_id_;
  pressed_id_.clear();
  if (id.empty()) {
    return false;
  }
  const Hit* hit = top_hit_at(x, y);
  if (hit != nullptr && hit->id == id && hit->enabled) {
    auto it = actions_.find(id);
    if (it != actions_.end()) {
      auto action = it->second;
      action();
    }
  }
  return true;
}

bool SettingsUi::mouse_wheel(int notches, int x, int y) {
  if (notches == 0 || dialog_ != SettingsDialog::None) {
    return false;
  }
  if (search_results_visible() && search_panel_rect_.contains(x, y) &&
      !search_results_.empty()) {
    ensure_search_results();
    const int count = static_cast<int>(search_results_.size());
    const int row_height = p(40);
    const int visible =
        std::max(1, std::min(8, (search_panel_rect_.height - p(8)) / row_height));
    const int next = std::clamp(search_scroll_ - notches, 0, std::max(0, count - visible));
    if (next != search_scroll_) {
      search_scroll_ = next;
      return true;
    }
    return false;
  }
  if (!open_combo_id_.empty()) {
    const int count = static_cast<int>(open_combo_info_.options.size());
    const int visible = std::min(count, std::max(1, open_combo_info_.max_visible));
    const int next = std::clamp(combo_scroll_ - notches * 3, 0, std::max(0, count - visible));
    if (next != combo_scroll_) {
      combo_scroll_ = next;
      return true;
    }
    return false;
  }
  if (page_ == SettingsPage::Behaviour && !behaviour_list_rect_.empty() &&
      behaviour_list_rect_.contains(x, y)) {
    const int count = static_cast<int>(edit_.window.hidden_for_processes.size());
    const int visible =
        behaviour_list_item_height_ > 0
            ? std::max(1, (behaviour_list_rect_.height - p(4)) / behaviour_list_item_height_)
            : 1;
    const int next = std::clamp(behaviour_list_scroll_ - notches * 3, 0, std::max(0, count - visible));
    if (next != behaviour_list_scroll_) {
      behaviour_list_scroll_ = next;
      return true;
    }
    return false;
  }
  if (!page_contains_point(x, y)) {
    return false;
  }
  return scroll_page_to(scroll_y_ - notches * p(48));
}

bool SettingsUi::key_down(UiKey key, bool ctrl, bool shift, bool alt) {
  if (dialog_ != SettingsDialog::None) {
    return dialog_key(key, ctrl, shift, alt);
  }
  if (ctrl && key == UiKey::F) {
    focus_search_box();
    return true;
  }
  if (!open_combo_id_.empty()) {
    const bool cleared = clear_search_highlight();
    return dropdown_key(key, ctrl, shift, alt) || cleared;
  }
  const bool cleared_ring = clear_search_highlight();
  if (ctrl && key == UiKey::Z) {
    const bool done = shift ? redo() : undo();
    return done || cleared_ring;
  }
  if (ctrl && key == UiKey::Y) {
    const bool done = redo();
    return done || cleared_ring;
  }
  if (focused_id_ == "search.box") {
    if (search_key(key, ctrl, shift, alt)) {
      return true;
    }
  }
  if (ctrl && key == UiKey::S) {
    apply(false);
    return true;
  }
  if (key == UiKey::Escape) {
    return request_close() || cleared_ring;
  }
  if (key == UiKey::Tab) {
    move_focus(shift ? -1 : 1);
    return true;
  }
  const std::string id = focused_id_;
  if (id.empty()) {
    return cleared_ring;
  }
  if (sliders_.find(id) != sliders_.end()) {
    return slider_key(id, key, ctrl, shift, alt) || cleared_ring;
  }
  if (combos_.find(id) != combos_.end()) {
    if (combo_key(id, key, ctrl, shift, alt)) {
      return true;
    }
  }
  if (radio_group_of_.find(id) != radio_group_of_.end()) {
    if (radio_key(id, key)) {
      return true;
    }
  }
  if (id == "behaviour.list") {
    if (!edit_.window.auto_hide_enabled) {
      return cleared_ring;
    }
    const int count = static_cast<int>(edit_.window.hidden_for_processes.size());
    if (count == 0) {
      return cleared_ring;
    }
    int index = behaviour_selected_;
    if (key == UiKey::Down) {
      index = index < 0 ? 0 : std::min(count - 1, index + 1);
    } else if (key == UiKey::Up) {
      index = index < 0 ? count - 1 : std::max(0, index - 1);
    } else if (key == UiKey::Home) {
      index = 0;
    } else if (key == UiKey::End) {
      index = count - 1;
    } else if (key == UiKey::PageDown) {
      index = index < 0 ? 0 : std::min(count - 1, index + 5);
    } else if (key == UiKey::PageUp) {
      index = index < 0 ? count - 1 : std::max(0, index - 5);
    } else {
      return cleared_ring;
    }
    if (index != behaviour_selected_) {
      update_behaviour_selection(index);
      return true;
    }
    return cleared_ring;
  }
  if (id == "behaviour.entry") {
    if (!edit_.window.auto_hide_enabled) {
      return cleared_ring;
    }
    if (key == UiKey::Backspace) {
      if (utf8_pop_back(behaviour_entry_)) {
        return true;
      }
      return cleared_ring;
    }
    if (key == UiKey::Space) {
      return cleared_ring;
    }
    if (key == UiKey::Enter) {
      add_behaviour_process();
      return true;
    }
    return cleared_ring;
  }
  if (key == UiKey::Space || key == UiKey::Enter) {
    if (activate_action(id)) {
      return true;
    }
  }
  if (key == UiKey::PageUp || key == UiKey::PageDown) {
    const int page_step = std::max(p(48), (has_page_host_ ? page_host_.height : 0) - p(48));
    return scroll_page_to(scroll_y_ + (key == UiKey::PageUp ? -page_step : page_step)) ||
           cleared_ring;
  }
  return cleared_ring;
}

bool SettingsUi::char_input(std::string_view utf8) {
  clear_search_highlight();
  if (dialog_ != SettingsDialog::None) {
    return dialog_char_input(utf8);
  }
  if (focused_id_ == "search.box") {
    return search_char_input(utf8);
  }
  if (focused_id_ == "behaviour.entry") {
    if (!edit_.window.auto_hide_enabled) {
      return false;
    }
    if (utf8.empty() || utf8_length(behaviour_entry_) >= 64) {
      return false;
    }
    for (const char c : utf8) {
      if (static_cast<unsigned char>(c) < 0x20) {
        return false;
      }
    }
    behaviour_entry_.append(utf8);
    return true;
  }
  return false;
}

bool SettingsUi::request_close() {
  if (dialog_ != SettingsDialog::None) {
    return dialog_key(UiKey::Escape, false, false, false);
  }
  if (!open_combo_id_.empty()) {
    close_combo();
    return true;
  }
  if (has_unsaved_changes()) {
    focus_before_dialog_ = focused_id_;
    dialog_ = SettingsDialog::UnsavedChanges;
    focused_id_ = "dialog.unsaved.save";
    pressed_id_.clear();
    hover_id_.clear();
    return true;
  }
  cancel();
  return true;
}

bool SettingsUi::cancel_pointer_capture() {
  bool changed = false;
  if (color_drag_ != ColorDrag::None) {
    color_drag_ = ColorDrag::None;
    changed = true;
  }
  if (!active_slider_id_.empty()) {
    active_slider_id_.clear();
    gesture_history_recorded_ = false;
    changed = true;
  }
  if (active_scrollbar_) {
    active_scrollbar_ = false;
    changed = true;
  }
  if (active_map_marker_) {
    active_map_marker_ = false;
    gesture_history_recorded_ = false;
    changed = true;
  }
  if (!pressed_id_.empty()) {
    pressed_id_.clear();
    changed = true;
  }
  return changed;
}

}  // namespace desktop_clock::ui
