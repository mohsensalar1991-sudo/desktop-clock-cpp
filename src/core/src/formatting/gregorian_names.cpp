#include "desktop_clock/core/formatting/gregorian_names.hpp"

#include <stdexcept>

namespace desktop_clock::core::formatting {

std::string_view gregorian_month_name(int month) {
  if (month < 1 || month > 12) {
    throw std::out_of_range("Month must be 1..12.");
  }
  return kGregorianMonthNames[static_cast<std::size_t>(month - 1)];
}

std::string_view gregorian_weekday_name(int day_of_week) {
  if (day_of_week < 0 || day_of_week > 6) {
    throw std::out_of_range("Day of week must be 0..6.");
  }
  return kGregorianWeekdayNames[static_cast<std::size_t>(day_of_week)];
}

}  // namespace desktop_clock::core::formatting
