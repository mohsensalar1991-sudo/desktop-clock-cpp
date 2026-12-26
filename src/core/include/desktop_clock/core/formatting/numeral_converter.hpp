#pragma once

#include <array>
#include <string>
#include <string_view>
#include <utility>

#include "desktop_clock/core/enum_traits.hpp"

namespace desktop_clock::core::formatting {

enum class NumeralSystem {
  Latin = 0,
  Persian = 1,
};

// Replaces every ASCII digit with its counterpart in the requested system.
std::string convert_numeral_system(std::string_view text, NumeralSystem system);

// Left-pads a non-negative number with zeroes, then applies the system.
std::string digits(int value, int minimum_length, NumeralSystem system);

// Maps Persian digits back to ASCII.
std::string to_latin_digits(std::string_view text);

bool has_only_latin_digits(std::string_view text);
bool has_only_persian_digits(std::string_view text);

}  // namespace desktop_clock::core::formatting

namespace desktop_clock::core {

template <>
struct EnumTraits<formatting::NumeralSystem> {
  inline static constexpr std::array<std::pair<std::string_view, formatting::NumeralSystem>, 2>
      values = {{{"Latin", formatting::NumeralSystem::Latin},
                 {"Persian", formatting::NumeralSystem::Persian}}};
};

}  // namespace desktop_clock::core
