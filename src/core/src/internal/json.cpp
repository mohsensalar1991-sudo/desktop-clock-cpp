#include "internal/json.hpp"

#include <charconv>
#include <cmath>
#include <cstdint>
#include <stdexcept>

namespace desktop_clock::core::detail {
namespace {

struct ParseError {
  std::string message;
};

void append_utf8(std::string& out, std::uint32_t code_point) {
  if (code_point <= 0x7F) {
    out.push_back(static_cast<char>(code_point));
  } else if (code_point <= 0x7FF) {
    out.push_back(static_cast<char>(0xC0 | (code_point >> 6)));
    out.push_back(static_cast<char>(0x80 | (code_point & 0x3F)));
  } else if (code_point <= 0xFFFF) {
    out.push_back(static_cast<char>(0xE0 | (code_point >> 12)));
    out.push_back(static_cast<char>(0x80 | ((code_point >> 6) & 0x3F)));
    out.push_back(static_cast<char>(0x80 | (code_point & 0x3F)));
  } else {
    out.push_back(static_cast<char>(0xF0 | (code_point >> 18)));
    out.push_back(static_cast<char>(0x80 | ((code_point >> 12) & 0x3F)));
    out.push_back(static_cast<char>(0x80 | ((code_point >> 6) & 0x3F)));
    out.push_back(static_cast<char>(0x80 | (code_point & 0x3F)));
  }
}

int hex_digit(char c) {
  if (c >= '0' && c <= '9') {
    return c - '0';
  }
  if (c >= 'a' && c <= 'f') {
    return 10 + (c - 'a');
  }
  if (c >= 'A' && c <= 'F') {
    return 10 + (c - 'A');
  }
  return -1;
}

class Parser {
 public:
  Parser(std::string_view text, const JsonParseOptions& options)
      : text_(text), options_(options) {}

  JsonValue parse_document() {
    if (text_.size() >= 3 && static_cast<unsigned char>(text_[0]) == 0xEF &&
        static_cast<unsigned char>(text_[1]) == 0xBB &&
        static_cast<unsigned char>(text_[2]) == 0xBF) {
      pos_ = 3;
    }
    skip_whitespace();
    JsonValue value = parse_value(0);
    skip_whitespace();
    if (pos_ != text_.size()) {
      fail("Unexpected trailing characters.");
    }
    return value;
  }

 private:
  [[noreturn]] void fail(const std::string& message) const {
    throw ParseError{message + " (at offset " + std::to_string(pos_) + ")"};
  }

  char peek() const { return pos_ < text_.size() ? text_[pos_] : '\0'; }

  void skip_whitespace() {
    for (;;) {
      while (pos_ < text_.size()) {
        const char c = text_[pos_];
        if (c == ' ' || c == '\t' || c == '\n' || c == '\r') {
          ++pos_;
        } else {
          break;
        }
      }
      if (!options_.allow_comments || pos_ + 1 >= text_.size() || text_[pos_] != '/') {
        return;
      }
      if (text_[pos_ + 1] == '/') {
        pos_ += 2;
        while (pos_ < text_.size() && text_[pos_] != '\n') {
          ++pos_;
        }
        continue;
      }
      if (text_[pos_ + 1] == '*') {
        pos_ += 2;
        while (pos_ + 1 < text_.size() && !(text_[pos_] == '*' && text_[pos_ + 1] == '/')) {
          ++pos_;
        }
        if (pos_ + 1 >= text_.size()) {
          fail("Unterminated block comment.");
        }
        pos_ += 2;
        continue;
      }
      return;
    }
  }

  JsonValue parse_value(int depth) {
    if (depth > 256) {
      fail("JSON nesting is too deep.");
    }
    skip_whitespace();
    if (pos_ >= text_.size()) {
      fail("Unexpected end of JSON.");
    }
    const char c = text_[pos_];
    switch (c) {
      case '{':
        return parse_object(depth);
      case '[':
        return parse_array(depth);
      case '"': {
        JsonValue value;
        value.kind = JsonValue::Kind::String;
        value.string = parse_string();
        return value;
      }
      case 't':
        expect_literal("true");
        return make_boolean(true);
      case 'f':
        expect_literal("false");
        return make_boolean(false);
      case 'n':
        expect_literal("null");
        return JsonValue{};
      default:
        if (c == '-' || (c >= '0' && c <= '9')) {
          return parse_number();
        }
        fail("Unexpected character in JSON.");
    }
  }

