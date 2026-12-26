#pragma once

#include <array>
#include <string>
#include <string_view>
#include <vector>

#include "desktop_clock/core/formatting/numeral_converter.hpp"
#include "desktop_clock/core/settings/settings.hpp"

namespace desktop_clock::core::formatting {

std::vector<std::string> time_samples(const settings::ClockSettings& clock,
                                      std::string_view widest_digit);

std::vector<std::string> persian_date_samples(const settings::PersianDateSettings& date,
                                              std::string_view widest_digit);

std::vector<std::string> gregorian_date_samples(const settings::GregorianDateSettings& date,
                                                std::string_view widest_digit);

std::array<std::string, 10> sample_digits(NumeralSystem system);

}  // namespace desktop_clock::core::formatting
