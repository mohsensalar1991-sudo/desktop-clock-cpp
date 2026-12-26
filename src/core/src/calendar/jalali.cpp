#include "desktop_clock/core/calendar/jalali.hpp"

#include <array>
#include <stdexcept>
#include <string>

namespace desktop_clock::core::calendar {
namespace {

// First Jalali year of each 33-year break cycle (Borkowski / jalaali-js).
constexpr std::array<int, 20> kBreaks = {
    -61,  9,    38,   199,  426,  686,  756,  818,  1111, 1181,
    1210, 1635, 2060, 2097, 2192, 2262, 2324, 2394, 2456, 3178,
};

int jalali_gregorian_to_jdn(int year, int month, int day) noexcept {
  const int a = (year + 4800 + ((month - 14) / 12)) * 1461 / 4;
  const int b = (367 * (month - 2 - (((month - 14) / 12) * 12))) / 12;
  const int c = 3 * ((year + 4900 + ((month - 14) / 12)) / 100) / 4;
  return a + b - c + day - 32075;
}

struct GregorianParts {
  int year;
  int month;
  int day;
};

GregorianParts jdn_to_gregorian(int jdn) noexcept {
  const int a = jdn + 32044;
  const int b = ((4 * a) + 3) / 146097;
  const int c = a - ((146097 * b) / 4);
  const int d = ((4 * c) + 3) / 1461;
  const int e = c - ((1461 * d) / 4);
  const int m = ((5 * e) + 2) / 153;
  const int day = e - (((153 * m) + 2) / 5) + 1;
  const int month = m + 3 - (12 * (m / 10));
  const int year = (100 * b) + d - 4800 + (m / 10);
  return GregorianParts{year, month, day};
}

struct JalCalResult {
  int leap;
  int march;
};

// Break-cycle computation without the range check; also needed for the year
// after the last supported one when converting the final days of Esfand 1633.
JalCalResult compute(int jalali_year) noexcept {
  int leap_j = -14;
  int previous_break = kBreaks[0];
  int jump = 0;

  for (std::size_t i = 1; i < kBreaks.size(); ++i) {
    const int current_break = kBreaks[i];
    jump = current_break - previous_break;
    if (jalali_year < current_break) {
      break;
    }
    leap_j += ((jump / 33) * 8) + (jump % 33 / 4);
    previous_break = current_break;
  }

  int years_in_segment = jalali_year - previous_break;
  leap_j += ((years_in_segment / 33) * 8) + (((years_in_segment % 33) + 3) / 4);
  if ((jump % 33) == 4 && (jump - years_in_segment) == 4) {
    leap_j += 1;
  }

  const int gregorian_year = jalali_year + 621;
  const int leap_g = (gregorian_year / 4) - ((((gregorian_year / 100) + 1) * 3) / 4) - 150;
  const int march = 20 + leap_j - leap_g;

  if ((jump - years_in_segment) < 6) {
    years_in_segment = years_in_segment - jump + (((jump + 4) / 33) * 33);
  }

  int leap = ((((years_in_segment + 1) % 33) - 1) % 4);
  if (leap == -1) {
    leap = 4;
  }
  return JalCalResult{leap, march};
}

JalCalResult jal_cal(int jalali_year) {
  if (jalali_year < kMinSupportedYear || jalali_year > kMaxSupportedYear) {
    throw std::out_of_range("Persian year must be between 1178 and 1633.");
  }
  return compute(jalali_year);
}

int to_jdn(int year, int month, int day) {
  const JalCalResult cal = jal_cal(year);
  return jalali_gregorian_to_jdn(year + 621, 3, cal.march) + ((month - 1) * 31) -
         ((month / 7) * (month - 7)) + day - 1;
}

JalaliDate from_jdn(int jdn) {
  const GregorianParts gregorian = jdn_to_gregorian(jdn);
  int jalali_year = gregorian.year - 621;

  const JalCalResult cal = compute(jalali_year);
  int elapsed = jdn - jalali_gregorian_to_jdn(gregorian.year, 3, cal.march);

  if (elapsed >= 0) {
    if (elapsed <= 185) {
      return JalaliDate(jalali_year, 1 + (elapsed / 31), (elapsed % 31) + 1);
    }
    elapsed -= 186;
  } else {
    jalali_year -= 1;
    elapsed += 179;
    if (cal.leap == 1) {
      elapsed += 1;
    }
  }

  return JalaliDate(jalali_year, 7 + (elapsed / 30), (elapsed % 30) + 1);
}

}  // namespace

const std::array<std::string_view, 12>& month_names() {
  static const std::array<std::string_view, 12> kNames = {
      "فروردین", "اردیبهشت", "خرداد", "تیر",  "مرداد", "شهریور",
      "مهر",     "آبان",     "آذر",   "دی",   "بهمن",  "اسفند",
  };
  return kNames;
}

const std::array<std::string_view, 7>& weekday_names_by_day_of_week() {
  static const std::array<std::string_view, 7> kNames = {
      "یکشنبه", "دوشنبه", "سه‌شنبه", "چهارشنبه", "پنجشنبه", "جمعه", "شنبه",
  };
  return kNames;
}

JalaliDate::JalaliDate(int year, int month, int day) {
  if (month < 1 || month > 12) {
    throw std::out_of_range("Persian month must be between 1 and 12.");
  }
  if (year < kMinSupportedYear || year > kMaxSupportedYear) {
    throw std::out_of_range("Persian year must be between 1178 and 1633.");
  }
  const int max_day = days_in_month(year, month);
  if (day < 1 || day > max_day) {
    throw std::out_of_range("Day is out of range for that Persian month.");
  }
  year_ = year;
  month_ = month;
  day_ = day;
}

std::string_view JalaliDate::month_name() const {
  return month_names()[static_cast<std::size_t>(month_ - 1)];
}

bool JalaliDate::is_leap_year() const {
  return calendar::is_leap_year(year_);
}

GregorianDate JalaliDate::to_gregorian() const {
  return calendar::to_gregorian(*this);
}

std::string_view JalaliDate::weekday_name() const {
  return weekday_names_by_day_of_week()[static_cast<std::size_t>(to_gregorian().day_of_week())];
}

int JalaliDate::day_of_year() const {
  int days = day_;
  for (int month = 1; month < month_; ++month) {
    days += days_in_month(year_, month);
  }
  return days;
}

JalaliDate JalaliDate::from_gregorian(const GregorianDate& date) {
  return calendar::from_gregorian(date);
}

std::string JalaliDate::to_string() const {
  auto pad = [](int value, int width) {
    std::string text = std::to_string(value);
    while (static_cast<int>(text.size()) < width) {
      text.insert(text.begin(), '0');
    }
    return text;
  };
  return pad(year_, 4) + "/" + pad(month_, 2) + "/" + pad(day_, 2);
}

bool is_leap_year(int year) {
  return jal_cal(year).leap == 0;
}

int days_in_month(int year, int month) {
  if (month < 1 || month > 12) {
    throw std::out_of_range("Persian month must be between 1 and 12.");
  }
  if (month <= 6) {
    return 31;
  }
  if (month <= 11) {
    return 30;
  }
  return is_leap_year(year) ? 30 : 29;
}

int days_in_year(int year) {
  return is_leap_year(year) ? 366 : 365;
}

GregorianDate to_gregorian(const JalaliDate& date) {
  const int jdn = to_jdn(date.year(), date.month(), date.day());
  const GregorianParts gregorian = jdn_to_gregorian(jdn);
  return GregorianDate(gregorian.year, gregorian.month, gregorian.day);
}

JalaliDate from_gregorian(const GregorianDate& date) {
  const int jdn = jalali_gregorian_to_jdn(date.year(), date.month(), date.day());
  return from_jdn(jdn);
}

GregorianDate nowruz(int jalali_year) {
  const JalCalResult cal = jal_cal(jalali_year);
  return GregorianDate(jalali_year + 621, 3, cal.march);
}

}  // namespace desktop_clock::core::calendar