  static JsonValue make_boolean(bool value) {
    JsonValue result;
    result.kind = JsonValue::Kind::Boolean;
    result.boolean = value;
    return result;
  }

  void expect_literal(std::string_view literal) {
    if (text_.substr(pos_, literal.size()) != literal) {
      fail("Invalid JSON literal.");
    }
    pos_ += literal.size();
  }

  JsonValue parse_object(int depth) {
    JsonValue result;
    result.kind = JsonValue::Kind::Object;
    ++pos_;  // '{'
    skip_whitespace();
    if (peek() == '}') {
      ++pos_;
      return result;
    }
    for (;;) {
      skip_whitespace();
      if (peek() != '"') {
        fail("Expected an object property name.");
      }
      std::string name = parse_string();
      skip_whitespace();
      if (peek() != ':') {
        fail("Expected ':' after property name.");
      }
      ++pos_;
      JsonValue value = parse_value(depth + 1);
      result.object.emplace_back(std::move(name), std::move(value));
      skip_whitespace();
      const char c = peek();
      if (c == ',') {
        ++pos_;
        skip_whitespace();
        if (peek() == '}') {
          if (!options_.allow_trailing_commas) {
            fail("Trailing comma is not allowed.");
          }
          ++pos_;
          return result;
        }
        continue;
      }
      if (c == '}') {
        ++pos_;
        return result;
      }
      fail("Expected ',' or '}' in object.");
    }
  }

  JsonValue parse_array(int depth) {
    JsonValue result;
    result.kind = JsonValue::Kind::Array;
    ++pos_;  // '['
    skip_whitespace();
    if (peek() == ']') {
      ++pos_;
      return result;
    }
    for (;;) {
      result.array.push_back(parse_value(depth + 1));
      skip_whitespace();
      const char c = peek();
      if (c == ',') {
        ++pos_;
        skip_whitespace();
        if (peek() == ']') {
          if (!options_.allow_trailing_commas) {
            fail("Trailing comma is not allowed.");
          }
          ++pos_;
          return result;
        }
        continue;
      }
      if (c == ']') {
        ++pos_;
        return result;
      }
      fail("Expected ',' or ']' in array.");
    }
  }

  std::uint32_t parse_hex4() {
    if (pos_ + 4 > text_.size()) {
      fail("Incomplete unicode escape.");
    }
    std::uint32_t value = 0;
    for (int i = 0; i < 4; ++i) {
      const int digit = hex_digit(text_[pos_ + i]);
      if (digit < 0) {
        fail("Invalid unicode escape.");
      }
      value = (value << 4) | static_cast<std::uint32_t>(digit);
    }
    pos_ += 4;
    return value;
  }

  std::string parse_string() {
    ++pos_;  // opening quote
    std::string out;
    for (;;) {
      if (pos_ >= text_.size()) {
        fail("Unterminated string.");
      }
      const auto c = static_cast<unsigned char>(text_[pos_]);
      if (c == '"') {
        ++pos_;
        return out;
      }
      if (c < 0x20) {
        fail("Control character in string.");
      }
      if (c == '\\') {
        ++pos_;
        if (pos_ >= text_.size()) {
          fail("Unterminated escape.");
        }
        const char escape = text_[pos_++];
        switch (escape) {
          case '"': out.push_back('"'); break;
          case '\\': out.push_back('\\'); break;
          case '/': out.push_back('/'); break;
          case 'b': out.push_back('\b'); break;
          case 'f': out.push_back('\f'); break;
          case 'n': out.push_back('\n'); break;
          case 'r': out.push_back('\r'); break;
          case 't': out.push_back('\t'); break;
          case 'u': {
            const std::uint32_t first = parse_hex4();
            std::uint32_t code_point = first;
            if (first >= 0xD800 && first <= 0xDBFF && pos_ + 1 < text_.size() &&
                text_[pos_] == '\\' && text_[pos_ + 1] == 'u') {
              const std::size_t saved = pos_;
              pos_ += 2;
              const std::uint32_t second = parse_hex4();
              if (second >= 0xDC00 && second <= 0xDFFF) {
                code_point = 0x10000 + ((first - 0xD800) << 10) + (second - 0xDC00);
              } else {
                pos_ = saved;
              }
            }
            append_utf8(out, code_point);
            break;
          }
          default:
            fail("Invalid escape in string.");
        }
        continue;
      }
      out.push_back(static_cast<char>(c));
      ++pos_;
    }
  }

