#include "desktop_clock/core/datetime.hpp"

#include <stdexcept>
#include <string>

namespace desktop_clock::core {
namespace {

bool is_gregorian_leap_year(int year) noexcept {
  return (year % 4 == 0 && year % 100 != 0) || (year % 400 == 0);
}

int days_in_gregorian_month(int year, int month) noexcept {
  static constexpr int kDays[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
  if (month == 2 && is_gregorian_leap_year(year)) {
    return 29;
  }
  return kDays[month - 1];
}

// Julian Day Number of a proleptic Gregorian date; valid for every positive
// year.
int gregorian_to_julian_day(int year, int month, int day) noexcept {
  const int a = (year + 4800 + ((month - 14) / 12)) * 1461 / 4;
  const int b = (367 * (month - 2 - (((month - 14) / 12) * 12))) / 12;
  const int c = 3 * ((year + 4900 + ((month - 14) / 12)) / 100) / 4;
  return a + b - c + day - 32075;
}

GregorianDate julian_day_to_gregorian(int jdn) {
  const int a = jdn + 32044;
  const int b = ((4 * a) + 3) / 146097;
  const int c = a - ((146097 * b) / 4);
  const int d = ((4 * c) + 3) / 1461;
  const int e = c - ((1461 * d) / 4);
  const int m = ((5 * e) + 2) / 153;
  const int day = e - (((153 * m) + 2) / 5) + 1;
  const int month = m + 3 - (12 * (m / 10));
  const int year = (100 * b) + d - 4800 + (m / 10);
  if (year < 1 || year > 9999) {
    throw std::out_of_range("Gregorian year is out of range.");
  }
  return GregorianDate(year, month, day);
}

constexpr int kDayNumberEpochJdn = 1721426;  // 0001-01-01

}  // namespace

bool GregorianDate::is_valid(int year, int month, int day) noexcept {
  if (year < 1 || year > 9999 || month < 1 || month > 12 || day < 1) {
    return false;
  }
  return day <= days_in_gregorian_month(year, month);
}

GregorianDate::GregorianDate(int year, int month, int day) {
  if (!is_valid(year, month, day)) {
    throw std::out_of_range("Invalid Gregorian date.");
  }
  year_ = year;
  month_ = month;
  day_ = day;
}

GregorianDate GregorianDate::from_day_number(int day_number) {
  return julian_day_to_gregorian(day_number + kDayNumberEpochJdn);
}

int GregorianDate::day_number() const noexcept {
  return gregorian_to_julian_day(year_, month_, day_) - kDayNumberEpochJdn;
}

int GregorianDate::day_of_week() const noexcept {
  return (day_number() + 1) % 7;
}

GregorianDate GregorianDate::add_days(int days) const {
  return from_day_number(day_number() + days);
}

std::string GregorianDate::to_iso_string() const {
  auto pad = [](int value, int width) {
    std::string text = std::to_string(value);
    while (static_cast<int>(text.size()) < width) {
      text.insert(text.begin(), '0');
    }
    return text;
  };
  return pad(year_, 4) + "-" + pad(month_, 2) + "-" + pad(day_, 2);
}

DateTime::DateTime(int year, int month, int day, int hour, int minute, int second,
                   int millisecond) {
  (void)GregorianDate(year, month, day);
  if (hour < 0 || hour > 23 || minute < 0 || minute > 59 || second < 0 || second > 59 ||
      millisecond < 0 || millisecond > 999) {
    throw std::out_of_range("Invalid time of day.");
  }
  this->year = year;
  this->month = month;
  this->day = day;
  this->hour = hour;
  this->minute = minute;
  this->second = second;
  this->millisecond = millisecond;
}

GregorianDate DateTime::date() const {
  return GregorianDate(year, month, day);
}

}  // namespace desktop_clock::core
