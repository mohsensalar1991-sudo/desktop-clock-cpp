#include "desktop_clock/ui/settings_ui.hpp"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "desktop_clock/core/app_identity.hpp"
#include "desktop_clock/core/formatting/clock_text_formatter.hpp"
#include "desktop_clock/core/formatting/enum_display.hpp"
#include "desktop_clock/core/formatting/numeral_converter.hpp"
#include "desktop_clock/core/input/hotkey_text.hpp"
#include "desktop_clock/core/localization/strings.hpp"
#include "desktop_clock/core/settings/color_util.hpp"
#include "desktop_clock/core/settings/default_settings.hpp"
#include "desktop_clock/core/settings/settings_store.hpp"
#include "desktop_clock/core/settings/settings_validator.hpp"
#include "desktop_clock/ui/metrics.hpp"
#include "desktop_clock/ui/utf8.hpp"

namespace desktop_clock::ui {
namespace {

namespace cs = core::settings;
using core::formatting::describe;
using core::formatting::NumeralSystem;
using core::input::format_hotkey;
using core::input::is_bindable_key;
using core::input::is_usable_combination;
using core::localization::Language;

constexpr int kBaseLayer = 0;
constexpr int kDialogLayer = 2;

bool monitor_contains_point(const MonitorChoiceInfo& monitor, int x, int y) {
  return monitor.bounds_width > 0 && monitor.bounds_height > 0 &&
         x >= monitor.bounds_left && x < monitor.bounds_left + monitor.bounds_width &&
         y >= monitor.bounds_top && y < monitor.bounds_top + monitor.bounds_height;
}

bool monitor_intersects_rect(const MonitorChoiceInfo& monitor, int left, int top, int right,
                             int bottom) {
  if (monitor.bounds_width <= 0 || monitor.bounds_height <= 0) {
    return false;
  }
  const int monitor_right = monitor.bounds_left + monitor.bounds_width;
  const int monitor_bottom = monitor.bounds_top + monitor.bounds_height;
  return left < monitor_right && right > monitor.bounds_left && top < monitor_bottom &&
         bottom > monitor.bounds_top;
}

void clamp_clock_to_monitor(int& x, int& y, int width, int height,
                            const MonitorChoiceInfo& monitor) {
  if (monitor.bounds_width <= 0 || monitor.bounds_height <= 0) {
    return;
  }
  const int clamped_width = std::min(std::max(1, width), monitor.bounds_width);
  const int clamped_height = std::min(std::max(1, height), monitor.bounds_height);
  const int max_x =
      std::max(monitor.bounds_left, monitor.bounds_left + monitor.bounds_width - clamped_width);
  const int max_y =
      std::max(monitor.bounds_top, monitor.bounds_top + monitor.bounds_height - clamped_height);
  x = std::clamp(x, monitor.bounds_left, max_x);
  y = std::clamp(y, monitor.bounds_top, max_y);
}

char ascii_lower_char(char c) {
  return (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c;
}

bool ascii_equals_ignore_case(std::string_view left, std::string_view right) {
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

std::string trim_text(std::string_view text) {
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

std::filesystem::path path_from_utf8(const std::string& text) {
  try {
#if defined(__cpp_char8_t)
    return std::filesystem::path(std::u8string(text.begin(), text.end()));
#else
    return std::filesystem::u8path(text);
#endif
  } catch (...) {
    return {};
  }
}

}  // namespace

// ----------------------------------------------------------- shared pieces

bool SettingsUi::add_row_custom(CardContext& card, const std::string& label,
                                const std::string& hint, int requested_control_width,
                                int control_height, bool enabled, Rect& out_control_rect) {
  const int inner = std::max(p(metrics::kMinRowWidth), card.inner_width);
  const metrics::RowPlacement place = metrics::row(dpi_, inner, requested_control_width, rtl());
  const int label_h = std::max(
      1, measurer_.measure(label, body_font(), dpi_, place.label_width, true).height);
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
  out_control_rect = Rect{card.inner_x + place.control_x, y, place.control_width, control_height};
  return enabled;
}

void SettingsUi::draw_text_field(const std::string& id, const Rect& rect, const std::string& text,
                                 bool enabled, const std::string& accessible_name, int layer) {
  const float radius = static_cast<float>(p(6));
  const bool focused = focused_id_ == id;
  scene_.fill_rounded(rect, radius, enabled ? palette_.field : palette_.disabled_fill, active_clip_);
  scene_.stroke_rounded(rect, radius,
                        focused ? palette_.accent
                                : (!enabled ? palette_.disabled_border : palette_.control_border),
                        static_cast<float>(std::max(1, p(1))), active_clip_);
  const bool input_rtl = contains_rtl_text(text);
  const Rect text_rect{rect.x + p(8), rect.y, std::max(0, rect.width - p(16)), rect.height};
  if (!text.empty()) {
    scene_.text(text_rect, text, body_font(), enabled ? palette_.text : palette_.disabled_text,
                input_rtl ? TextAlign::Right : TextAlign::Left, TextVAlign::Center, input_rtl,
                false, true, active_clip_);
  }
  if (focused && enabled) {
    const int text_w = measurer_.measure(text, body_font(), dpi_, 0, false).width;
    const int caret_x =
        input_rtl ? std::clamp(rect.right() - p(8) - text_w - p(1), rect.x + p(4), rect.right() - p(5))
                  : std::clamp(rect.x + p(8) + text_w + p(1), rect.x + p(4), rect.right() - p(5));
    const int caret_h = p(18);
    scene_.fill_rect(Rect{caret_x, rect.y + (rect.height - caret_h) / 2, std::max(1, p(1)),
                          caret_h},
                     palette_.text, active_clip_);
  }
  if (focused && enabled) {
    draw_focus_ring(id, rect, palette_.focus_ring, radius);
  }
  add_hit(id, rect, enabled, true, layer);
  add_accessible(id, accessible_name, AccessibleRole::Edit, rect, enabled, true);
  control_texts_[id] = text;
}

void SettingsUi::add_hotkey_box(const Rect& rect, const std::string& id, const std::string& display,
                                bool pending, const std::string& accessible_name) {
  const float radius = static_cast<float>(p(6));
  const bool focused = focused_id_ == id;
  scene_.fill_rounded(rect, radius, palette_.field, active_clip_);
  scene_.stroke_rounded(rect, radius, focused ? palette_.accent : palette_.control_border,
                        static_cast<float>(std::max(1, p(1))), active_clip_);
  const std::string shown = pending ? std::string("…") : display;
  scene_.text(rect, shown, body_font(), palette_.text, TextAlign::Center, TextVAlign::Center, false,
              false, true, active_clip_);
  if (focused) {
    draw_focus_ring(id, rect, palette_.focus_ring, radius);
  }
  add_hit(id, rect, true, true, kBaseLayer);
  add_accessible(id, accessible_name, AccessibleRole::Edit, rect, true, true);
  control_texts_[id] = shown;
}

cs::HotkeySettings* SettingsUi::hotkey_for_control(const std::string& id) {
  if (id == "shortcuts.showHide") {
    return &edit_.hotkeys.show_hide;
  }
  if (id == "shortcuts.toggleClickThrough") {
    return &edit_.hotkeys.toggle_click_through;
  }
  if (id == "shortcuts.openSettings") {
    return &edit_.hotkeys.open_settings;
  }
  return nullptr;
}

std::string SettingsUi::hotkey_warning(const cs::HotkeySettings* hotkey) {
  if (hotkey == nullptr) {
    return {};
  }
  const int key = hotkey->virtual_key;
  const int modifiers = hotkey->modifiers;
  if (key == 0) {
    return {};
  }
  if (!is_bindable_key(key)) {
    return t("shortcuts.warning.key");
  }
  if (!is_usable_combination(modifiers, key)) {
    return t("shortcuts.warning.modifier");
  }
  for (const cs::NamedHotkey& pair : cs::all_hotkeys(edit_)) {
    if (pair.hotkey != hotkey && pair.hotkey->enabled && !pair.hotkey->is_empty() &&
        pair.hotkey->modifiers == modifiers && pair.hotkey->virtual_key == key) {
      return t("shortcuts.warning.own");
    }
  }
  bool registered_by_live = false;
  for (const cs::NamedHotkey& pair : cs::all_hotkeys(live_)) {
    if (pair.hotkey->enabled && !pair.hotkey->is_empty() &&
        pair.hotkey->modifiers == modifiers && pair.hotkey->virtual_key == key) {
      registered_by_live = true;
    }
  }
  if (!registered_by_live && callbacks_.hotkey_availability_probe) {
    const int cache_key = ((modifiers & 0x0F) << 24) | (key & 0xFFFF);
    auto cached = hotkey_probe_cache_.find(cache_key);
    bool available = true;
    if (cached != hotkey_probe_cache_.end()) {
      available = cached->second;
    } else {
      available = callbacks_.hotkey_availability_probe(modifiers, key);
      hotkey_probe_cache_[cache_key] = available;
    }
    if (!available) {
      return t("shortcuts.warning.taken");
    }
  }
  return {};
}

bool SettingsUi::hotkey_key_down(int virtual_key, int modifiers, bool modifier_key,
                                 bool any_modifier_held) {
  (void)any_modifier_held;
  if (dialog_ != SettingsDialog::None || !open_combo_id_.empty()) {
    return false;
  }
  cs::HotkeySettings* hotkey = hotkey_for_control(focused_id_);
  if (hotkey == nullptr) {
    return false;
  }
  // Tab (0x09) leaves the box so the window stays keyboard navigable.
  if (virtual_key == 0x09) {
    return false;
  }
  if (virtual_key == 0x1B || virtual_key == 0x08 || virtual_key == 0x2E) {
    hotkey->enabled = false;
    hotkey->modifiers = 0;
    hotkey->virtual_key = 0;
    hotkey->display.reset();
    hotkey_modifier_pending_id_.clear();
    hotkey_probe_cache_.clear();
    changed();
    return true;
  }
  if (modifier_key) {
    hotkey_modifier_pending_id_ = focused_id_;
    return true;
  }
  hotkey_modifier_pending_id_.clear();
  hotkey_probe_cache_.clear();
  hotkey->modifiers = modifiers & 0x0F;
  hotkey->virtual_key = virtual_key;
  hotkey->enabled = true;
  hotkey->display = format_hotkey(hotkey->modifiers, virtual_key);
  changed();
  return true;
}

bool SettingsUi::hotkey_key_up(int virtual_key, int modifiers_held, bool win_down) {
  (void)virtual_key;
  if (hotkey_modifier_pending_id_.empty()) {
    return false;
  }
  if ((modifiers_held & 0x0F) != 0 || win_down) {
    return false;
  }
  hotkey_modifier_pending_id_.clear();
  return true;
}

void SettingsUi::report_startup_registration(bool succeeded) {
  startup_registration_failed_ = !succeeded;
}

// ------------------------------------------------------- message dialog

void SettingsUi::open_message_dialog(MessageDialogState state) {
  focus_before_dialog_ = focused_id_;
  message_dialog_ = std::move(state);
  dialog_ = SettingsDialog::Message;
  focused_id_ = "dialog.message.ok";
  pressed_id_.clear();
  hover_id_.clear();
  open_combo_id_.clear();
  hotkey_modifier_pending_id_.clear();
}

void SettingsUi::show_message(std::string title, std::string message, std::string primary_caption,
                              bool warning, std::function<void()> on_primary,
                              std::string cancel_caption) {
  MessageDialogState state;
  state.title = std::move(title);
  state.message = std::move(message);
  state.primary_caption = std::move(primary_caption);
  state.cancel_caption = std::move(cancel_caption);
  state.warning = warning;
  state.on_primary = std::move(on_primary);
  open_message_dialog(std::move(state));
}

void SettingsUi::build_message_dialog(int client_width, int client_height) {
  scene_.fill_rect(Rect{0, 0, client_width, client_height}, palette_.scrim, nullptr);
  const int padding = p(22);
  const int gap = p(8);
  const int button_gap = p(10);
  const int button_height = p(34);
  const bool has_cancel = !message_dialog_.cancel_caption.empty();
  const int ok_w = button_width_for(message_dialog_.primary_caption, 92);
  const int cancel_w = has_cancel ? button_width_for(message_dialog_.cancel_caption, 92) : 0;
  const int total_buttons = ok_w + (has_cancel ? cancel_w + gap : 0);
  int message_width = p(430);
  int panel_width = std::max(message_width, total_buttons) + padding * 2;
  panel_width = std::min(panel_width, std::max(p(240), client_width - p(24)));
  const int inner_width = std::max(p(120), panel_width - padding * 2);
  message_width = std::min(message_width, inner_width);
  const int title_h = std::max(1, measurer_.measure(message_dialog_.title, body_strong_font(), dpi_,
                                                    inner_width, true).height);
  const int message_h = std::max(1, measurer_.measure(message_dialog_.message, body_font(), dpi_,
                                                      message_width, true).height);
  const int panel_height =
      padding + title_h + p(8) + message_h + button_gap + button_height + padding;
  const int panel_x = (client_width - panel_width) / 2;
  const int panel_y = std::max(p(8), (client_height - panel_height) / 2);
  const Rect panel{panel_x, panel_y, panel_width, panel_height};
  scene_.fill_rounded(panel, static_cast<float>(p(10)), palette_.page, nullptr);
  scene_.stroke_rounded(panel, static_cast<float>(p(10)), palette_.divider,
                        static_cast<float>(std::max(1, p(1))), nullptr);
  const TextAlign align = rtl() ? TextAlign::Right : TextAlign::Left;
  scene_.text(Rect{panel_x + padding, panel_y + padding, inner_width, title_h},
              message_dialog_.title, body_strong_font(), palette_.text, align, TextVAlign::Top, rtl(),
              true, false, nullptr);
  const int message_y = panel_y + padding + title_h + p(8);
  scene_.text(Rect{panel_x + padding, message_y, message_width, message_h},
              message_dialog_.message, body_font(),
              message_dialog_.warning ? palette_.warning : palette_.text, align, TextVAlign::Top,
              rtl(), true, false, nullptr);
  const int button_y = message_y + message_h + button_gap;

  Rect ok_rect;
  Rect cancel_rect;
  if (rtl()) {
    ok_rect = Rect{panel_x + padding, button_y, ok_w, button_height};
    if (has_cancel) {
      cancel_rect = Rect{panel_x + padding + ok_w + gap, button_y, cancel_w, button_height};
    }
  } else {
    const int start = panel_x + panel_width - padding - total_buttons;
    if (has_cancel) {
      cancel_rect = Rect{start, button_y, cancel_w, button_height};
    }
    ok_rect = Rect{start + (has_cancel ? cancel_w + gap : 0), button_y, ok_w, button_height};
  }

  if (has_cancel) {
    add_button("dialog.message.cancel", cancel_rect, message_dialog_.cancel_caption, false, true,
               [this] {
                 const MessageDialogState state = message_dialog_;
                 close_dialog();
                 if (state.on_cancel) {
                   state.on_cancel();
                 }
               },
               kDialogLayer);
  }
  add_button("dialog.message.ok", ok_rect, message_dialog_.primary_caption, true, true,
             [this] {
               const MessageDialogState state = message_dialog_;
               close_dialog();
               if (state.on_primary) {
                 state.on_primary();
               }
             },
             kDialogLayer);
}

// -------------------------------------------------------------- operations

std::string SettingsUi::joined_notes(const std::vector<std::string>& notes) const {
  std::string joined;
  for (std::size_t i = 0; i < notes.size() && i < 6; ++i) {
    if (i > 0) {
      joined += "\n";
    }
    joined += notes[i];
  }
  return joined;
}

void SettingsUi::open_restore_defaults_dialog() {
  show_message(t("about.restore.title"), t("about.restore.confirm"), t("footer.ok"), false,
               [this] { restore_all_defaults(); }, t("footer.cancel"));
}

void SettingsUi::restore_all_defaults() {
  cs::restore_defaults(edit_);
  edit_analog_ = cs::AnalogClockSettings{};
  position_edited_ = true;
  startup_registration_failed_ = false;
  changed();
}

bool SettingsUi::page_has_resettable_fields(SettingsPage page) const {
  switch (page) {
    case SettingsPage::General:
    case SettingsPage::Appearance:
    case SettingsPage::DateTime:
    case SettingsPage::Displays:
    case SettingsPage::Behaviour:
    case SettingsPage::Shortcuts:
    case SettingsPage::Startup:
      return true;
    default:
      return false;
  }
}

void SettingsUi::reset_current_page() {
  if (!page_has_resettable_fields(page_)) {
    return;
  }
  const cs::AppSettings defaults = cs::create_default_settings();
  switch (page_) {
    case SettingsPage::General:
      edit_analog_ = cs::AnalogClockSettings{};
      edit_.clock.show_clock = defaults.clock.show_clock;
      edit_.clock.numerals = defaults.clock.numerals;
      edit_.window.always_on_top = defaults.window.always_on_top;
      edit_.window.click_through = defaults.window.click_through;
      edit_.window.position_locked = defaults.window.position_locked;
      edit_.startup.raise_over_fullscreen = defaults.startup.raise_over_fullscreen;
      break;
    case SettingsPage::Appearance:
      edit_.appearance = defaults.appearance;
      edit_.active_preset = defaults.active_preset;
      edit_.clock.font_family = defaults.clock.font_family;
      edit_.clock.font_size = defaults.clock.font_size;
      edit_.clock.font_weight = defaults.clock.font_weight;
      edit_.clock.color = defaults.clock.color;
      edit_.clock.alignment = defaults.clock.alignment;
      edit_.dates.persian.font_family = defaults.dates.persian.font_family;
      edit_.dates.persian.font_size = defaults.dates.persian.font_size;
      edit_.dates.persian.font_weight = defaults.dates.persian.font_weight;
      edit_.dates.persian.color = defaults.dates.persian.color;
      edit_.dates.gregorian.font_family = defaults.dates.gregorian.font_family;
      edit_.dates.gregorian.font_size = defaults.dates.gregorian.font_size;
      edit_.dates.gregorian.font_weight = defaults.dates.gregorian.font_weight;
      edit_.dates.gregorian.color = defaults.dates.gregorian.color;
      break;
    case SettingsPage::DateTime:
      edit_.clock.use_24_hour = defaults.clock.use_24_hour;
      edit_.clock.show_seconds = defaults.clock.show_seconds;
      edit_.clock.colon_blink = defaults.clock.colon_blink;
      edit_.clock.designator = defaults.clock.designator;
      edit_.clock.numerals = defaults.clock.numerals;
      edit_.dates.persian.visible = defaults.dates.persian.visible;
      edit_.dates.persian.format = defaults.dates.persian.format;
      edit_.dates.persian.numerals = defaults.dates.persian.numerals;
      edit_.dates.gregorian.visible = defaults.dates.gregorian.visible;
      edit_.dates.gregorian.format = defaults.dates.gregorian.format;
      edit_.dates.gregorian.numerals = defaults.dates.gregorian.numerals;
      edit_.dates.order = defaults.dates.order;
      break;
    case SettingsPage::Displays:
      edit_.monitor = defaults.monitor;
      position_edited_ = true;
      break;
    case SettingsPage::Behaviour:
      edit_.window.auto_hide_enabled = defaults.window.auto_hide_enabled;
      edit_.window.hidden_for_processes = defaults.window.hidden_for_processes;
      edit_.window.auto_hide_delay_seconds = defaults.window.auto_hide_delay_seconds;
      behaviour_entry_.clear();
      behaviour_selected_ = -1;
      behaviour_list_scroll_ = 0;
      break;
    case SettingsPage::Shortcuts:
      edit_.hotkeys = defaults.hotkeys;
      hotkey_modifier_pending_id_.clear();
      hotkey_probe_cache_.clear();
      break;
    case SettingsPage::Startup:
      edit_.startup.run_at_windows_startup = defaults.startup.run_at_windows_startup;
      edit_.startup.startup_delay_seconds = defaults.startup.startup_delay_seconds;
      startup_registration_failed_ = false;
      break;
    default:
      return;
  }
  changed();
}

void SettingsUi::export_settings() {
  if (!callbacks_.choose_export_path || !callbacks_.data_directory_provider) {
    return;
  }
  const std::optional<std::string> path = callbacks_.choose_export_path();
  if (!path.has_value() || path->empty()) {
    return;
  }
  const cs::SettingsStore store(path_from_utf8(callbacks_.data_directory_provider()));
  std::string error;
  if (store.export_to(edit_, path_from_utf8(*path), &error)) {
    status_override_ = f("footer.exported", {*path});
  } else {
    show_message(t("dialog.export.failed.title"),
                 f("dialog.export.failed",
                   {error.empty() ? std::string("The file could not be written.") : error}),
                 t("footer.ok"), true);
  }
}

void SettingsUi::import_settings() {
  if (!callbacks_.choose_import_path || !callbacks_.data_directory_provider) {
    return;
  }
  const std::optional<std::string> path = callbacks_.choose_import_path();
  if (!path.has_value() || path->empty()) {
    return;
  }
  const cs::SettingsStore store(path_from_utf8(callbacks_.data_directory_provider()));
  std::string error;
  std::vector<std::string> notes;
  std::optional<cs::AppSettings> imported =
      store.import_from_file(path_from_utf8(*path), &error, &notes);
  if (!imported.has_value()) {
    show_message(t("dialog.import.failed.title"), f("dialog.import.invalid", {error}),
                 t("footer.ok"), true);
    return;
  }
  edit_ = *imported;
  position_edited_ = true;
  changed();
  clear_history();
  const std::string summary =
      notes.empty() ? t("dialog.import.done") : f("dialog.import.repairs", {joined_notes(notes)});
  show_message(t("dialog.import.summary"), summary, t("footer.ok"), false);
}

// ------------------------------------------------------------ Behaviour helpers

bool SettingsUi::behaviour_can_add() const {
  const std::string name = trim_text(behaviour_entry_);
  if (name.empty()) {
    return false;
  }
  for (const std::string& existing : edit_.window.hidden_for_processes) {
    if (ascii_equals_ignore_case(existing, name)) {
      return false;
    }
  }
  return true;
}

void SettingsUi::add_behaviour_process() {
  if (!edit_.window.auto_hide_enabled || !behaviour_can_add()) {
    return;
  }
  const std::string name = trim_text(behaviour_entry_);
  edit_.window.hidden_for_processes.push_back(name);
  behaviour_entry_.clear();
  behaviour_selected_ = static_cast<int>(edit_.window.hidden_for_processes.size()) - 1;
  update_behaviour_selection(behaviour_selected_);
  changed();
}

void SettingsUi::remove_selected_behaviour_process() {
  if (!edit_.window.auto_hide_enabled) {
    return;
  }
  const int count = static_cast<int>(edit_.window.hidden_for_processes.size());
  if (behaviour_selected_ < 0 || behaviour_selected_ >= count) {
    return;
  }
  edit_.window.hidden_for_processes.erase(
      edit_.window.hidden_for_processes.begin() + behaviour_selected_);
  const int next_count = count - 1;
  if (next_count <= 0) {
    behaviour_selected_ = -1;
  } else {
    behaviour_selected_ = std::min(behaviour_selected_, next_count - 1);
  }
  update_behaviour_selection(behaviour_selected_);
  changed();
}

void SettingsUi::update_behaviour_selection(int index) {
  const int count = static_cast<int>(edit_.window.hidden_for_processes.size());
  if (count <= 0) {
    behaviour_selected_ = -1;
    behaviour_list_scroll_ = 0;
    return;
  }
  behaviour_selected_ = std::clamp(index, 0, count - 1);
  if (!behaviour_list_rect_.empty() && behaviour_list_item_height_ > 0) {
    const int visible =
        std::max(1, (behaviour_list_rect_.height - p(4)) / behaviour_list_item_height_);
    if (behaviour_selected_ < behaviour_list_scroll_) {
      behaviour_list_scroll_ = behaviour_selected_;
    }
    if (behaviour_selected_ >= behaviour_list_scroll_ + visible) {
      behaviour_list_scroll_ = behaviour_selected_ - visible + 1;
    }
    behaviour_list_scroll_ =
        std::clamp(behaviour_list_scroll_, 0, std::max(0, count - visible));
  }
}

int SettingsUi::behaviour_index_at_y(int y) const {
  if (behaviour_list_rect_.empty() || behaviour_list_item_height_ <= 0) {
    return -1;
  }
  const int visible =
      std::max(1, (behaviour_list_rect_.height - p(4)) / behaviour_list_item_height_);
  const int row = (y - (behaviour_list_rect_.y + p(2))) / behaviour_list_item_height_;
  if (row < 0 || row >= visible) {
    return -1;
  }
  const int index = behaviour_list_scroll_ + row;
  const int count = static_cast<int>(edit_.window.hidden_for_processes.size());
  if (index < 0 || index >= count) {
    return -1;
  }
  return index;
}

// ------------------------------------------------------------------ pages

void SettingsUi::build_datetime_page() {
  const core::DateTime now =
      callbacks_.now_provider ? callbacks_.now_provider() : core::DateTime(2026, 1, 1);
  const std::string today = core::formatting::format_persian_date(now, edit_.dates.persian) +
                            "  /  " +
                            core::formatting::format_gregorian_date(now, edit_.dates.gregorian);
  {
    CardContext card = begin_card();
    add_section_title(card, t("section.today"));
    add_paragraph(card, today);
    end_card(card);
  }
  const std::vector<std::string> digits = {
      describe(NumeralSystem::Latin, language_), describe(NumeralSystem::Persian, language_)};

  // Time card.
  {
    CardContext card = begin_card();
    add_section_title(card, t("section.time"));
    add_row_combo(card, "datetime.format", t("datetime.format"), "",
                  {t("datetime.format.hour24"), t("datetime.format.hour12")},
                  edit_.clock.use_24_hour ? 0 : 1, 16, true, [this](int index) {
                    edit_.clock.use_24_hour = index == 0;
                    changed();
                  });
    add_check_block(card, "datetime.showSeconds", t("datetime.showSeconds"),
                    edit_.clock.show_seconds, true, [this](bool value) {
                      edit_.clock.show_seconds = value;
                      changed();
                    });
    add_check_block(card, "datetime.colonBlink", t("datetime.colonBlink"),
                    edit_.clock.colon_blink, true, [this](bool value) {
                      edit_.clock.colon_blink = value;
                      changed();
                    });
    std::vector<std::string> designators;
    for (const cs::TimeDesignatorMode value :
         {cs::TimeDesignatorMode::None, cs::TimeDesignatorMode::Latin,
          cs::TimeDesignatorMode::Persian}) {
      designators.push_back(describe(value, language_));
    }
    add_row_radio_group(card, "datetime.designator", t("datetime.designator"),
                        t("datetime.designator.hint"), designators, {"none", "latin", "persian"},
                        static_cast<int>(edit_.clock.designator), !edit_.clock.use_24_hour,
                        [this](int index) {
                          edit_.clock.designator = static_cast<cs::TimeDesignatorMode>(index);
                        });
    add_row_radio_group(card, "datetime.digits", t("datetime.clockDigits"), "", digits,
                        {"latin", "persian"}, static_cast<int>(edit_.clock.numerals), true,
                        [this](int index) {
                          edit_.clock.numerals = static_cast<NumeralSystem>(index);
                        });
    end_card(card);
  }

  // Persian date card.
  {
    CardContext card = begin_card();
    add_section_title(card, t("section.persianDate"));
    add_check_block(card, "datetime.persian.show", t("persian.show"),
                    edit_.dates.persian.visible, true, [this](bool value) {
                      edit_.dates.persian.visible = value;
                      changed();
                    });
    std::vector<std::string> formats;
    for (const cs::PersianDateFormat value :
         {cs::PersianDateFormat::WeekdayDayMonthYear, cs::PersianDateFormat::DayMonthYear,
          cs::PersianDateFormat::DayMonth, cs::PersianDateFormat::Numeric}) {
      formats.push_back(describe(value, language_));
    }
    add_row_combo(card, "datetime.persian.format", t("persian.format"), "", formats,
                  static_cast<int>(edit_.dates.persian.format), 16, edit_.dates.persian.visible,
                  [this](int index) {
                    edit_.dates.persian.format = static_cast<cs::PersianDateFormat>(index);
                    changed();
                  });
    add_row_radio_group(card, "datetime.persian.language", t("persian.language"),
                        t("persian.language.hint"), digits, {"latin", "persian"},
                        static_cast<int>(edit_.dates.persian.numerals),
                        edit_.dates.persian.visible, [this](int index) {
                          edit_.dates.persian.numerals = static_cast<NumeralSystem>(index);
                        });
    end_card(card);
  }

  // Gregorian date card.
  {
    CardContext card = begin_card();
    add_section_title(card, t("section.gregorianDate"));
    add_check_block(card, "datetime.gregorian.show", t("gregorian.show"),
                    edit_.dates.gregorian.visible, true, [this](bool value) {
                      edit_.dates.gregorian.visible = value;
                      changed();
                    });
    std::vector<std::string> formats;
    for (const cs::GregorianDateFormat value :
         {cs::GregorianDateFormat::WeekdayMonthDayYear, cs::GregorianDateFormat::MonthDayYear,
          cs::GregorianDateFormat::DayMonthWeekday, cs::GregorianDateFormat::DayMonth,
          cs::GregorianDateFormat::Numeric, cs::GregorianDateFormat::Iso}) {
      formats.push_back(describe(value, language_));
    }
    add_row_combo(card, "datetime.gregorian.format", t("gregorian.format"), "", formats,
                  static_cast<int>(edit_.dates.gregorian.format), 16,
                  edit_.dates.gregorian.visible, [this](int index) {
                    edit_.dates.gregorian.format = static_cast<cs::GregorianDateFormat>(index);
                    changed();
                  });
    add_row_radio_group(card, "datetime.gregorian.language", t("gregorian.language"),
                        t("gregorian.language.hint"), digits, {"latin", "persian"},
                        static_cast<int>(edit_.dates.gregorian.numerals),
                        edit_.dates.gregorian.visible, [this](int index) {
                          edit_.dates.gregorian.numerals = static_cast<NumeralSystem>(index);
                        });
    end_card(card);
  }

  // Order card.
  {
    CardContext card = begin_card();
    add_section_title(card, t("section.order"));
    std::vector<std::string> orders;
    for (const cs::StackOrder value :
         {cs::StackOrder::TimeFirst, cs::StackOrder::PersianFirst,
          cs::StackOrder::GregorianFirst}) {
      orders.push_back(describe(value, language_));
    }
    add_row_combo(card, "datetime.order", t("datetime.order"), "", orders,
                  static_cast<int>(edit_.dates.order), 16, true, [this](int index) {
                    edit_.dates.order = static_cast<cs::StackOrder>(index);
                    changed();
                  });
    end_card(card);
  }
}

Size SettingsUi::clock_marker_size() const {
  if (callbacks_.clock_size_provider) {
    const Size provided = callbacks_.clock_size_provider();
    if (provided.width > 1 && provided.height > 1) {
      return provided;
    }
  }
  return Size{320, 200};
}

int SettingsUi::map_used_monitor_index() const {
  if (map_monitors_.empty()) {
    return -1;
  }
  auto primary_index = [this]() {
    for (int i = 0; i < static_cast<int>(map_monitors_.size()); ++i) {
      if (map_monitors_[static_cast<std::size_t>(i)].is_primary) {
        return i;
      }
    }
    return 0;
  };
  if (edit_.monitor.target == cs::MonitorTarget::Primary) {
    return primary_index();
  }
  std::string device;
  if (edit_.monitor.target_device_name.has_value() &&
      !edit_.monitor.target_device_name->empty()) {
    device = *edit_.monitor.target_device_name;
    if (callbacks_.canonical_monitor_device_name) {
      const std::string canonical = callbacks_.canonical_monitor_device_name(device);
      if (!canonical.empty()) {
        device = canonical;
      }
    }
  }
  if (!device.empty()) {
    for (int i = 0; i < static_cast<int>(map_monitors_.size()); ++i) {
      if (ascii_equals_ignore_case(map_monitors_[static_cast<std::size_t>(i)].device_name,
                                   device)) {
        return i;
      }
    }
  }
  if (edit_.monitor.x.has_value() && edit_.monitor.y.has_value()) {
    const Size clock = clock_marker_size();
    const int width = std::max(1, clock.width);
    const int height = std::max(1, clock.height);
    const int left = *edit_.monitor.x;
    const int top = *edit_.monitor.y;
    const int center_x = left + width / 2;
    const int center_y = top + height / 2;
    for (int i = 0; i < static_cast<int>(map_monitors_.size()); ++i) {
      if (monitor_contains_point(map_monitors_[static_cast<std::size_t>(i)], center_x,
                                 center_y)) {
        return i;
      }
    }
    for (int i = 0; i < static_cast<int>(map_monitors_.size()); ++i) {
      if (monitor_intersects_rect(map_monitors_[static_cast<std::size_t>(i)], left, top,
                                  left + width, top + height)) {
        return i;
      }
    }
  }
  return primary_index();
}

int SettingsUi::map_monitor_index_at(int virtual_x, int virtual_y) const {
  int best = -1;
  long long best_distance = -1;
  for (int i = 0; i < static_cast<int>(map_monitors_.size()); ++i) {
    const MonitorChoiceInfo& monitor = map_monitors_[static_cast<std::size_t>(i)];
    if (monitor.bounds_width <= 0 || monitor.bounds_height <= 0) {
      continue;
    }
    if (monitor_contains_point(monitor, virtual_x, virtual_y)) {
      return i;
    }
    const long long left = monitor.bounds_left;
    const long long top = monitor.bounds_top;
    const long long right = left + monitor.bounds_width;
    const long long bottom = top + monitor.bounds_height;
    const long long dx = virtual_x < left
                             ? left - virtual_x
                             : (virtual_x >= right ? virtual_x - right + 1 : 0);
    const long long dy =
        virtual_y < top ? top - virtual_y : (virtual_y >= bottom ? virtual_y - bottom + 1 : 0);
    const long long distance = (dx * dx) + (dy * dy);
    if (best < 0 || distance < best_distance) {
      best_distance = distance;
      best = i;
    }
  }
  return best;
}

bool SettingsUi::update_map_drag(int x, int y) {
  if (!active_map_marker_ || map_scale_ <= 0.0 || map_monitors_.empty()) {
    return false;
  }
  const double center_screen_x = static_cast<double>(x - map_drag_offset_x_);
  const double center_screen_y = static_cast<double>(y - map_drag_offset_y_);
  double center_vx = static_cast<double>(map_union_left_) +
                     (center_screen_x - map_origin_x_) / map_scale_;
  double center_vy = static_cast<double>(map_union_top_) +
                     (center_screen_y - map_origin_y_) / map_scale_;
  center_vx = std::clamp(center_vx, static_cast<double>(map_union_left_),
                         static_cast<double>(map_union_right_));
  center_vy = std::clamp(center_vy, static_cast<double>(map_union_top_),
                         static_cast<double>(map_union_bottom_));
  const int clock_width = std::max(1, map_clock_width_);
  const int clock_height = std::max(1, map_clock_height_);
  int new_x = static_cast<int>(std::lround(center_vx - static_cast<double>(clock_width) / 2.0));
  int new_y = static_cast<int>(std::lround(center_vy - static_cast<double>(clock_height) / 2.0));
  const int hovered = map_monitor_index_at(static_cast<int>(std::lround(center_vx)),
                                           static_cast<int>(std::lround(center_vy)));
  const int used = map_used_monitor_index();
  if (hovered >= 0 && edit_.monitor.keep_on_screen) {
    clamp_clock_to_monitor(new_x, new_y, clock_width, clock_height,
                           map_monitors_[static_cast<std::size_t>(hovered)]);
  }
  bool changed_edit = false;
  if (hovered >= 0 && hovered != used) {
    const MonitorChoiceInfo& monitor = map_monitors_[static_cast<std::size_t>(hovered)];
    if (edit_.monitor.target != cs::MonitorTarget::Automatic) {
      if (edit_.monitor.target != cs::MonitorTarget::Specific) {
        edit_.monitor.target = cs::MonitorTarget::Specific;
        changed_edit = true;
      }
    }
    if (edit_.monitor.target_device_name != monitor.device_name) {
      edit_.monitor.target_device_name = monitor.device_name;
      changed_edit = true;
    }
    if (edit_.monitor.target_friendly_name != monitor.friendly_name) {
      edit_.monitor.target_friendly_name = monitor.friendly_name;
      changed_edit = true;
    }
  }
  if (!edit_.monitor.x.has_value() || *edit_.monitor.x != new_x) {
    edit_.monitor.x = new_x;
    changed_edit = true;
  }
  if (!edit_.monitor.y.has_value() || *edit_.monitor.y != new_y) {
    edit_.monitor.y = new_y;
    changed_edit = true;
  }
  if (changed_edit) {
    position_edited_ = true;
    changed();
  }
  return changed_edit;
}

void SettingsUi::build_displays_map_card(const std::vector<MonitorChoiceInfo>& monitors) {
  map_panel_rect_ = Rect{};
  map_scale_ = 0.0;
  map_monitors_ = monitors;
  CardContext card = begin_card();
  add_section_title(card, t("displays.map.title"));
  add_paragraph(card, t("displays.map.hint"));
  const int panel_height = p(200);
  const int panel_y = place_item(card, panel_height);
  const Rect panel{card.inner_x, panel_y, card.inner_width, panel_height};
  const float radius = static_cast<float>(p(8));
  scene_.fill_rounded(panel, radius, palette_.page, active_clip_);
  scene_.stroke_rounded(panel, radius, palette_.divider, 1.0f, active_clip_);

  int union_left = 0;
  int union_top = 0;
  int union_right = 0;
  int union_bottom = 0;
  bool any = false;
  for (const MonitorChoiceInfo& monitor : monitors) {
    if (monitor.bounds_width <= 0 || monitor.bounds_height <= 0) {
      continue;
    }
    const int left = monitor.bounds_left;
    const int top = monitor.bounds_top;
    const int right = left + monitor.bounds_width;
    const int bottom = top + monitor.bounds_height;
    if (!any) {
      union_left = left;
      union_top = top;
      union_right = right;
      union_bottom = bottom;
      any = true;
    } else {
      union_left = std::min(union_left, left);
      union_top = std::min(union_top, top);
      union_right = std::max(union_right, right);
      union_bottom = std::max(union_bottom, bottom);
    }
  }
  if (!any) {
    const Rect text_rect{panel.x + p(12), panel.y, std::max(0, panel.width - p(24)), panel.height};
    scene_.text(text_rect, t("displays.map.none"), small_font(), palette_.muted, TextAlign::Center,
                TextVAlign::Center, rtl(), false, true, active_clip_);
    end_card(card);
    return;
  }

  const int pad = p(12);
  const int inner_w = std::max(1, panel.width - pad * 2);
  const int inner_h = std::max(1, panel.height - pad * 2);
  const double union_w = static_cast<double>(union_right - union_left);
  const double union_h = static_cast<double>(union_bottom - union_top);
  const double scale = std::max(
      0.0001, std::min(static_cast<double>(inner_w) / union_w, static_cast<double>(inner_h) / union_h));
  const double drawn_w = union_w * scale;
  const double drawn_h = union_h * scale;
  const double origin_x =
      static_cast<double>(panel.x) + (static_cast<double>(panel.width) - drawn_w) / 2.0;
  const double origin_y =
      static_cast<double>(panel.y) + (static_cast<double>(panel.height) - drawn_h) / 2.0;
  map_scale_ = scale;
  map_origin_x_ = origin_x;
  map_origin_y_ = origin_y;
  map_union_left_ = union_left;
  map_union_top_ = union_top;
  map_union_right_ = union_right;
  map_union_bottom_ = union_bottom;
  map_panel_rect_ = panel;
  const Size clock_size = clock_marker_size();
  map_clock_width_ = std::max(1, clock_size.width);
  map_clock_height_ = std::max(1, clock_size.height);
  const int used_index = map_used_monitor_index();

  for (std::size_t index = 0; index < monitors.size(); ++index) {
    const MonitorChoiceInfo& monitor = monitors[index];
    if (monitor.bounds_width <= 0 || monitor.bounds_height <= 0) {
      continue;
    }
    const int x0 = static_cast<int>(std::lround(
        origin_x + static_cast<double>(monitor.bounds_left - union_left) * scale));
    const int y0 = static_cast<int>(std::lround(
        origin_y + static_cast<double>(monitor.bounds_top - union_top) * scale));
    const int x1 = static_cast<int>(std::lround(
        origin_x + static_cast<double>(monitor.bounds_left + monitor.bounds_width - union_left) *
                       scale));
    const int y1 = static_cast<int>(std::lround(
        origin_y + static_cast<double>(monitor.bounds_top + monitor.bounds_height - union_top) *
                       scale));
    const Rect rect{x0, y0, std::max(1, x1 - x0), std::max(1, y1 - y0)};
    const bool used = static_cast<int>(index) == used_index;
    const std::string id = "displays.map.monitor." + std::to_string(index);
    const bool hovered = hover_id_ == id;
    scene_.fill_rounded(rect, static_cast<float>(p(6)),
                        used || hovered ? palette_.card_hover : palette_.field, active_clip_);
    const std::uint32_t border =
        used ? palette_.accent
             : (hovered || monitor.is_primary ? palette_.control_border_hover
                                              : palette_.control_border);
    scene_.stroke_rounded(rect, static_cast<float>(p(6)), border,
                          static_cast<float>(std::max(1, used ? p(2) : p(1))), active_clip_);
    const bool text_rtl = rtl();
    const TextAlign align = text_rtl ? TextAlign::Right : TextAlign::Left;
    const int inset = p(6);
    const Rect content{rect.x + inset, rect.y + p(4), std::max(0, rect.width - inset * 2),
                       std::max(0, rect.height - p(8))};
    if (content.width > 0 && content.height >= p(10)) {
      const int line1_h = std::min(content.height, p(15));
      scene_.text(Rect{content.x, content.y, content.width, line1_h}, monitor.friendly_name,
                  small_font(), palette_.text, align, TextVAlign::Top, text_rtl, false, true,
                  active_clip_);
      if (content.height >= p(28)) {
        const std::string size_text = std::to_string(monitor.bounds_width) + "×" +
                                      std::to_string(monitor.bounds_height);
        scene_.text(Rect{content.x, content.y + p(15), content.width, p(13)}, size_text,
                    small_font(), palette_.muted, align, TextVAlign::Top, false, false, true,
                    active_clip_);
      }
      std::string tags;
      if (monitor.is_primary) {
        tags = t("displays.map.primary");
      }
      if (used) {
        if (!tags.empty()) {
          tags += " · ";
        }
        tags += t("displays.map.used");
      }
      if (!tags.empty() && content.height >= p(42)) {
        scene_.text(Rect{content.x, content.y + p(29), content.width, p(13)}, tags, small_font(),
                    used ? palette_.accent : palette_.muted, align, TextVAlign::Top, text_rtl,
                    false, true, active_clip_);
      }
    }
    add_hit(id, rect, true, false, kBaseLayer);
    MonitorChoiceInfo monitor_copy = monitor;
    add_action(id, [this, monitor_copy] {
      position_edited_ = true;
      edit_.monitor.target = cs::MonitorTarget::Specific;
      edit_.monitor.target_device_name = monitor_copy.device_name;
      edit_.monitor.target_friendly_name = monitor_copy.friendly_name;
      edit_.monitor.x.reset();
      edit_.monitor.y.reset();
      changed();
    });
    const std::vector<std::string> arguments = {
        std::to_string(monitor.ordinal), monitor.friendly_name,
        std::to_string(monitor.bounds_width), std::to_string(monitor.bounds_height),
        std::to_string(static_cast<int>(std::lround(monitor.scale * 100.0)))};
    std::string accessible = f("displays.detected", arguments);
    if (monitor.is_primary) {
      accessible += " · " + t("displays.map.primary");
    }
    if (used) {
      accessible += " · " + t("displays.map.used");
    }
    add_accessible(id, accessible, AccessibleRole::Button, rect, true, false);
    row_labels_[id] = monitor.friendly_name;
  }

  const MonitorChoiceInfo* used_monitor =
      used_index >= 0 && used_index < static_cast<int>(monitors.size())
          ? &monitors[static_cast<std::size_t>(used_index)]
          : nullptr;
  int marker_x = 0;
  int marker_y = 0;
  bool have_marker = false;
  if (edit_.monitor.x.has_value() && edit_.monitor.y.has_value()) {
    marker_x = *edit_.monitor.x;
    marker_y = *edit_.monitor.y;
    have_marker = true;
  } else if (used_monitor != nullptr) {
    marker_x = std::max(used_monitor->work_left,
                        used_monitor->work_right - map_clock_width_ -
                            edit_.monitor.default_margin_right);
    marker_y =
        std::max(used_monitor->work_top, used_monitor->work_top + edit_.monitor.default_margin_top);
    have_marker = true;
  }
  if (have_marker && edit_.monitor.keep_on_screen && used_monitor != nullptr) {
    clamp_clock_to_monitor(marker_x, marker_y, map_clock_width_, map_clock_height_,
                           *used_monitor);
  }
  if (have_marker) {
    const double center_vx =
        static_cast<double>(marker_x) + static_cast<double>(map_clock_width_) / 2.0;
    const double center_vy =
        static_cast<double>(marker_y) + static_cast<double>(map_clock_height_) / 2.0;
    const int sx = static_cast<int>(std::lround(
        origin_x + (center_vx - static_cast<double>(union_left)) * scale));
    const int sy = static_cast<int>(std::lround(
        origin_y + (center_vy - static_cast<double>(union_top)) * scale));
    map_marker_screen_x_ = sx;
    map_marker_screen_y_ = sy;
    Rect clip = active_clip_ != nullptr ? intersect_rect(panel, *active_clip_) : panel;
    if (clip.width > 0 && clip.height > 0) {
      const int marker_radius = p(10);
      const Rect marker_rect{sx - marker_radius, sy - marker_radius, marker_radius * 2,
                             marker_radius * 2};
      scene_.fill_rounded(marker_rect, static_cast<float>(marker_radius), palette_.accent, &clip);
      scene_.stroke_rounded(marker_rect, static_cast<float>(marker_radius), palette_.on_accent,
                            static_cast<float>(std::max(1, p(2))), &clip);
      const ScenePoint hand1[2] = {
          ScenePoint{static_cast<float>(sx), static_cast<float>(sy)},
          ScenePoint{static_cast<float>(sx),
                     static_cast<float>(sy) - static_cast<float>(marker_radius) * 0.55f}};
      const ScenePoint hand2[2] = {
          ScenePoint{static_cast<float>(sx), static_cast<float>(sy)},
          ScenePoint{static_cast<float>(sx) + static_cast<float>(marker_radius) * 0.45f,
                     static_cast<float>(sy)}};
      scene_.polyline(hand1, 2, static_cast<float>(std::max(1, p(2))), palette_.on_accent, &clip);
      scene_.polyline(hand2, 2, static_cast<float>(std::max(1, p(2))), palette_.on_accent, &clip);
      const int hit_radius = p(16);
      const Rect hit = intersect_rect(
          Rect{sx - hit_radius, sy - hit_radius, hit_radius * 2, hit_radius * 2}, panel);
      if (hit.width > 0 && hit.height > 0) {
        add_hit("displays.map.marker", hit, true, false, kBaseLayer);
        add_accessible("displays.map.marker", t("displays.map.marker"), AccessibleRole::Button,
                       hit, true, false);
        row_labels_["displays.map.marker"] = t("displays.map.marker");
      }
    }
  }
  end_card(card);
}

void SettingsUi::build_displays_page() {
  const std::vector<MonitorChoiceInfo> monitors =
      callbacks_.monitors_provider ? callbacks_.monitors_provider() : std::vector<MonitorChoiceInfo>{};
  // The saved target may name a display Windows has renumbered since; show the
  // display that currently carries the same hardware identity as selected.
  std::string target_device;
  if (edit_.monitor.target_device_name.has_value() &&
      !edit_.monitor.target_device_name->empty()) {
    target_device = *edit_.monitor.target_device_name;
    if (callbacks_.canonical_monitor_device_name) {
      const std::string canonical = callbacks_.canonical_monitor_device_name(target_device);
      if (!canonical.empty()) {
        target_device = canonical;
      }
    }
  }

  // Monitor choice card.
  {
    CardContext card = begin_card();
    add_section_title(card, t("section.monitor"));
    std::vector<std::string> options;
    std::vector<int> codes;
    options.push_back(t("displays.choice.automatic"));
    codes.push_back(-2);
    options.push_back(t("displays.choice.primary"));
    codes.push_back(-3);
    for (int i = 0; i < static_cast<int>(monitors.size()); ++i) {
      const MonitorChoiceInfo& monitor = monitors[static_cast<std::size_t>(i)];
      const std::string percent =
          std::to_string(static_cast<int>(std::lround(monitor.scale * 100.0)));
      std::string caption = monitor.is_primary ? t("displays.monitor.primary") : std::string();
      caption += monitor.friendly_name + " · " + std::to_string(monitor.bounds_width) + "×" +
                 std::to_string(monitor.bounds_height) + " · " + percent + "%";
      options.push_back(caption);
      codes.push_back(i);
    }
    int selected = 0;
    if (edit_.monitor.target == cs::MonitorTarget::Primary) {
      selected = 1;
    } else if (edit_.monitor.target == cs::MonitorTarget::Specific) {
      if (!target_device.empty()) {
        for (int i = 0; i < static_cast<int>(monitors.size()); ++i) {
          if (ascii_equals_ignore_case(monitors[static_cast<std::size_t>(i)].device_name,
                                       target_device)) {
            selected = 2 + i;
            break;
          }
        }
      }
    }
    add_row_combo(card, "displays.placeOn", t("displays.placeOn"), t("displays.placeOn.hint"),
                  options, selected, 16, true, [this, monitors, codes](int index) {
                    if (index < 0 || index >= static_cast<int>(codes.size())) {
                      return;
                    }
                    position_edited_ = true;
                    const int code = codes[static_cast<std::size_t>(index)];
                    if (code >= 0) {
                      const MonitorChoiceInfo& monitor =
                          monitors[static_cast<std::size_t>(code)];
                      edit_.monitor.target = cs::MonitorTarget::Specific;
                      edit_.monitor.target_device_name = monitor.device_name;
                      edit_.monitor.target_friendly_name = monitor.friendly_name;
                      edit_.monitor.x.reset();
                      edit_.monitor.y.reset();
                    } else if (code == -3) {
                      edit_.monitor.target = cs::MonitorTarget::Primary;
                    } else {
                      edit_.monitor.target = cs::MonitorTarget::Automatic;
                    }
                    changed();
                  });
    end_card(card);
  }

  build_displays_map_card(monitors);

  // Detected displays card.
  {
    CardContext card = begin_card();
    add_section_title(card, t("section.detectedDisplays"));
    for (const MonitorChoiceInfo& monitor : monitors) {
      const std::vector<std::string> arguments = {
          std::to_string(monitor.ordinal),
          monitor.friendly_name,
          std::to_string(monitor.bounds_width),
          std::to_string(monitor.bounds_height),
          std::to_string(static_cast<int>(std::lround(monitor.scale * 100.0)))};
      std::string text = f("displays.detected", arguments);
      if (!target_device.empty() &&
          ascii_equals_ignore_case(monitor.device_name, target_device)) {
        text += "  " + t("displays.usedNow");
      }
      add_paragraph(card, text);
      const std::string work_label = t("displays.workAreaLabel");
      const std::string coords = f("displays.workArea",
                                   {std::to_string(monitor.work_left),
                                    std::to_string(monitor.work_top),
                                    std::to_string(monitor.work_right),
                                    std::to_string(monitor.work_bottom)});
      const FontStyle small = small_font();
      const int label_width =
          std::min(card.inner_width,
                   std::max(1, measurer_.measure(work_label, small, dpi_, 0, false).width));
      const int coords_width =
          std::min(card.inner_width,
                   std::max(1, measurer_.measure(coords, small, dpi_, 0, false).width));
      const int line_height =
          std::max(1, measurer_.measure(coords, small, dpi_, 0, false).height);
      const int gap = p(8);
      if (label_width + gap + coords_width <= card.inner_width) {
        const int line_y = place_item(card, line_height);
        if (rtl()) {
          scene_.text(Rect{card.inner_x, line_y, coords_width, line_height}, coords, small,
                      palette_.muted, TextAlign::Left, TextVAlign::Top, false, false, true,
                      active_clip_);
          scene_.text(Rect{card.inner_x + coords_width + gap, line_y,
                           std::max(1, card.inner_width - coords_width - gap), line_height},
                      work_label, small, palette_.muted, TextAlign::Right, TextVAlign::Top, true,
                      false, true, active_clip_);
        } else {
          scene_.text(Rect{card.inner_x, line_y, label_width, line_height}, work_label, small,
                      palette_.muted, TextAlign::Left, TextVAlign::Top, false, false, true,
                      active_clip_);
          scene_.text(Rect{card.inner_x + label_width + gap, line_y, coords_width, line_height},
                      coords, small, palette_.muted, TextAlign::Left, TextVAlign::Top, false,
                      false, true, active_clip_);
        }
      } else {
        add_paragraph(card, work_label);
        const int line_y = place_item(card, line_height);
        scene_.text(Rect{card.inner_x, line_y, card.inner_width, line_height}, coords, small,
                    palette_.muted, TextAlign::Left, TextVAlign::Top, false, false, true,
                    active_clip_);
      }
    }
    add_paragraph(card, t("native.displays.identityNote"));
    end_card(card);
  }

  // First placement card.
  {
    CardContext card = begin_card();
    add_section_title(card, t("section.firstPlacement"));
    add_paragraph(card, t("displays.firstPlacement.paragraph"));
    add_row_slider(card, "displays.marginRight", t("displays.marginRight"), "", cs::kMinMargin,
                   cs::kMaxMargin, edit_.monitor.default_margin_right, " px", true,
                   [this](double value) {
                     edit_.monitor.default_margin_right = round_px(value);
                   });
    add_row_slider(card, "displays.marginTop", t("displays.marginTop"), "", cs::kMinMargin,
                   cs::kMaxMargin, edit_.monitor.default_margin_top, " px", true,
                   [this](double value) { edit_.monitor.default_margin_top = round_px(value); });
    add_toggle_block(card, "displays.keepOnScreen", t("displays.keepOnScreen"),
                     t("displays.keepOnScreen.hint"), edit_.monitor.keep_on_screen, true,
                     [this](bool value) {
                       edit_.monitor.keep_on_screen = value;
                       changed();
                     });
    end_card(card);
  }

  // Actions card.
  {
    CardContext card = begin_card();
    add_section_title(card, t("section.actions"));
    const bool has_position = edit_.monitor.x.has_value() || edit_.monitor.y.has_value();
    const bool has_saved_display =
        has_position || edit_.monitor.target != cs::MonitorTarget::Automatic ||
        (edit_.monitor.target_device_name.has_value() &&
         !edit_.monitor.target_device_name->empty());
    add_action_row(card, "displays.moveDefault", t("displays.moveDefault"), has_position, [this] {
      position_edited_ = true;
      edit_.monitor.x.reset();
      edit_.monitor.y.reset();
      changed();
    });
    add_action_row(card, "displays.forgetSaved", t("displays.forgetSaved"), has_saved_display,
                   [this] {
                     position_edited_ = true;
                     edit_.monitor.x.reset();
                     edit_.monitor.y.reset();
                     edit_.monitor.target = cs::MonitorTarget::Automatic;
                     edit_.monitor.target_device_name.reset();
                     edit_.monitor.target_friendly_name.reset();
                     changed();
                   });
    end_card(card);
  }
}

void SettingsUi::build_behaviour_page() {
  CardContext card = begin_card();
  add_section_title(card, t("section.autoHide"));
  const bool auto_hide = edit_.window.auto_hide_enabled;
  add_toggle_block(card, "behaviour.autoHide", t("behaviour.autoHide"), "",
                   edit_.window.auto_hide_enabled, true, [this](bool value) {
                     edit_.window.auto_hide_enabled = value;
                     changed();
                   });

  const int gap = p(6);
  const int entry_height = p(30);
  const int entry_row_height = p(34);
  const int list_height = p(120);
  const int remove_height = p(32);
  const int column_height = entry_row_height + gap + list_height + gap + remove_height;
  const std::string row_label = t("behaviour.hiddenFor");
  Rect control_rect;
  add_row_custom(card, row_label, t("behaviour.hiddenFor.hint"), p(250), column_height, true,
                 control_rect);
  const int column_width = control_rect.width;
  const int x = control_rect.x;
  int y = control_rect.y;

  const int add_width = std::min(p(78), column_width);
  const int entry_width = std::max(p(40), column_width - p(86));
  Rect entry_rect;
  Rect add_rect;
  if (rtl()) {
    add_rect = Rect{x, y + p(1), add_width, p(32)};
    entry_rect = Rect{x + p(86), y + p(2), entry_width, entry_height};
  } else {
    entry_rect = Rect{x, y + p(2), entry_width, entry_height};
    add_rect = Rect{x + std::max(0, column_width - add_width), y + p(1), add_width, p(32)};
  }
  draw_text_field("behaviour.entry", entry_rect, behaviour_entry_, auto_hide, row_label,
                  kBaseLayer);
  const bool can_add = auto_hide && behaviour_can_add();
  add_button("behaviour.add", add_rect, t("behaviour.add"), false, can_add,
             [this] { add_behaviour_process(); });
  y += entry_row_height + gap;

  // Process list.
  const Rect list_rect{x, y, column_width, list_height};
  behaviour_list_rect_ = list_rect;
  behaviour_list_item_height_ = p(26);
  const int item_h = behaviour_list_item_height_;
  const int inner_h = std::max(1, list_height - p(4));
  const int visible_count = std::max(1, inner_h / item_h);
  const auto& processes = edit_.window.hidden_for_processes;
  const int count = static_cast<int>(processes.size());
  if (count == 0) {
    behaviour_selected_ = -1;
  } else if (behaviour_selected_ >= count) {
    behaviour_selected_ = count - 1;
  }
  behaviour_list_scroll_ =
      std::clamp(behaviour_list_scroll_, 0, std::max(0, count - visible_count));

  const float list_radius = static_cast<float>(p(6));
  scene_.fill_rounded(list_rect, list_radius,
                      auto_hide ? palette_.field : palette_.disabled_fill, active_clip_);
  scene_.stroke_rounded(
      list_rect, list_radius,
      focused_id_ == "behaviour.list" && auto_hide
          ? palette_.accent
          : (auto_hide ? palette_.control_border : palette_.disabled_border),
      static_cast<float>(std::max(1, p(1))), active_clip_);
  Rect list_clip = active_clip_ != nullptr ? intersect_rect(list_rect, *active_clip_) : list_rect;
  if (!list_clip.empty()) {
    for (int row = 0; row < visible_count; ++row) {
      const int index = behaviour_list_scroll_ + row;
      if (index < 0 || index >= count) {
        break;
      }
      const Rect item{list_rect.x + p(2), list_rect.y + p(2) + row * item_h,
                      std::max(0, list_rect.width - p(4)), item_h};
      const bool selected = index == behaviour_selected_ && auto_hide;
      if (selected) {
        scene_.fill_rect(item, palette_.accent_fill, &list_clip);
      }
      const std::string& name = processes[static_cast<std::size_t>(index)];
      scene_.text(Rect{item.x + p(6), item.y, std::max(0, item.width - p(12)), item_h}, name,
                  body_font(),
                  !auto_hide ? palette_.disabled_text
                             : (selected ? palette_.on_accent : palette_.text),
                  rtl() ? TextAlign::Right : TextAlign::Left, TextVAlign::Center, rtl(), false,
                  true, &list_clip);
    }
  }
  if (focused_id_ == "behaviour.list" && auto_hide) {
    draw_focus_ring("behaviour.list", list_rect, palette_.focus_ring, list_radius);
  }
  add_hit("behaviour.list", list_rect, auto_hide, true, kBaseLayer);
  add_accessible("behaviour.list", row_label, AccessibleRole::List, list_rect, auto_hide, true);
  y += list_height + gap;

  const bool can_remove = auto_hide && behaviour_selected_ >= 0 && behaviour_selected_ < count;
  const int remove_width =
      std::min(column_width, button_width_for(t("behaviour.remove"), 120));
  add_button("behaviour.remove", Rect{x, y, remove_width, remove_height}, t("behaviour.remove"),
             false, can_remove, [this] { remove_selected_behaviour_process(); });

  add_row_slider(card, "behaviour.wait", t("behaviour.wait"), t("behaviour.wait.hint"),
                 cs::kMinAutoHideDelaySeconds, cs::kMaxAutoHideDelaySeconds,
                 edit_.window.auto_hide_delay_seconds, " s", auto_hide, [this](double value) {
                   edit_.window.auto_hide_delay_seconds = round_px(value);
                 });

  std::vector<std::string> names;
  if (callbacks_.running_processes_provider) {
    names = callbacks_.running_processes_provider();
  }
  std::string names_text;
  int shown = 0;
  for (int i = 0; i < static_cast<int>(names.size()) && shown < 14; ++i) {
    const std::string& name = names[static_cast<std::size_t>(i)];
    if (ascii_equals_ignore_case(name, "[System Process]")) {
      continue;
    }
    if (shown > 0) {
      names_text += ", ";
    }
    names_text += name;
    ++shown;
  }
  add_paragraph(card, f("behaviour.running", {names_text}));
  end_card(card);
}

void SettingsUi::build_shortcuts_page() {
  CardContext card = begin_card();
  add_section_title(card, t("section.globalShortcuts"));

  const int warning_reserve =
      std::max({1, measurer_.measure(t("shortcuts.warning.modifier"), small_font(), dpi_,
                                     card.inner_width, true).height,
                measurer_.measure(t("shortcuts.warning.key"), small_font(), dpi_, card.inner_width,
                                  true).height,
                measurer_.measure(t("shortcuts.warning.own"), small_font(), dpi_, card.inner_width,
                                  true).height,
                measurer_.measure(t("shortcuts.warning.taken"), small_font(), dpi_,
                                  card.inner_width, true).height});

  const struct {
    const char* id;
    const char* label_key;
    cs::HotkeySettings* hotkey;
  } entries[3] = {
      {"shortcuts.showHide", "shortcuts.showHide", &edit_.hotkeys.show_hide},
      {"shortcuts.toggleClickThrough", "shortcuts.toggleClickThrough",
       &edit_.hotkeys.toggle_click_through},
      {"shortcuts.openSettings", "shortcuts.openSettings", &edit_.hotkeys.open_settings},
  };
  for (const auto& entry : entries) {
    const std::string label = t(entry.label_key);
    Rect control_rect;
    add_row_custom(card, label, "", p(190), p(30), true, control_rect);
    const cs::HotkeySettings* hotkey = entry.hotkey;
    const std::string display =
        hotkey->enabled && !hotkey->is_empty()
            ? format_hotkey(hotkey->modifiers, hotkey->virtual_key)
            : std::string();
    const bool pending = hotkey_modifier_pending_id_ == entry.id;
    add_hotkey_box(control_rect, entry.id, display, pending, label);
    const std::string warning = hotkey_warning(hotkey);
    const int warning_y = place_item(card, warning_reserve);
    if (!warning.empty()) {
      scene_.text(Rect{card.inner_x, warning_y, card.inner_width, warning_reserve}, warning,
                  small_font(), palette_.warning,
                  rtl() ? TextAlign::Right : TextAlign::Left, TextVAlign::Top, rtl(), true,
                  false, active_clip_);
    }
  }
  add_paragraph(card, t("shortcuts.hint"));
  end_card(card);
}

void SettingsUi::build_startup_page() {
  const bool portable = callbacks_.is_portable_provider ? callbacks_.is_portable_provider() : false;
  const std::string data_directory =
      callbacks_.data_directory_provider ? callbacks_.data_directory_provider() : std::string();
  const std::string executable_path =
      callbacks_.executable_path_provider ? callbacks_.executable_path_provider() : std::string();

  {
    CardContext card = begin_card();
    add_section_title(card, t("section.windowsStartup"));
    if (!portable) {
      const bool registered =
          callbacks_.startup_registered_provider ? callbacks_.startup_registered_provider() : false;
      add_toggle_block(card, "startup.runAtLogin", t("startup.runAtLogin"),
                       f("startup.runAtLogin.hint", {executable_path}),
                       edit_.startup.run_at_windows_startup, true, [this](bool value) {
                         edit_.startup.run_at_windows_startup = value;
                         startup_registration_failed_ = false;
                         changed();
                       });
      const std::string real_state =
          registered ? t("startup.registered") : t("startup.notRegistered");
      if (startup_registration_failed_) {
        add_paragraph(card, f("startup.registrationFailed", {real_state}), true);
      } else {
        add_paragraph(card, real_state);
      }
    } else {
      add_paragraph(card, t("startup.portable"), true);
    }
    add_row_slider(card, "startup.delay", t("startup.delay"), t("startup.delay.hint"),
                   cs::kMinStartupDelaySeconds, cs::kMaxStartupDelaySeconds,
                   edit_.startup.startup_delay_seconds, " s",
                   !portable && edit_.startup.run_at_windows_startup, [this](double value) {
                     edit_.startup.startup_delay_seconds = round_px(value);
                   });
    end_card(card);
  }

  {
    CardContext card = begin_card();
    add_section_title(card, t("section.modeAndFiles"));
    add_paragraph(card, portable ? f("startup.mode.portable", {data_directory})
                                 : f("startup.mode.standard", {data_directory}));
    add_action_row(card, "startup.openFolder", t("startup.openFolder"), true,
                   [this, data_directory] {
                     if (callbacks_.open_folder_requested) {
                       callbacks_.open_folder_requested(data_directory);
                     }
                   });
    end_card(card);
  }
}

void SettingsUi::build_backup_page() {
  CardContext card = begin_card();
  add_section_title(card, t("section.backupAndTransfer"));
  add_paragraph(card, t("startup.transfer.paragraph"));
  add_action_row(card, "startup.export", t("startup.export"), true,
                 [this] { export_settings(); });
  add_action_row(card, "startup.import", t("startup.import"), true,
                 [this] { import_settings(); });
  end_card(card);
}

void SettingsUi::build_language_page() {
  CardContext card = begin_card();
  add_section_title(card, t("section.interface"));
  add_row_combo(card, "general.language", t("general.interfaceLanguage"),
                t("general.interfaceLanguage.hint"),
                {t("language.english"), t("language.persian")},
                language_ == Language::Persian ? 1 : 0, 16, true,
                [this](int index) { handle_language_selected(index); });
  end_card(card);
}

void SettingsUi::build_about_page() {
  const bool portable = callbacks_.is_portable_provider ? callbacks_.is_portable_provider() : false;
  const std::string data_directory =
      callbacks_.data_directory_provider ? callbacks_.data_directory_provider() : std::string();

  {
    CardContext card = begin_card();
    add_section_title(card, t("section.version"));
    add_paragraph(card, t("app.name"));
    add_paragraph(card, f("about.version", {std::string(core::kVersion)}));
    add_paragraph(card, (portable ? t("about.mode.portable") : t("about.mode.standard")) +
                            f("about.settingsAt", {data_directory}));
    end_card(card);
  }

  {
    CardContext card = begin_card();
    add_section_title(card, t("section.cost"));
    add_paragraph(card, t("about.cost"));
    end_card(card);
  }

  {
    CardContext card = begin_card();
    add_section_title(card, t("section.calendarAccuracy"));
    add_paragraph(card, t("about.calendar"));
    end_card(card);
  }

  {
    CardContext card = begin_card();
    add_section_title(card, t("section.diagnostics"));
    add_action_row(card, "about.openLog", t("about.openLog"), true, [this, data_directory] {
      if (callbacks_.open_folder_requested) {
        callbacks_.open_folder_requested(data_directory);
      }
    });
    add_action_row(card, "about.restore", t("about.restore"), true,
                   [this] { open_restore_defaults_dialog(); });
    end_card(card);
  }
}

// ------------------------------------------------------------- colour dialog

namespace {

struct Rgb8 {
  int r = 0;
  int g = 0;
  int b = 0;
};

Rgb8 rgb_from_hsv(double hue, double saturation, double value) {
  double normalized = std::fmod(hue, 360.0);
  if (normalized < 0.0) {
    normalized += 360.0;
  }
  const double s = std::clamp(saturation, 0.0, 1.0);
  const double v = std::clamp(value, 0.0, 1.0);
  const double c = v * s;
  const double hp = normalized / 60.0;
  const double x = c * (1.0 - std::fabs(std::fmod(hp, 2.0) - 1.0));
  double r = 0.0;
  double g = 0.0;
  double b = 0.0;
  switch (static_cast<int>(std::floor(hp)) % 6) {
    case 0:
      r = c;
      g = x;
      break;
    case 1:
      r = x;
      g = c;
      break;
    case 2:
      g = c;
      b = x;
      break;
    case 3:
      g = x;
      b = c;
      break;
    case 4:
      r = x;
      b = c;
      break;
    default:
      r = c;
      b = x;
      break;
  }
  const double m = v - c;
  Rgb8 out;
  out.r = std::clamp(static_cast<int>(std::lround((r + m) * 255.0)), 0, 255);
  out.g = std::clamp(static_cast<int>(std::lround((g + m) * 255.0)), 0, 255);
  out.b = std::clamp(static_cast<int>(std::lround((b + m) * 255.0)), 0, 255);
  return out;
}

void hsv_from_rgb(int red, int green, int blue, double& hue, double& saturation, double& value) {
  const double r = static_cast<double>(red) / 255.0;
  const double g = static_cast<double>(green) / 255.0;
  const double b = static_cast<double>(blue) / 255.0;
  const double maximum = std::max({r, g, b});
  const double minimum = std::min({r, g, b});
  const double delta = maximum - minimum;
  value = maximum;
  saturation = maximum <= 0.0 ? 0.0 : delta / maximum;
  if (delta <= 0.0) {
    hue = 0.0;
    return;
  }
  if (maximum == r) {
    hue = 60.0 * std::fmod((g - b) / delta, 6.0);
  } else if (maximum == g) {
    hue = 60.0 * (((b - r) / delta) + 2.0);
  } else {
    hue = 60.0 * (((r - g) / delta) + 4.0);
  }
  if (hue < 0.0) {
    hue += 360.0;
  }
}

std::uint32_t rgb_to_argb(const Rgb8& rgb, int alpha) {
  return cs::color_from_argb(static_cast<std::uint8_t>(std::clamp(alpha, 0, 255)),
                             static_cast<std::uint8_t>(rgb.r), static_cast<std::uint8_t>(rgb.g),
                             static_cast<std::uint8_t>(rgb.b));
}

std::uint32_t visible_swatch_argb(std::uint32_t argb) {
  const int alpha = std::max(40, static_cast<int>(cs::color_alpha(argb)));
  return cs::color_from_argb(static_cast<std::uint8_t>(alpha), cs::color_red(argb),
                             cs::color_green(argb), cs::color_blue(argb));
}

}  // namespace

void SettingsUi::open_color_dialog(const std::string& control_id, const std::string& hex) {
  focus_before_dialog_ = focused_id_;
  color_dialog_ = ColorDialogState{};
  color_dialog_.control_id = control_id;
  set_color_dialog_from_argb(cs::parse_color_or(hex, 0xFFFFFFFFu));
  color_dialog_.original_argb = color_dialog_current_argb();
  color_drag_ = ColorDrag::None;
  dialog_ = SettingsDialog::Color;
  focused_id_ = "dialog.color.hex";
  pressed_id_.clear();
  hover_id_.clear();
  close_combo();
  hotkey_modifier_pending_id_.clear();
}

void SettingsUi::set_color_dialog_from_argb(std::uint32_t argb) {
  hsv_from_rgb(cs::color_red(argb), cs::color_green(argb), cs::color_blue(argb),
               color_dialog_.hue, color_dialog_.saturation, color_dialog_.value);
  color_dialog_.alpha = static_cast<int>(cs::color_alpha(argb));
  color_dialog_.hex_input = cs::color_to_hex(argb);
  color_dialog_.hex_valid = true;
}

std::uint32_t SettingsUi::color_dialog_current_argb() const {
  const Rgb8 rgb =
      rgb_from_hsv(color_dialog_.hue, color_dialog_.saturation, color_dialog_.value);
  return rgb_to_argb(rgb, color_dialog_.alpha);
}

void SettingsUi::sync_color_hex_from_state() {
  color_dialog_.hex_input = cs::color_to_hex(color_dialog_current_argb());
  color_dialog_.hex_valid = true;
}

void SettingsUi::validate_color_hex_input() {
  const std::optional<std::uint32_t> parsed = cs::try_parse_color(color_dialog_.hex_input);
  if (!parsed.has_value()) {
    color_dialog_.hex_valid = false;
    return;
  }
  color_dialog_.hex_valid = true;
  hsv_from_rgb(cs::color_red(*parsed), cs::color_green(*parsed), cs::color_blue(*parsed),
               color_dialog_.hue, color_dialog_.saturation, color_dialog_.value);
  color_dialog_.alpha = static_cast<int>(cs::color_alpha(*parsed));
}

void SettingsUi::update_color_drag(int x, int y) {
  if (dialog_ != SettingsDialog::Color) {
    return;
  }
  if (color_drag_ == ColorDrag::SaturationValue) {
    const Rect& rect = color_dialog_.sv_rect;
    if (rect.empty()) {
      return;
    }
    color_dialog_.saturation =
        std::clamp(static_cast<double>(x - rect.x) / std::max(1, rect.width), 0.0, 1.0);
    color_dialog_.value =
        1.0 - std::clamp(static_cast<double>(y - rect.y) / std::max(1, rect.height), 0.0, 1.0);
    sync_color_hex_from_state();
  } else if (color_drag_ == ColorDrag::Hue) {
    const Rect& rect = color_dialog_.hue_rect;
    if (rect.empty()) {
      return;
    }
    const double fraction =
        std::clamp(static_cast<double>(y - rect.y) / std::max(1, rect.height), 0.0, 1.0);
    color_dialog_.hue = std::clamp(fraction * 360.0, 0.0, 359.999);
    sync_color_hex_from_state();
  } else if (color_drag_ == ColorDrag::Alpha) {
    const Rect& rect = color_dialog_.alpha_track;
    if (rect.empty()) {
      return;
    }
    const double fraction =
        std::clamp(static_cast<double>(x - rect.x) / std::max(1, rect.width), 0.0, 1.0);
    color_dialog_.alpha = std::clamp(static_cast<int>(std::lround(fraction * 255.0)), 0, 255);
    sync_color_hex_from_state();
  }
}

bool SettingsUi::color_dialog_key(UiKey key, bool shift) {
  if (dialog_ != SettingsDialog::Color) {
    return false;
  }
  const std::string& id = focused_id_;
  if (id == "dialog.color.sv") {
    const double step = shift ? 0.1 : 0.02;
    bool handled = true;
    if (key == UiKey::Left) {
      color_dialog_.saturation = std::clamp(color_dialog_.saturation - step, 0.0, 1.0);
    } else if (key == UiKey::Right) {
      color_dialog_.saturation = std::clamp(color_dialog_.saturation + step, 0.0, 1.0);
    } else if (key == UiKey::Down) {
      color_dialog_.value = std::clamp(color_dialog_.value - step, 0.0, 1.0);
    } else if (key == UiKey::Up) {
      color_dialog_.value = std::clamp(color_dialog_.value + step, 0.0, 1.0);
    } else if (key == UiKey::Home) {
      color_dialog_.saturation = 0.0;
    } else if (key == UiKey::End) {
      color_dialog_.saturation = 1.0;
    } else {
      handled = false;
    }
    if (handled) {
      sync_color_hex_from_state();
      return true;
    }
    return false;
  }
  if (id == "dialog.color.hue") {
    const double step = shift ? 15.0 : 2.0;
    bool handled = true;
    if (key == UiKey::Up || key == UiKey::PageUp) {
      color_dialog_.hue = std::fmod(color_dialog_.hue - (key == UiKey::PageUp ? 30.0 : step) + 360.0, 360.0);
    } else if (key == UiKey::Down || key == UiKey::PageDown) {
      color_dialog_.hue = std::fmod(color_dialog_.hue + (key == UiKey::PageDown ? 30.0 : step), 360.0);
    } else if (key == UiKey::Home) {
      color_dialog_.hue = 0.0;
    } else if (key == UiKey::End) {
      color_dialog_.hue = 359.0;
    } else {
      handled = false;
    }
    if (handled) {
      sync_color_hex_from_state();
      return true;
    }
    return false;
  }
  if (id == "dialog.color.alpha") {
    const int step = shift ? 16 : 1;
    bool handled = true;
    if (key == UiKey::Left) {
      color_dialog_.alpha = std::clamp(color_dialog_.alpha - step, 0, 255);
    } else if (key == UiKey::Right) {
      color_dialog_.alpha = std::clamp(color_dialog_.alpha + step, 0, 255);
    } else if (key == UiKey::PageDown) {
      color_dialog_.alpha = std::clamp(color_dialog_.alpha - 32, 0, 255);
    } else if (key == UiKey::PageUp) {
      color_dialog_.alpha = std::clamp(color_dialog_.alpha + 32, 0, 255);
    } else if (key == UiKey::Home) {
      color_dialog_.alpha = 0;
    } else if (key == UiKey::End) {
      color_dialog_.alpha = 255;
    } else {
      handled = false;
    }
    if (handled) {
      sync_color_hex_from_state();
      return true;
    }
    return false;
  }
  return false;
}

void SettingsUi::add_recent_color(const std::string& hex) {
  const std::optional<std::uint32_t> parsed = cs::try_parse_color(hex);
  if (!parsed.has_value()) {
    return;
  }
  const std::string normalized = cs::color_to_hex(*parsed);
  recent_colors_.erase(std::remove(recent_colors_.begin(), recent_colors_.end(), normalized),
                       recent_colors_.end());
  recent_colors_.insert(recent_colors_.begin(), normalized);
  if (recent_colors_.size() > 8) {
    recent_colors_.resize(8);
  }
  if (callbacks_.recent_colors_changed) {
    callbacks_.recent_colors_changed(recent_colors_);
  }
}

void SettingsUi::apply_color_dialog() {
  if (dialog_ != SettingsDialog::Color || !color_dialog_.hex_valid) {
    return;
  }
  const std::optional<std::uint32_t> parsed = cs::try_parse_color(color_dialog_.hex_input);
  if (!parsed.has_value()) {
    return;
  }
  const std::string normalized = cs::color_to_hex(*parsed);
  const std::string control_id = color_dialog_.control_id;
  set_color_value(control_id, normalized);
  add_recent_color(normalized);
  close_dialog();
}

void SettingsUi::apply_recent_color(const std::string& hex) {
  if (dialog_ != SettingsDialog::Color) {
    return;
  }
  const std::optional<std::uint32_t> parsed = cs::try_parse_color(hex);
  if (!parsed.has_value()) {
    return;
  }
  set_color_dialog_from_argb(*parsed);
}

void SettingsUi::build_color_dialog(int client_width, int client_height) {
  scene_.fill_rect(Rect{0, 0, client_width, client_height}, palette_.scrim, nullptr);
  const int padding = p(22);
  const int section_gap = p(12);
  const int button_height = p(34);
  const int button_gap = p(10);
  const std::string title = t("dialog.color.title");
  const std::string ok_caption = t("footer.ok");
  const std::string cancel_caption = t("footer.cancel");
  const int ok_w = button_width_for(ok_caption, 92);
  const int cancel_w = button_width_for(cancel_caption, 92);
  const int panel_width =
      std::min(p(480), std::max(p(260), client_width - p(24)));
  const int inner_width = std::max(p(160), panel_width - padding * 2);
  const int title_h =
      std::max(1, measurer_.measure(title, body_strong_font(), dpi_, inner_width, true).height);
  const std::string invalid_text = t("dialog.color.invalid");
  const int error_h =
      std::max(1, measurer_.measure(invalid_text, small_font(), dpi_, inner_width, true).height);
  const int alpha_h = p(26);
  const int hex_h = p(30);
  const int recent_h = p(26);
  const int preview_swatch = p(34);
  const std::string current_label = t("dialog.color.current");
  const std::string new_label = t("dialog.color.new");
  const int preview_label_h =
      std::max({p(16),
                measurer_.measure(current_label, small_font(), dpi_, p(80), true).height,
                measurer_.measure(new_label, small_font(), dpi_, p(80), true).height});
  const int preview_w =
      std::max({preview_swatch, p(52),
                measurer_.measure(current_label, small_font(), dpi_, 0, false).width,
                measurer_.measure(new_label, small_font(), dpi_, 0, false).width});
  const int hue_w = p(22);
  const int gap_sv_hue = p(10);
  const int gap_hue_preview = p(14);
  const int fixed_height = padding * 2 + title_h + p(10) + section_gap * 3 + alpha_h + hex_h +
                           p(4) + error_h + recent_h + button_gap + button_height;
  const int sv_h = std::clamp(client_height - p(16) - fixed_height, p(80), p(150));
  const int sv_w = std::clamp(
      inner_width - gap_sv_hue - hue_w - gap_hue_preview - preview_w, p(80), p(200));
  const int panel_height = fixed_height + sv_h;
  const int panel_x = (client_width - panel_width) / 2;
  const int panel_y = std::max(p(8), (client_height - panel_height) / 2);
  const int inner_x = panel_x + padding;

  const Rect panel{panel_x, panel_y, panel_width, panel_height};
  scene_.fill_rounded(panel, static_cast<float>(p(10)), palette_.page, nullptr);
  scene_.stroke_rounded(panel, static_cast<float>(p(10)), palette_.divider,
                        static_cast<float>(std::max(1, p(1))), nullptr);
  const TextAlign align = rtl() ? TextAlign::Right : TextAlign::Left;
  scene_.text(Rect{inner_x, panel_y + padding, inner_width, title_h}, title, body_strong_font(),
              palette_.text, align, TextVAlign::Top, rtl(), true, false, nullptr);

  int y = panel_y + padding + title_h + p(10);
  int sv_x = 0;
  int hue_x = 0;
  int preview_x = 0;
  if (rtl()) {
    sv_x = inner_x + inner_width - sv_w;
    hue_x = sv_x - gap_sv_hue - hue_w;
    preview_x = hue_x - gap_hue_preview - preview_w;
  } else {
    sv_x = inner_x;
    hue_x = sv_x + sv_w + gap_sv_hue;
    preview_x = hue_x + hue_w + gap_hue_preview;
  }
  const Rect sv_rect{sv_x, y, sv_w, sv_h};
  const Rect hue_rect{hue_x, y, hue_w, sv_h};
  color_dialog_.sv_rect = sv_rect;
  color_dialog_.hue_rect = hue_rect;

  // Saturation/value square: hue strip across, then black value overlay.
  const int strips = 32;
  for (int i = 0; i < strips; ++i) {
    const double sat = 1.0 - (static_cast<double>(i) + 0.5) / static_cast<double>(strips);
    const Rgb8 rgb = rgb_from_hsv(color_dialog_.hue, sat, 1.0);
    const int x0 = sv_rect.x + (sv_rect.width * i) / strips;
    const int x1 = sv_rect.x + (sv_rect.width * (i + 1)) / strips;
    scene_.fill_rect(Rect{x0, sv_rect.y, std::max(1, x1 - x0), sv_rect.height},
                     rgb_to_argb(rgb, 255), &sv_rect);
  }
  for (int j = 0; j < strips; ++j) {
    const double alpha = (static_cast<double>(j) + 0.5) / static_cast<double>(strips);
    const int y0 = sv_rect.y + (sv_rect.height * j) / strips;
    const int y1 = sv_rect.y + (sv_rect.height * (j + 1)) / strips;
    scene_.fill_rect(
        Rect{sv_rect.x, y0, sv_rect.width, std::max(1, y1 - y0)},
        cs::color_from_argb(static_cast<std::uint8_t>(std::lround(alpha * 255.0)), 0, 0, 0),
        &sv_rect);
  }
  const int marker_x =
      sv_rect.x + static_cast<int>(std::lround(color_dialog_.saturation * sv_rect.width));
  const int marker_y =
      sv_rect.y + static_cast<int>(std::lround((1.0 - color_dialog_.value) * sv_rect.height));
  const int marker_size = p(14);
  const Rect marker{
      std::clamp(marker_x - marker_size / 2, sv_rect.x + p(1),
                 std::max(sv_rect.x + p(1), sv_rect.right() - p(1) - marker_size)),
      std::clamp(marker_y - marker_size / 2, sv_rect.y + p(1),
                 std::max(sv_rect.y + p(1), sv_rect.bottom() - p(1) - marker_size)),
      marker_size, marker_size};
  scene_.stroke_rounded(marker, static_cast<float>(marker_size) / 2.0f, 0xFFFFFFFFu,
                        static_cast<float>(std::max(1, p(2))), &sv_rect);
  scene_.stroke_rounded(inset_rect(marker, p(2), p(2)),
                        std::max(1.0f, static_cast<float>(marker_size - p(4)) / 2.0f),
                        0x99000000u, static_cast<float>(std::max(1, p(1))), &sv_rect);
  add_hit("dialog.color.sv", sv_rect, true, true, kDialogLayer);
  add_accessible("dialog.color.sv", t("dialog.color.saturation"), AccessibleRole::Slider,
                 sv_rect, true, true);
  draw_focus_ring("dialog.color.sv", sv_rect, palette_.focus_ring, static_cast<float>(p(4)));

  // Hue strip.
  const int hue_bands = 36;
  for (int i = 0; i < hue_bands; ++i) {
    const double hue = (static_cast<double>(i) + 0.5) / static_cast<double>(hue_bands) * 360.0;
    const Rgb8 rgb = rgb_from_hsv(hue, 1.0, 1.0);
    const int y0 = hue_rect.y + (hue_rect.height * i) / hue_bands;
    const int y1 = hue_rect.y + (hue_rect.height * (i + 1)) / hue_bands;
    scene_.fill_rect(Rect{hue_rect.x, y0, hue_rect.width, std::max(1, y1 - y0)},
                     rgb_to_argb(rgb, 255), &hue_rect);
  }
  const int hue_thumb_y =
      hue_rect.y + static_cast<int>(std::lround(color_dialog_.hue / 360.0 * hue_rect.height));
  const int hue_thumb_h = p(4);
  const Rect hue_thumb{hue_rect.x - p(2),
                       std::clamp(hue_thumb_y - hue_thumb_h / 2, hue_rect.y,
                                  std::max(hue_rect.y, hue_rect.bottom() - hue_thumb_h)),
                       hue_rect.width + p(4), hue_thumb_h};
  scene_.fill_rounded(hue_thumb, static_cast<float>(hue_thumb_h) / 2.0f, 0xFFFFFFFFu, nullptr);
  scene_.stroke_rounded(hue_thumb, static_cast<float>(hue_thumb_h) / 2.0f, 0x99000000u,
                        static_cast<float>(std::max(1, p(1))), nullptr);
  add_hit("dialog.color.hue", hue_rect, true, true, kDialogLayer);
  add_accessible("dialog.color.hue", t("dialog.color.hue"), AccessibleRole::Slider, hue_rect,
                 true, true);
  draw_focus_ring("dialog.color.hue", hue_rect, palette_.focus_ring, static_cast<float>(p(4)));

  // Current / new swatches.
  auto draw_preview = [&](int swatch_y, std::uint32_t argb) {
    const Rect swatch{rtl() ? preview_x + preview_w - preview_swatch : preview_x, swatch_y,
                      preview_swatch, preview_swatch};
    scene_.fill_rounded(swatch, static_cast<float>(p(4)), palette_.field, nullptr);
    scene_.fill_rounded(inset_rect(swatch, p(2), p(2)), static_cast<float>(p(3)),
                        visible_swatch_argb(argb), nullptr);
    scene_.stroke_rounded(swatch, static_cast<float>(p(4)), palette_.control_border,
                          static_cast<float>(std::max(1, p(1))), nullptr);
  };
  scene_.text(Rect{preview_x, y, preview_w, preview_label_h}, current_label, small_font(),
              palette_.muted, rtl() ? TextAlign::Right : TextAlign::Left, TextVAlign::Top, rtl(),
              true, false, nullptr);
  const int old_swatch_y = y + preview_label_h + p(2);
  draw_preview(old_swatch_y, color_dialog_.original_argb);
  const int new_label_y = old_swatch_y + preview_swatch + p(10);
  scene_.text(Rect{preview_x, new_label_y, preview_w, preview_label_h}, new_label, small_font(),
              palette_.muted, rtl() ? TextAlign::Right : TextAlign::Left, TextVAlign::Top, rtl(),
              true, false, nullptr);
  const int new_swatch_y = new_label_y + preview_label_h + p(2);
  draw_preview(new_swatch_y, color_dialog_current_argb());

  y += sv_h + section_gap;

  // Alpha row.
  const std::string alpha_label = t("dialog.color.alpha");
  const std::string alpha_readout = std::to_string(color_dialog_.alpha) + " / 255";
  const int alpha_label_w =
      std::min(inner_width / 3, measurer_.measure(alpha_label, body_font(), dpi_, 0, false).width + p(8));
  const int readout_w =
      measurer_.measure("255 / 255", small_font(), dpi_, 0, false).width + p(4);
  const int track_gap = p(10);
  const int track_w =
      std::max(p(60), inner_width - alpha_label_w - readout_w - track_gap * 2);
  int label_x = 0;
  int track_x = 0;
  int readout_x = 0;
  if (rtl()) {
    label_x = inner_x + inner_width - alpha_label_w;
    readout_x = inner_x;
    track_x = inner_x + readout_w + track_gap;
  } else {
    label_x = inner_x;
    readout_x = inner_x + inner_width - readout_w;
    track_x = inner_x + alpha_label_w + track_gap;
  }
  const Rect track{track_x, y + (alpha_h - p(10)) / 2, track_w, p(10)};
  color_dialog_.alpha_track = track;
  scene_.text(Rect{label_x, y, alpha_label_w, alpha_h}, alpha_label, body_font(), palette_.text,
              rtl() ? TextAlign::Right : TextAlign::Left, TextVAlign::Center, rtl(), false, true,
              nullptr);
  scene_.text(Rect{readout_x, y, readout_w, alpha_h}, alpha_readout, small_font(), palette_.muted,
              rtl() ? TextAlign::Left : TextAlign::Right, TextVAlign::Center, false, false, true,
              nullptr);
  scene_.fill_rounded(track, static_cast<float>(track.height) / 2.0f, palette_.field, nullptr);
  const Rgb8 current_rgb =
      rgb_from_hsv(color_dialog_.hue, color_dialog_.saturation, color_dialog_.value);
  const int alpha_bands = 24;
  for (int i = 0; i < alpha_bands; ++i) {
    const double alpha = (static_cast<double>(i) + 0.5) / static_cast<double>(alpha_bands);
    const int x0 = track.x + (track.width * i) / alpha_bands;
    const int x1 = track.x + (track.width * (i + 1)) / alpha_bands;
    scene_.fill_rect(
        Rect{x0, track.y + p(2), std::max(1, x1 - x0), std::max(1, track.height - p(4))},
        rgb_to_argb(current_rgb, static_cast<int>(std::lround(alpha * 255.0))), &track);
  }
  scene_.stroke_rounded(track, static_cast<float>(track.height) / 2.0f, palette_.control_border,
                        static_cast<float>(std::max(1, p(1))), nullptr);
  const int knob_d = p(16);
  const int knob_center_x =
      track.x + static_cast<int>(std::lround(static_cast<double>(color_dialog_.alpha) / 255.0 *
                                             static_cast<double>(track.width)));
  const Rect knob{std::clamp(knob_center_x - knob_d / 2, track.x,
                             std::max(track.x, track.right() - knob_d)),
                  track.y + (track.height - knob_d) / 2, knob_d, knob_d};
  scene_.fill_rounded(knob, static_cast<float>(knob_d) / 2.0f, palette_.field, nullptr);
  scene_.stroke_rounded(knob, static_cast<float>(knob_d) / 2.0f, palette_.accent,
                        static_cast<float>(std::max(1, p(2))), nullptr);
  add_hit("dialog.color.alpha", track, true, true, kDialogLayer);
  add_accessible("dialog.color.alpha", alpha_label, AccessibleRole::Slider, track, true, true);
  draw_focus_ring("dialog.color.alpha", track, palette_.focus_ring, static_cast<float>(p(6)));

  y += alpha_h + section_gap;

  // Hex row.
  const std::string hex_label = t("dialog.color.hex");
  const int hex_label_w =
      std::min(inner_width / 2, measurer_.measure(hex_label, body_font(), dpi_, 0, false).width + p(8));
  const int hex_field_w = std::max(p(80), inner_width - hex_label_w - p(10));
  int hex_label_x = rtl() ? inner_x + inner_width - hex_label_w : inner_x;
  int hex_field_x = rtl() ? inner_x : inner_x + hex_label_w + p(10);
  scene_.text(Rect{hex_label_x, y, hex_label_w, hex_h}, hex_label, body_font(), palette_.text,
              align, TextVAlign::Center, rtl(), false, true, nullptr);
  const Rect hex_rect{hex_field_x, y, hex_field_w, hex_h};
  draw_text_field("dialog.color.hex", hex_rect, color_dialog_.hex_input, true, hex_label,
                  kDialogLayer);
  y += hex_h + p(4);
  if (!color_dialog_.hex_valid) {
    scene_.text(Rect{inner_x, y, inner_width, error_h}, invalid_text, small_font(),
                palette_.warning, align, TextVAlign::Top, rtl(), true, false, nullptr);
  }
  y += error_h + section_gap;

  // Recent colours.
  const std::string recent_label = t("dialog.color.recent");
  const int recent_label_w =
      std::min(inner_width / 2,
               measurer_.measure(recent_label, body_font(), dpi_, 0, false).width + p(8));
  const int recent_label_x = rtl() ? inner_x + inner_width - recent_label_w : inner_x;
  scene_.text(Rect{recent_label_x, y, recent_label_w, recent_h}, recent_label, body_font(),
              palette_.text, align, TextVAlign::Center, rtl(), false, true, nullptr);
  const int swatch_size = p(24);
  const int swatch_gap = p(8);
  const int recent_area =
      std::max(0, inner_width - recent_label_w - p(12));
  const int swatch_count =
      std::min(static_cast<int>(recent_colors_.size()), std::min(8, recent_area / (swatch_size + swatch_gap)));
  for (int i = 0; i < swatch_count; ++i) {
    const std::string& hex = recent_colors_[static_cast<std::size_t>(i)];
    const int index_from_start = recent_area - (i + 1) * (swatch_size + swatch_gap) + swatch_gap;
    const int swatch_x =
        rtl() ? inner_x + recent_label_w + p(12) + std::max(0, index_from_start)
              : inner_x + recent_label_w + p(12) + i * (swatch_size + swatch_gap);
    const Rect swatch{swatch_x, y + (recent_h - swatch_size) / 2, swatch_size, swatch_size};
    const std::uint32_t argb = cs::parse_color_or(hex, 0xFFFFFFFFu);
    scene_.fill_rounded(swatch, static_cast<float>(p(4)), palette_.field, nullptr);
    scene_.fill_rounded(inset_rect(swatch, p(2), p(2)), static_cast<float>(p(3)),
                        visible_swatch_argb(argb), nullptr);
    scene_.stroke_rounded(swatch, static_cast<float>(p(4)), palette_.control_border,
                          static_cast<float>(std::max(1, p(1))), nullptr);
    const std::string id = "dialog.color.recent." + std::to_string(i);
    add_hit(id, swatch, true, true, kDialogLayer);
    add_action(id, [this, hex] { apply_recent_color(hex); });
    add_accessible(id, recent_label + " " + hex, AccessibleRole::Button, swatch, true, true);
    draw_focus_ring(id, swatch, palette_.focus_ring, static_cast<float>(p(4)));
  }
  y += recent_h + button_gap;

  // Buttons.
  Rect ok_rect;
  Rect cancel_rect;
  if (rtl()) {
    ok_rect = Rect{inner_x, y, ok_w, button_height};
    cancel_rect = Rect{inner_x + ok_w + button_gap, y, cancel_w, button_height};
  } else {
    const int start = inner_x + inner_width - (ok_w + button_gap + cancel_w);
    cancel_rect = Rect{start, y, cancel_w, button_height};
    ok_rect = Rect{start + cancel_w + button_gap, y, ok_w, button_height};
  }
  add_button("dialog.color.cancel", cancel_rect, cancel_caption, false, true,
             [this] { close_dialog(); }, kDialogLayer);
  add_button("dialog.color.ok", ok_rect, ok_caption, true, color_dialog_.hex_valid,
             [this] { apply_color_dialog(); }, kDialogLayer);
}

}  // namespace desktop_clock::ui
