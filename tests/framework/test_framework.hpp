#pragma once

#include <exception>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>

namespace test_framework {

using TestFunction = void (*)();

void register_test(const char* name, TestFunction fn);
int run_all_tests();

class TestFailure : public std::exception {
 public:
  explicit TestFailure(std::string message) : message_(std::move(message)) {}

  const char* what() const noexcept override { return message_.c_str(); }

 private:
  std::string message_;
};

class Registrar {
 public:
  Registrar(const char* name, TestFunction fn) { register_test(name, fn); }
};

template <typename T>
std::string describe_value(const T& value) {
  std::ostringstream out;
  if constexpr (std::is_enum_v<T>) {
    out << static_cast<long long>(value);
  } else if constexpr (requires { out << value; }) {
    out << value;
  } else {
    out << "<unprintable>";
  }
  return out.str();
}

template <typename T>
std::string describe_value(const std::optional<T>& value) {
  if (!value.has_value()) {
    return "nullopt";
  }
  return "optional(" + describe_value(*value) + ")";
}

template <typename Actual, typename Expected>
inline void check_equal(const Actual& actual, const Expected& expected, const char* actual_expr,
                        const char* expected_expr, const char* file, int line) {
  if (!(actual == expected)) {
    std::ostringstream message;
    message << file << ":" << line << ": CHECK_EQ failed: " << actual_expr << " == "
            << expected_expr << "\n  actual: " << describe_value(actual)
            << "\n  expected: " << describe_value(expected);
    throw TestFailure(message.str());
  }
}

inline void check_true(bool condition, const char* expression, const char* file, int line) {
  if (!condition) {
    std::ostringstream message;
    message << file << ":" << line << ": CHECK failed: " << expression;
    throw TestFailure(message.str());
  }
}

inline void check_contains(std::string_view haystack, std::string_view needle, const char* file,
                           int line) {
  if (haystack.find(needle) == std::string_view::npos) {
    std::ostringstream message;
    message << file << ":" << line << ": CHECK_CONTAINS failed: needle \"" << needle
            << "\" not found in \"" << haystack << "\"";
    throw TestFailure(message.str());
  }
}

inline void check_not_contains(std::string_view haystack, std::string_view needle,
                               const char* file, int line) {
  if (haystack.find(needle) != std::string_view::npos) {
    std::ostringstream message;
    message << file << ":" << line << ": CHECK_NOT_CONTAINS failed: needle \"" << needle
            << "\" found in \"" << haystack << "\"";
    throw TestFailure(message.str());
  }
}

inline void check_starts_with(std::string_view text, std::string_view prefix, const char* file,
                              int line) {
  if (!text.starts_with(prefix)) {
    std::ostringstream message;
    message << file << ":" << line << ": CHECK_STARTS_WITH failed: \"" << text
            << "\" does not start with \"" << prefix << "\"";
    throw TestFailure(message.str());
  }
}

}  // namespace test_framework

#define TEST_CASE(name)                                                               \
  static void name();                                                                 \
  [[maybe_unused]] static const ::test_framework::Registrar name##_registrar(#name,   \
                                                                             name);   \
  static void name()

#define CHECK(condition)                                                              \
  ::test_framework::check_true(static_cast<bool>(condition), #condition, __FILE__,    \
                               __LINE__)

#define CHECK_EQ(actual, expected)                                                    \
  ::test_framework::check_equal((actual), (expected), #actual, #expected, __FILE__,   \
                                __LINE__)

#define CHECK_CONTAINS(haystack, needle)                                              \
  ::test_framework::check_contains((haystack), (needle), __FILE__, __LINE__)

#define CHECK_NOT_CONTAINS(haystack, needle)                                          \
  ::test_framework::check_not_contains((haystack), (needle), __FILE__, __LINE__)

#define CHECK_STARTS_WITH(text, prefix)                                               \
  ::test_framework::check_starts_with((text), (prefix), __FILE__, __LINE__)

#define CHECK_THROWS(expression)                                                      \
  do {                                                                                \
    bool caught = false;                                                              \
    try {                                                                             \
      (void)(expression);                                                             \
    } catch (const std::exception&) {                                                 \
      caught = true;                                                                  \
    } catch (...) {                                                                   \
      caught = true;                                                                  \
    }                                                                                 \
    if (!caught) {                                                                    \
      throw ::test_framework::TestFailure(                                            \
          std::string(__FILE__) + ":" + std::to_string(__LINE__) +                    \
          ": CHECK_THROWS failed: " #expression);                                     \
    }                                                                                 \
  } while (false)
