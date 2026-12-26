#pragma once

#include <string>

namespace desktop_clock::core::input {

inline constexpr int kModAlt = 0x1;
inline constexpr int kModControl = 0x2;
inline constexpr int kModShift = 0x4;
inline constexpr int kModWin = 0x8;

// Renders "Ctrl+Alt+H" for a modifier mask and virtual-key code.
std::string format_hotkey(int modifiers, int virtual_key);

std::string key_name(int virtual_key);

bool is_bindable_key(int virtual_key);

bool is_usable_combination(int modifiers, int virtual_key);

}  // namespace desktop_clock::core::input
