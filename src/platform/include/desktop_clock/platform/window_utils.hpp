#pragma once

#include <windows.h>

#include <string>

namespace desktop_clock::platform {

bool is_transient_window_class(const std::wstring& class_name);
bool is_window_cloaked(HWND hwnd);
bool window_exists(HWND hwnd);
bool try_get_window_bounds(HWND hwnd, RECT& bounds);

// First window above self that really covers bounds, ignoring windows of
// ignored_process_id, click-through windows, menus/tooltips and cloaked windows.
HWND find_covering_window(HWND self, const RECT& bounds, DWORD ignored_process_id);

void set_topmost(HWND hwnd, bool topmost);
void raise_topmost(HWND hwnd);
void set_click_through_style(HWND hwnd, bool enabled);

}  // namespace desktop_clock::platform
