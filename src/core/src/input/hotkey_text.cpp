#include "desktop_clock/core/input/hotkey_text.hpp"

#include <cstdio>
#include <string>

namespace desktop_clock::core::input {
namespace {

const char* special_key_name(int virtual_key) {
  switch (virtual_key) {
    case 0x08: return "Backspace";
    case 0x09: return "Tab";
    case 0x0D: return "Enter";
    case 0x13: return "Pause";
    case 0x14: return "CapsLock";
    case 0x1B: return "Esc";
    case 0x20: return "Space";
    case 0x21: return "PageUp";
    case 0x22: return "PageDown";
    case 0x23: return "End";
    case 0x24: return "Home";
    case 0x25: return "Left";
    case 0x26: return "Up";
    case 0x27: return "Right";
    case 0x28: return "Down";
    case 0x2C: return "PrintScreen";
    case 0x2D: return "Insert";
    case 0x2E: return "Delete";
    case 0x5B: return "Win";
    case 0x5C: return "Win";
    case 0x5D: return "Menu";
    case 0x60: return "Num0";
    case 0x61: return "Num1";
    case 0x62: return "Num2";
    case 0x63: return "Num3";
    case 0x64: return "Num4";
    case 0x65: return "Num5";
    case 0x66: return "Num6";
    case 0x67: return "Num7";
    case 0x68: return "Num8";
    case 0x69: return "Num9";
    case 0x6A: return "Num*";
    case 0x6B: return "Num+";
    case 0x6D: return "Num-";
    case 0x6E: return "Num.";
    case 0x6F: return "Num/";
    case 0x90: return "NumLock";
    case 0x91: return "ScrollLock";
    case 0xBA: return ";";
    case 0xBB: return "=";
    case 0xBC: return ",";
    case 0xBD: return "-";
    case 0xBE: return ".";
    case 0xBF: return "/";
    case 0xC0: return "`";
    case 0xDB: return "[";
    case 0xDC: return "\\";
    case 0xDD: return "]";
    case 0xDE: return "'";
    default: return nullptr;
  }
}

bool is_reserved_key(int virtual_key) {
  switch (virtual_key) {
    case 0x03:  // Cancel
    case 0x0C:  // Clear
    case 0x0D:  // Enter
    case 0x10:  // Shift
    case 0x11:  // Control
    case 0x12:  // Alt
    case 0x13:  // Pause
    case 0x14:  // CapsLock
    case 0x1B:  // Escape
    case 0x2D:  // Insert
    case 0x2E:  // Delete
    case 0x5B:
    case 0x5C:
    case 0x5D:
    case 0x5F:  // Sleep
    case 0x90:
    case 0x91:
      return true;
    default:
      return false;
  }
}

}  // namespace

std::string key_name(int virtual_key) {
  if (const char* name = special_key_name(virtual_key)) {
    return name;
  }
  if (virtual_key >= 0x30 && virtual_key <= 0x39) {
    return std::string(1, static_cast<char>(virtual_key));
  }
  if (virtual_key >= 0x41 && virtual_key <= 0x5A) {
    return std::string(1, static_cast<char>(virtual_key));
  }
  if (virtual_key >= 0x70 && virtual_key <= 0x87) {
    return "F" + std::to_string(virtual_key - 0x6F);
  }
  char buffer[16] = {};
  std::snprintf(buffer, sizeof(buffer), "0x%02X", static_cast<unsigned int>(virtual_key));
  return buffer;
}

std::string format_hotkey(int modifiers, int virtual_key) {
  if (virtual_key == 0) {
    return {};
  }
  std::string text;
  auto append = [&text](const char* part) {
    if (!text.empty()) {
      text.push_back('+');
    }
    text += part;
  };
  if ((modifiers & kModControl) != 0) {
    append("Ctrl");
  }
  if ((modifiers & kModAlt) != 0) {
    append("Alt");
  }
  if ((modifiers & kModShift) != 0) {
    append("Shift");
  }
  if ((modifiers & kModWin) != 0) {
    append("Win");
  }
  append(key_name(virtual_key).c_str());
  return text;
}

bool is_bindable_key(int virtual_key) {
  return virtual_key >= 0x08 && virtual_key <= 0xFF && !is_reserved_key(virtual_key);
}

bool is_usable_combination(int modifiers, int virtual_key) {
  if (!is_bindable_key(virtual_key) || (modifiers & 0x0F) == 0) {
    return false;
  }
  return (modifiers & (kModControl | kModShift | kModWin)) != 0;
}

}  // namespace desktop_clock::core::input
