#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

namespace desktop_clock::ui {

// Returns the Unicode code point at byte offset i and stores the byte length
// of the sequence in length. Invalid bytes decode as their own value with
// length 1, so callers always make progress.
inline std::uint32_t utf8_decode(std::string_view text, std::size_t i, std::size_t& length) {
  const auto byte = [&](std::size_t index) {
    return static_cast<unsigned char>(text[index]);
  };
  const unsigned char first = byte(i);
  if (first < 0x80) {
    length = 1;
    return first;
  }
  if ((first & 0xE0) == 0xC0 && i + 1 < text.size()) {
    length = 2;
    return ((first & 0x1Fu) << 6) | (byte(i + 1) & 0x3Fu);
  }
  if ((first & 0xF0) == 0xE0 && i + 2 < text.size()) {
    length = 3;
    return ((first & 0x0Fu) << 12) | ((byte(i + 1) & 0x3Fu) << 6) | (byte(i + 2) & 0x3Fu);
  }
  if ((first & 0xF8) == 0xF0 && i + 3 < text.size()) {
    length = 4;
    return ((first & 0x07u) << 18) | ((byte(i + 1) & 0x3Fu) << 12) |
           ((byte(i + 2) & 0x3Fu) << 6) | (byte(i + 3) & 0x3Fu);
  }
  length = 1;
  return first;
}

inline std::string utf8_codepoint(std::uint32_t code_point) {
  std::string out;
  if (code_point < 0x80) {
    out.push_back(static_cast<char>(code_point));
  } else if (code_point < 0x800) {
    out.push_back(static_cast<char>(0xC0 | (code_point >> 6)));
    out.push_back(static_cast<char>(0x80 | (code_point & 0x3Fu)));
  } else if (code_point < 0x10000) {
    out.push_back(static_cast<char>(0xE0 | (code_point >> 12)));
    out.push_back(static_cast<char>(0x80 | ((code_point >> 6) & 0x3Fu)));
    out.push_back(static_cast<char>(0x80 | (code_point & 0x3Fu)));
  } else {
    out.push_back(static_cast<char>(0xF0 | (code_point >> 18)));
    out.push_back(static_cast<char>(0x80 | ((code_point >> 12) & 0x3Fu)));
    out.push_back(static_cast<char>(0x80 | ((code_point >> 6) & 0x3Fu)));
    out.push_back(static_cast<char>(0x80 | (code_point & 0x3Fu)));
  }
  return out;
}

// Removes the last UTF-8 code point of text; returns false when it was empty.
inline bool utf8_pop_back(std::string& text) {
  if (text.empty()) {
    return false;
  }
  std::size_t index = text.size() - 1;
  while (index > 0 && (static_cast<unsigned char>(text[index]) & 0xC0) == 0x80) {
    --index;
  }
  text.erase(index);
  return true;
}

// Number of code points in text.
inline std::size_t utf8_length(std::string_view text) {
  std::size_t count = 0;
  std::size_t i = 0;
  while (i < text.size()) {
    std::size_t length = 1;
    (void)utf8_decode(text, i, length);
    i += length;
    ++count;
  }
  return count;
}

// True when text contains a character of a right-to-left script (Arabic,
// Persian, Hebrew and their presentation forms).
inline bool contains_rtl_text(std::string_view text) {
  std::size_t i = 0;
  while (i < text.size()) {
    std::size_t length = 1;
    const std::uint32_t cp = utf8_decode(text, i, length);
    if ((cp >= 0x0590 && cp <= 0x08FF) || (cp >= 0xFB1D && cp <= 0xFDFF) ||
        (cp >= 0xFE70 && cp <= 0xFEFF)) {
      return true;
    }
    i += length;
  }
  return false;
}

}  // namespace desktop_clock::ui
