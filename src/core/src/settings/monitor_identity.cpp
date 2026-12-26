#include "desktop_clock/core/settings/monitor_identity.hpp"

#include <algorithm>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <string_view>
#include <system_error>
#include <utility>

#include "internal/json.hpp"

namespace desktop_clock::core::settings {
namespace {

constexpr std::size_t kMaxMonitorsFileBytes = 256 * 1024;

char ascii_lower_char(char c) {
  return (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c;
}

bool equals_ignore_ascii_case(std::string_view left, std::string_view right) {
  if (left.size() != right.size()) {
    return false;
  }
  for (std::size_t i = 0; i < left.size(); ++i) {
    if (ascii_lower_char(left[i]) != ascii_lower_char(right[i])) {
      return false;
    }
  }
  return true;
}

std::string trim_ascii(std::string_view text) {
  std::size_t begin = 0;
  std::size_t end = text.size();
  auto space = [](char c) {
    return c == ' ' || c == '\t' || c == '\r' || c == '\n' || c == '\f' || c == '\v';
  };
  while (begin < end && space(text[begin])) {
    ++begin;
  }
  while (end > begin && space(text[end - 1])) {
    --end;
  }
  return std::string(text.substr(begin, end - begin));
}

std::string sanitize_key_part(std::string_view text, std::size_t max_length) {
  std::string result;
  result.reserve(std::min(max_length, text.size()));
  bool last_dash = false;
  for (const char c : text) {
    if (result.size() >= max_length) {
      break;
    }
    const unsigned char byte = static_cast<unsigned char>(c);
    if (byte < 0x20 || byte >= 0x7F) {
      continue;
    }
    if (c == ' ' || c == '\t') {
      if (!last_dash && !result.empty()) {
        result.push_back('-');
        last_dash = true;
      }
      continue;
    }
    result.push_back(c);
    last_dash = false;
  }
  while (!result.empty() && result.back() == '-') {
    result.pop_back();
  }
  return result;
}

std::string hex_fixed(std::uint64_t value, int width) {
  char buffer[24] = {};
  std::snprintf(buffer, sizeof(buffer), "%0*llX", width, static_cast<unsigned long long>(value));
  return buffer;
}

std::string edid_descriptor_text(const std::uint8_t* data, std::size_t size, std::uint8_t tag) {
  if (data == nullptr || size < 128) {
    return {};
  }
  for (int offset = 54; offset + 18 <= 128; offset += 18) {
    const std::uint8_t* block = data + offset;
    if (block[0] != 0 || block[1] != 0 || block[3] != tag) {
      continue;
    }
    std::string text;
    for (int i = 5; i < 18; ++i) {
      const unsigned char byte = block[i];
      if (byte == 0x0A || byte == 0x00) {
        break;
      }
      if (byte >= 0x20 && byte < 0x7F) {
        text.push_back(static_cast<char>(byte));
      }
    }
    text = trim_ascii(text);
    if (!text.empty()) {
      return text;
    }
  }
  return {};
}

std::uint64_t fnv1a64(const std::uint8_t* data, std::size_t size) {
  std::uint64_t hash = 1469598103934665603ULL;
  for (std::size_t i = 0; i < size; ++i) {
    hash ^= static_cast<std::uint64_t>(data[i]);
    hash *= 1099511628211ULL;
  }
  return hash;
}

bool read_text_file(const std::filesystem::path& path, std::string& contents) {
  std::error_code ec;
  const auto size = std::filesystem::file_size(path, ec);
  if (ec || size > kMaxMonitorsFileBytes) {
    return false;
  }
  std::ifstream input(path, std::ios::binary);
  if (!input) {
    return false;
  }
  std::ostringstream buffer;
  buffer << input.rdbuf();
  if (!input.good() && !input.eof()) {
    return false;
  }
  contents = buffer.str();
  return true;
}

bool write_text_file(const std::filesystem::path& path, std::string_view contents) {
  std::ofstream output(path, std::ios::binary | std::ios::trunc);
  if (!output) {
    return false;
  }
  output.write(contents.data(), static_cast<std::streamsize>(contents.size()));
  output.flush();
  return output.good();
}

bool atomic_write_file(const std::filesystem::path& path, std::string_view contents) {
  std::error_code ec;
  const std::filesystem::path parent = path.parent_path();
  if (!parent.empty()) {
    std::filesystem::create_directories(parent, ec);
    if (ec) {
      return false;
    }
  }
  std::filesystem::path temporary = path;
  temporary += ".tmp";
  if (!write_text_file(temporary, contents)) {
    std::filesystem::remove(temporary, ec);
    return false;
  }
  std::filesystem::rename(temporary, path, ec);
  if (ec) {
    std::error_code remove_ec;
    std::filesystem::remove(path, remove_ec);
    ec.clear();
    std::filesystem::rename(temporary, path, ec);
    if (ec) {
      std::filesystem::remove(temporary, remove_ec);
      return false;
    }
  }
  return true;
}

std::vector<MonitorIdentityEntry> normalize_entries(
    const std::vector<MonitorIdentityEntry>& input) {
  std::vector<MonitorIdentityEntry> result;
  for (const MonitorIdentityEntry& entry : input) {
    if (result.size() >= MonitorIdentityStore::kMaxEntries) {
      break;
    }
    MonitorIdentityEntry clean;
    clean.device_name = trim_ascii(entry.device_name);
    clean.stable_id = trim_ascii(entry.stable_id);
    clean.friendly_name = trim_ascii(entry.friendly_name);
    clean.width = std::max(0, entry.width);
    clean.height = std::max(0, entry.height);
    if (clean.device_name.empty() || clean.stable_id.empty()) {
      continue;
    }
    bool duplicate = false;
    for (const MonitorIdentityEntry& existing : result) {
      if (equals_ignore_ascii_case(existing.device_name, clean.device_name) &&
          existing.stable_id == clean.stable_id) {
        duplicate = true;
        break;
      }
    }
    if (!duplicate) {
      result.push_back(std::move(clean));
    }
  }
  return result;
}

}  // namespace

std::string monitor_stable_key_from_edid(const std::uint8_t* data, std::size_t size) {
  if (data == nullptr || size < 128) {
    return {};
  }
  static constexpr std::uint8_t kHeader[8] = {0x00, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0x00};
  for (int i = 0; i < 8; ++i) {
    if (data[i] != kHeader[i]) {
      return {};
    }
  }
  const std::uint16_t manufacturer =
      static_cast<std::uint16_t>((static_cast<std::uint16_t>(data[8]) << 8) | data[9]);
  const int m0 = (manufacturer >> 10) & 0x1F;
  const int m1 = (manufacturer >> 5) & 0x1F;
  const int m2 = manufacturer & 0x1F;
  if (m0 < 1 || m0 > 26 || m1 < 1 || m1 > 26 || m2 < 1 || m2 > 26) {
    return {};
  }
  std::string id = "edid:";
  id.push_back(static_cast<char>('A' + m0 - 1));
  id.push_back(static_cast<char>('A' + m1 - 1));
  id.push_back(static_cast<char>('A' + m2 - 1));
  id.push_back(':');
  const std::uint16_t product =
      static_cast<std::uint16_t>(data[10] | (static_cast<std::uint16_t>(data[11]) << 8));
  id += hex_fixed(product, 4);
  id.push_back(':');
  const std::uint32_t serial = static_cast<std::uint32_t>(data[12]) |
                               (static_cast<std::uint32_t>(data[13]) << 8) |
                               (static_cast<std::uint32_t>(data[14]) << 16) |
                               (static_cast<std::uint32_t>(data[15]) << 24);
  if (serial != 0) {
    id += std::to_string(serial);
    return id;
  }
  std::string serial_text = sanitize_key_part(edid_descriptor_text(data, size, 0xFF), 32);
  if (serial_text.empty()) {
    serial_text = sanitize_key_part(edid_descriptor_text(data, size, 0xFC), 32);
  }
  if (!serial_text.empty()) {
    id += serial_text;
    return id;
  }
  id += "edid-" + hex_fixed(fnv1a64(data, 128), 16);
  return id;
}

std::string monitor_fallback_stable_key(const std::string& friendly_name, int width, int height) {
  std::string name = sanitize_key_part(friendly_name, 48);
  if (name.empty()) {
    name = "display";
  }
  std::string key = "name:" + name;
  if (width > 0 && height > 0) {
    key += ":" + std::to_string(width) + "x" + std::to_string(height);
  }
  return key;
}

MonitorIdentityStore::MonitorIdentityStore(std::filesystem::path data_directory)
    : data_directory_(std::move(data_directory)) {}

std::filesystem::path MonitorIdentityStore::path() const {
  return data_directory_ / kFileName;
}

std::vector<MonitorIdentityEntry> MonitorIdentityStore::load() const {
  std::vector<MonitorIdentityEntry> entries;
  std::string contents;
  if (!read_text_file(path(), contents)) {
    return entries;
  }
  detail::JsonParseOptions options;
  options.allow_comments = false;
  options.allow_trailing_commas = false;
  std::string error;
  const auto parsed = detail::parse_json(contents, options, &error);
  if (!parsed.has_value() || !parsed->is_object()) {
    return entries;
  }
  const detail::JsonValue* monitors = parsed->find("monitors");
  if (monitors == nullptr || !monitors->is_array()) {
    return entries;
  }
  for (const detail::JsonValue& item : monitors->array) {
    if (!item.is_object()) {
      continue;
    }
    const detail::JsonValue* device = item.find("deviceName");
    const detail::JsonValue* stable = item.find("stableId");
    if (device == nullptr || stable == nullptr || !device->is_string() ||
        !stable->is_string()) {
      continue;
    }
    MonitorIdentityEntry entry;
    entry.device_name = device->string;
    entry.stable_id = stable->string;
    if (const detail::JsonValue* friendly = item.find("friendlyName")) {
      if (friendly->is_string()) {
        entry.friendly_name = friendly->string;
      }
    }
    if (const detail::JsonValue* width = item.find("width")) {
      if (width->is_number()) {
        const auto value = width->as_int32();
        if (value.has_value()) {
          entry.width = *value;
        }
      }
    }
    if (const detail::JsonValue* height = item.find("height")) {
      if (height->is_number()) {
        const auto value = height->as_int32();
        if (value.has_value()) {
          entry.height = *value;
        }
      }
    }
    entries.push_back(std::move(entry));
  }
  return normalize_entries(entries);
}

bool MonitorIdentityStore::save(const std::vector<MonitorIdentityEntry>& entries) const {
  try {
    const std::vector<MonitorIdentityEntry> clean = normalize_entries(entries);
    detail::JsonWriter writer;
    writer.begin_object();
    writer.key("version");
    writer.int_value(1);
    writer.key("monitors");
    writer.begin_array();
    for (const MonitorIdentityEntry& entry : clean) {
      writer.begin_object();
      writer.key("deviceName");
      writer.string_value(entry.device_name);
      writer.key("stableId");
      writer.string_value(entry.stable_id);
      writer.key("friendlyName");
      writer.string_value(entry.friendly_name);
      writer.key("width");
      writer.int_value(std::max(0, entry.width));
      writer.key("height");
      writer.int_value(std::max(0, entry.height));
      writer.end_object();
    }
    writer.end_array();
    writer.end_object();
    return atomic_write_file(path(), writer.take());
  } catch (const std::exception&) {
    return false;
  }
}

std::vector<MonitorIdentityEntry> MonitorIdentityStore::merge(
    const std::vector<MonitorIdentityEntry>& remembered,
    const std::vector<MonitorIdentityEntry>& current) {
  std::vector<MonitorIdentityEntry> result = normalize_entries(current);
  const std::vector<MonitorIdentityEntry> previous = normalize_entries(remembered);
  for (const MonitorIdentityEntry& entry : previous) {
    if (result.size() >= kMaxEntries) {
      break;
    }
    bool device_taken = false;
    for (const MonitorIdentityEntry& existing : result) {
      if (equals_ignore_ascii_case(existing.device_name, entry.device_name)) {
        device_taken = true;
        break;
      }
    }
    if (device_taken) {
      continue;
    }
    result.push_back(entry);
  }
  return result;
}

std::string MonitorIdentityStore::resolve_device_name(
    const std::string& saved_device_name,
    const std::vector<MonitorIdentityEntry>& current,
    const std::vector<MonitorIdentityEntry>& remembered) {
  if (saved_device_name.empty()) {
    return {};
  }
  for (const MonitorIdentityEntry& entry : current) {
    if (!entry.device_name.empty() &&
        equals_ignore_ascii_case(entry.device_name, saved_device_name)) {
      return entry.device_name;
    }
  }
  std::string stable_id;
  std::string saved_friendly;
  int saved_width = 0;
  int saved_height = 0;
  for (const MonitorIdentityEntry& entry : remembered) {
    if (entry.stable_id.empty() || entry.device_name.empty()) {
      continue;
    }
    if (equals_ignore_ascii_case(entry.device_name, saved_device_name)) {
      stable_id = entry.stable_id;
      saved_friendly = entry.friendly_name;
      saved_width = entry.width;
      saved_height = entry.height;
      break;
    }
  }
  if (stable_id.empty()) {
    for (const MonitorIdentityEntry& entry : current) {
      if (entry.stable_id == saved_device_name) {
        stable_id = entry.stable_id;
        break;
      }
    }
  }
  if (stable_id.empty()) {
    return {};
  }
  std::vector<const MonitorIdentityEntry*> candidates;
  for (const MonitorIdentityEntry& entry : current) {
    if (!entry.device_name.empty() && entry.stable_id == stable_id) {
      candidates.push_back(&entry);
    }
  }
  if (candidates.empty()) {
    return {};
  }
  if (candidates.size() == 1) {
    return candidates.front()->device_name;
  }
  for (const MonitorIdentityEntry* candidate : candidates) {
    const bool friendly_matches =
        !saved_friendly.empty() &&
        equals_ignore_ascii_case(candidate->friendly_name, saved_friendly);
    const bool size_matches =
        saved_width > 0 && saved_height > 0 && candidate->width == saved_width &&
        candidate->height == saved_height;
    if (friendly_matches && size_matches) {
      return candidate->device_name;
    }
  }
  for (const MonitorIdentityEntry* candidate : candidates) {
    if (saved_width > 0 && saved_height > 0 && candidate->width == saved_width &&
        candidate->height == saved_height) {
      return candidate->device_name;
    }
  }
  return candidates.front()->device_name;
}

}  // namespace desktop_clock::core::settings
