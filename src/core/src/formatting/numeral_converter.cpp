#include "desktop_clock/core/formatting/numeral_converter.hpp"

#include <algorithm>
#include <cstddef>
#include <string>

namespace desktop_clock::core::formatting {
namespace {

constexpr unsigned char kPersianZeroLead = 0xDB;
constexpr unsigned char kPersianZeroTrail = 0xB0;

void append_persian_digit(std::string& out, int digit) {
  out.push_back(static_cast<char>(kPersianZeroLead));
  out.push_back(static_cast<char>(kPersianZeroTrail + digit));
}

bool try_read_persian_digit(std::string_view text, std::size_t index, int& digit) {
  if (index + 1 >= text.size()) {
    return false;
  }
  const auto lead = static_cast<unsigned char>(text[index]);
  const auto trail = static_cast<unsigned char>(text[index + 1]);
  if (lead == kPersianZeroLead && trail >= kPersianZeroTrail &&
      trail <= kPersianZeroTrail + 9) {
    digit = trail - kPersianZeroTrail;
    return true;
  }
  return false;
}

}  // namespace

std::string convert_numeral_system(std::string_view text, NumeralSystem system) {
  if (system == NumeralSystem::Latin || text.empty()) {
    return std::string(text);
  }
  std::string out;
  out.reserve(text.size());
  for (char c : text) {
    if (c >= '0' && c <= '9') {
      append_persian_digit(out, c - '0');
    } else {
      out.push_back(c);
    }
  }
  return out;
}

std::string digits(int value, int minimum_length, NumeralSystem system) {
  bool negative = value < 0;
  long long magnitude = negative ? -static_cast<long long>(value) : value;
  std::string text = std::to_string(magnitude);
  if (minimum_length > 0) {
    const auto target = static_cast<std::size_t>(minimum_length);
    if (text.size() < target) {
      text.insert(text.begin(), target - text.size(), '0');
    }
  }
  if (negative) {
    text.insert(text.begin(), '-');
  }
  return convert_numeral_system(text, system);
}

std::string to_latin_digits(std::string_view text) {
  std::string out;
  out.reserve(text.size());
  for (std::size_t i = 0; i < text.size();) {
    int digit = 0;
    if (try_read_persian_digit(text, i, digit)) {
      out.push_back(static_cast<char>('0' + digit));
      i += 2;
    } else {
      out.push_back(text[i]);
      ++i;
    }
  }
  return out;
}

bool has_only_latin_digits(std::string_view text) {
  return !text.empty() &&
         std::all_of(text.begin(), text.end(), [](char c) { return c >= '0' && c <= '9'; });
}

bool has_only_persian_digits(std::string_view text) {
  if (text.empty()) {
    return false;
  }
  std::size_t i = 0;
  while (i < text.size()) {
    int digit = 0;
    if (!try_read_persian_digit(text, i, digit)) {
      return false;
    }
    i += 2;
  }
  return true;
}

}  // namespace desktop_clock::core::formatting