  JsonValue parse_number() {
    const std::size_t start = pos_;
    if (peek() == '-') {
      ++pos_;
    }
    if (pos_ >= text_.size()) {
      fail("Invalid number.");
    }
    if (peek() == '0') {
      ++pos_;
      if (peek() >= '0' && peek() <= '9') {
        fail("Leading zero in number.");
      }
    } else if (peek() >= '1' && peek() <= '9') {
      while (peek() >= '0' && peek() <= '9') {
        ++pos_;
      }
    } else {
      fail("Invalid number.");
    }
    if (peek() == '.') {
      ++pos_;
      if (!(peek() >= '0' && peek() <= '9')) {
        fail("Invalid fraction in number.");
      }
      while (peek() >= '0' && peek() <= '9') {
        ++pos_;
      }
    }
    if (peek() == 'e' || peek() == 'E') {
      ++pos_;
      if (peek() == '+' || peek() == '-') {
        ++pos_;
      }
      if (!(peek() >= '0' && peek() <= '9')) {
        fail("Invalid exponent in number.");
      }
      while (peek() >= '0' && peek() <= '9') {
        ++pos_;
      }
    }

    JsonValue value;
    value.kind = JsonValue::Kind::Number;
    value.number_text = std::string(text_.substr(start, pos_ - start));
    double parsed = 0.0;
    const auto result =
        std::from_chars(value.number_text.data(), value.number_text.data() + value.number_text.size(),
                        parsed);
    if (result.ec == std::errc() && result.ptr == value.number_text.data() + value.number_text.size()) {
      value.number = parsed;
      value.number_is_double = true;
    }
    return value;
  }

