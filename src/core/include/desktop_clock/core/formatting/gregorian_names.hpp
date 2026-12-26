#pragma once

#include <array>
#include <string_view>

namespace desktop_clock::core::formatting {

inline constexpr std::array<std::string_view, 12> kGregorianMonthNames = {
    "January", "February", "March",     "April",   "May",      "June",
    "July",    "August",   "September", "October", "November", "December",
};

inline constexpr std::array<std::string_view, 7> kGregorianWeekdayNames = {
    "Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday",
};

// Month 1..12.
std::string_view gregorian_month_name(int month);

// Day of week 0 = Sunday ... 6 = Saturday.
std::string_view gregorian_weekday_name(int day_of_week);

}  // namespace desktop_clock::core::formatting
