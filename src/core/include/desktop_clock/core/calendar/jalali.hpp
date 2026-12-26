#pragma once

#include <array>
#include <compare>
#include <stdexcept>
#include <string>
#include <string_view>

#include "desktop_clock/core/datetime.hpp"

namespace desktop_clock::core::calendar {

inline constexpr int kMinSupportedYear = 1178;  // Gregorian 1799
inline constexpr int kMaxSupportedYear = 1633;  // Gregorian 2254

const std::array<std::string_view, 12>& month_names();
// Indexed by day of week: Sunday = 0 ... Saturday = 6.
const std::array<std::string_view, 7>& weekday_names_by_day_of_week();

class JalaliDate {
 public:
  JalaliDate() = default;
  JalaliDate(int year, int month, int day);

  int year() const noexcept { return year_; }
  int month() const noexcept { return month_; }
  int day() const noexcept { return day_; }

  std::string_view month_name() const;
  bool is_leap_year() const;
  GregorianDate to_gregorian() const;
  std::string_view weekday_name() const;
  int day_of_year() const;
  static JalaliDate from_gregorian(const GregorianDate& date);

  // Invariant textual form yyyy/MM/dd with Latin digits.
  std::string to_string() const;

  auto operator<=>(const JalaliDate&) const = default;
  bool operator==(const JalaliDate&) const = default;

 private:
  int year_ = kMinSupportedYear;
  int month_ = 1;
  int day_ = 1;
};

bool is_leap_year(int year);
int days_in_month(int year, int month);
int days_in_year(int year);
GregorianDate to_gregorian(const JalaliDate& date);
JalaliDate from_gregorian(const GregorianDate& date);
GregorianDate nowruz(int jalali_year);

}  // namespace desktop_clock::core::calendar