  std::string_view text_;
  JsonParseOptions options_;
  std::size_t pos_ = 0;
};

}  // namespace

const JsonValue* JsonValue::find(std::string_view name) const {
  if (kind != Kind::Object) {
    return nullptr;
  }
  for (auto it = object.rbegin(); it != object.rend(); ++it) {
    if (it->first == name) {
      return &it->second;
    }
  }
  return nullptr;
}

std::optional<int> JsonValue::as_int32() const {
  if (kind != Kind::Number) {
    return std::nullopt;
  }
  // System.Text.Json's TryGetInt32 accepts only integer tokens.
  const std::string_view token = number_text;
  if (token.empty()) {
    return std::nullopt;
  }
  for (char c : token) {
    if (c == '.' || c == 'e' || c == 'E') {
      return std::nullopt;
    }
  }
  int value = 0;
  const auto result = std::from_chars(token.data(), token.data() + token.size(), value);
  if (result.ec != std::errc() || result.ptr != token.data() + token.size()) {
    return std::nullopt;
  }
  return value;
}

std::optional<double> JsonValue::as_double() const {
  if (kind != Kind::Number || !number_is_double) {
    return std::nullopt;
  }
  return number;
}

std::optional<JsonValue> parse_json(std::string_view text, const JsonParseOptions& options,
                                    std::string* error) {
  try {
    Parser parser(text, options);
    return parser.parse_document();
  } catch (const ParseError& failure) {
    if (error != nullptr) {
      *error = failure.message;
    }
    return std::nullopt;
  } catch (const std::exception& failure) {
    if (error != nullptr) {
      *error = failure.what();
    }
    return std::nullopt;
  }
}

std::string json_escape_string(std::string_view text) {
  constexpr char kHexDigits[] = "0123456789ABCDEF";
  std::string out;
  out.reserve(text.size() + 2);
  out.push_back('"');
  for (const char raw : text) {
    const auto c = static_cast<unsigned char>(raw);
    switch (c) {
      case '"': out += "\\\""; break;
      case '\\': out += "\\\\"; break;
      case '\b': out += "\\b"; break;
      case '\f': out += "\\f"; break;
      case '\n': out += "\\n"; break;
      case '\r': out += "\\r"; break;
      case '\t': out += "\\t"; break;
      default:
        if (c < 0x20) {
          out += "\\u00";
          out.push_back(kHexDigits[(c >> 4) & 0xF]);
          out.push_back(kHexDigits[c & 0xF]);
        } else {
          out.push_back(raw);
        }
        break;
    }
  }
  out.push_back('"');
  return out;
}

std::string json_format_double(double value, bool* ok) {
  if (!std::isfinite(value)) {
    if (ok != nullptr) {
      *ok = false;
    }
    return {};
  }
  char buffer[64] = {};
  const auto result = std::to_chars(std::begin(buffer), std::end(buffer), value);
  if (result.ec != std::errc()) {
    if (ok != nullptr) {
      *ok = false;
    }
    return {};
  }
  if (ok != nullptr) {
    *ok = true;
  }
  return std::string(buffer, result.ptr);
}

JsonWriter::JsonWriter() = default;

void JsonWriter::array_prefix() {
  Frame& frame = stack_.back();
  if (frame.count > 0) {
    out_.push_back(',');
  }
  out_.push_back('\n');
  out_.append((stack_.size()) * 2, ' ');
  ++frame.count;
}

void JsonWriter::begin_object() {
  if (!stack_.empty() && !stack_.back().is_object) {
    array_prefix();
  }
  out_.push_back('{');
  stack_.push_back(Frame{true, 0});
}

void JsonWriter::end_object() {
  Frame frame = stack_.back();
  stack_.pop_back();
  if (frame.count > 0) {
    out_.push_back('\n');
    out_.append(stack_.size() * 2, ' ');
  }
  out_.push_back('}');
}

void JsonWriter::begin_array() {
  if (!stack_.empty() && !stack_.back().is_object) {
    array_prefix();
  }
  out_.push_back('[');
  stack_.push_back(Frame{false, 0});
}

void JsonWriter::end_array() {
  Frame frame = stack_.back();
  stack_.pop_back();
  if (frame.count > 0) {
    out_.push_back('\n');
    out_.append(stack_.size() * 2, ' ');
  }
  out_.push_back(']');
}

void JsonWriter::key(std::string_view name) {
  Frame& frame = stack_.back();
  if (frame.count > 0) {
    out_.push_back(',');
  }
  out_.push_back('\n');
  out_.append(stack_.size() * 2, ' ');
  out_ += json_escape_string(name);
  out_ += ": ";
  ++frame.count;
}

void JsonWriter::string_value(std::string_view value) {
  if (!stack_.empty() && !stack_.back().is_object) {
    array_prefix();
  }
  out_ += json_escape_string(value);
}

void JsonWriter::bool_value(bool value) {
  if (!stack_.empty() && !stack_.back().is_object) {
    array_prefix();
  }
  out_ += value ? "true" : "false";
}

void JsonWriter::int_value(int value) {
  if (!stack_.empty() && !stack_.back().is_object) {
    array_prefix();
  }
  out_ += std::to_string(value);
}

void JsonWriter::double_value(double value) {
  if (!stack_.empty() && !stack_.back().is_object) {
    array_prefix();
  }
  bool ok = false;
  std::string formatted = json_format_double(value, &ok);
  if (!ok) {
    throw std::runtime_error("Non-finite number cannot be written as JSON.");
  }
  out_ += formatted;
}

void JsonWriter::null_value() {
  if (!stack_.empty() && !stack_.back().is_object) {
    array_prefix();
  }
  out_ += "null";
}

std::string JsonWriter::take() {
  return std::move(out_);
}

}  // namespace desktop_clock::core::detail
