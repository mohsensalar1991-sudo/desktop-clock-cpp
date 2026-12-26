#pragma once

#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace desktop_clock::core::detail {

struct JsonValue {
  enum class Kind { Null, Boolean, Number, String, Array, Object };

  Kind kind = Kind::Null;
  bool boolean = false;
  double number = 0.0;
  bool number_is_double = false;
  std::string number_text;
  std::string string;
  std::vector<JsonValue> array;
  std::vector<std::pair<std::string, JsonValue>> object;

  bool is_null() const { return kind == Kind::Null; }
  bool is_boolean() const { return kind == Kind::Boolean; }
  bool is_number() const { return kind == Kind::Number; }
  bool is_string() const { return kind == Kind::String; }
  bool is_array() const { return kind == Kind::Array; }
  bool is_object() const { return kind == Kind::Object; }

  // Last matching property (System.Text.Json behaviour for duplicates).
  const JsonValue* find(std::string_view name) const;
  std::optional<int> as_int32() const;
  std::optional<double> as_double() const;
};

struct JsonParseOptions {
  bool allow_comments = true;
  bool allow_trailing_commas = true;
};

std::optional<JsonValue> parse_json(std::string_view text, const JsonParseOptions& options,
                                    std::string* error);

std::string json_escape_string(std::string_view text);

// Shortest round-trip representation, matching System.Text.Json for finite
// doubles. Sets ok=false and returns an empty string for NaN/Infinity.
std::string json_format_double(double value, bool* ok = nullptr);

class JsonWriter {
 public:
  JsonWriter();

  void begin_object();
  void end_object();
  void begin_array();
  void end_array();

  // Writes "name": and prepares for the value.
  void key(std::string_view name);

  void string_value(std::string_view value);
  void bool_value(bool value);
  void int_value(int value);
  void double_value(double value);
  void null_value();

  std::string take();

 private:
  struct Frame {
    bool is_object;
    int count;
  };

  void array_prefix();

  std::string out_;
  std::vector<Frame> stack_;
};

}  // namespace desktop_clock::core::detail
