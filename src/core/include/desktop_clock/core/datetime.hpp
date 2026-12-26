#pragma once

#include <compare>
#include <string>

namespace desktop_clock::core {

// Proleptic Gregorian date, equivalent to System.DateOnly for the range the
// clock needs.
class GregorianDate {
 public:
  GregorianDate() = default;
  GregorianDate(int year, int month, int day);

  static bool is_valid(int year, int month, int day) noexcept;
  static GregorianDate from_day_number(int day_number);

  int year() const noexcept { return year_; }
  int month() const noexcept { return month_; }
  int day() const noexcept { return day_; }

  // Days since 0001-01-01, matching DateOnly.DayNumber.
  int day_number() const noexcept;

  // 0 = Sunday ... 6 = Saturday, matching System.DayOfWeek.
  int day_of_week() const noexcept;

  GregorianDate add_days(int days) const;

  std::string to_iso_string() const;

  auto operator<=>(const GregorianDate&) const = default;
  bool operator==(const GregorianDate&) const = default;

 private:
  int year_ = 1;
  int month_ = 1;
  int day_ = 1;
};

// Calendar date plus wall-clock time, equivalent to the parts of DateTime the
// formatter uses.
struct DateTime {
  int year = 1;
  int month = 1;
  int day = 1;
  int hour = 0;
  int minute = 0;
  int second = 0;
  int millisecond = 0;

  DateTime() = default;
  DateTime(int year, int month, int day, int hour = 0, int minute = 0, int second = 0,
           int millisecond = 0);

  GregorianDate date() const;
};

}  // namespace desktop_clock::core
