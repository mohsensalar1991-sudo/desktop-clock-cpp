#include "test_framework.hpp"

#include <array>
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

#include "desktop_clock/core/settings/monitor_identity.hpp"
#include "support/temp_dir.hpp"

namespace settings = desktop_clock::core::settings;

namespace {

std::array<std::uint8_t, 128> make_edid(std::uint16_t product, std::uint32_t serial,
                                        bool serial_descriptor = false,
                                        bool name_descriptor = false,
                                        const char* descriptor_text = nullptr) {
  std::array<std::uint8_t, 128> edid{};
  const std::uint8_t header[8] = {0x00, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0x00};
  for (int i = 0; i < 8; ++i) {
    edid[static_cast<std::size_t>(i)] = header[i];
  }
  // Manufacturer "DEL": D=4, E=5, L=12 in 5-bit packed letters.
  const std::uint16_t manufacturer =
      static_cast<std::uint16_t>((4 << 10) | (5 << 5) | 12);
  edid[8] = static_cast<std::uint8_t>(manufacturer >> 8);
  edid[9] = static_cast<std::uint8_t>(manufacturer & 0xFF);
  edid[10] = static_cast<std::uint8_t>(product & 0xFF);
  edid[11] = static_cast<std::uint8_t>(product >> 8);
  edid[12] = static_cast<std::uint8_t>(serial & 0xFF);
  edid[13] = static_cast<std::uint8_t>((serial >> 8) & 0xFF);
  edid[14] = static_cast<std::uint8_t>((serial >> 16) & 0xFF);
  edid[15] = static_cast<std::uint8_t>((serial >> 24) & 0xFF);
  for (int offset = 54; offset + 18 <= 128; offset += 18) {
    edid[static_cast<std::size_t>(offset + 1)] = 0x00;
  }
  if ((serial_descriptor || name_descriptor) && descriptor_text != nullptr) {
    std::uint8_t* block = edid.data() + 54;
    block[0] = 0x00;
    block[1] = 0x00;
    block[2] = 0x00;
    block[3] = serial_descriptor ? 0xFF : 0xFC;
    block[4] = 0x00;
    for (int i = 0; i < 13; ++i) {
      block[5 + i] = 0x0A;
    }
    int index = 0;
    for (const char* p = descriptor_text; *p != '\0' && index < 13; ++p, ++index) {
      block[5 + index] = static_cast<std::uint8_t>(*p);
    }
    if (index < 13) {
      block[5 + index] = 0x0A;
    }
  }
  return edid;
}

settings::MonitorIdentityEntry make_entry(std::string device, std::string stable,
                                          std::string friendly, int width, int height) {
  settings::MonitorIdentityEntry entry;
  entry.device_name = std::move(device);
  entry.stable_id = std::move(stable);
  entry.friendly_name = std::move(friendly);
  entry.width = width;
  entry.height = height;
  return entry;
}

}  // namespace

TEST_CASE(monitor_identity_edid_parses_manufacturer_product_and_serial) {
  const auto edid = make_edid(0xA09B, 0x12345678);
  CHECK_EQ(settings::monitor_stable_key_from_edid(edid.data(), edid.size()),
           std::string("edid:DEL:A09B:305419896"));
}

TEST_CASE(monitor_identity_edid_uses_serial_descriptor_then_name_then_hash) {
  const auto with_serial = make_edid(0xA09B, 0, /*serial_descriptor=*/true,
                                     /*name_descriptor=*/false, "SN-ABC123");
  CHECK_EQ(settings::monitor_stable_key_from_edid(with_serial.data(), with_serial.size()),
           std::string("edid:DEL:A09B:SN-ABC123"));

  const auto with_name = make_edid(0xA09B, 0, /*serial_descriptor=*/false,
                                   /*name_descriptor=*/true, "TestPanel");
  CHECK_EQ(settings::monitor_stable_key_from_edid(with_name.data(), with_name.size()),
           std::string("edid:DEL:A09B:TestPanel"));

  auto anonymous = make_edid(0xA09B, 0);
  anonymous[126] = 0;  // clear any accidental descriptor tag
  anonymous[127] = 0;
  const std::string hashed = settings::monitor_stable_key_from_edid(anonymous.data(), 128);
  CHECK_STARTS_WITH(hashed, "edid:DEL:A09B:edid-");
  CHECK_EQ(hashed.size(), static_cast<std::size_t>(std::string("edid:DEL:A09B:edid-").size() + 16));
  CHECK_EQ(hashed, settings::monitor_stable_key_from_edid(anonymous.data(), 128));

  auto changed = anonymous;
  changed[127] = 0x55;
  const std::string changed_hash = settings::monitor_stable_key_from_edid(changed.data(), 128);
  CHECK(changed_hash != hashed);
}

TEST_CASE(monitor_identity_edid_rejects_invalid_blocks) {
  const auto valid = make_edid(0xA09B, 1);
  CHECK(settings::monitor_stable_key_from_edid(nullptr, 0).empty());
  CHECK(settings::monitor_stable_key_from_edid(valid.data(), 127).empty());

  auto bad_header = valid;
  bad_header[0] = 0x01;
  CHECK(settings::monitor_stable_key_from_edid(bad_header.data(), 128).empty());

  auto bad_manufacturer = valid;
  bad_manufacturer[8] = 0x00;
  bad_manufacturer[9] = 0x00;
  CHECK(settings::monitor_stable_key_from_edid(bad_manufacturer.data(), 128).empty());
}

TEST_CASE(monitor_identity_fallback_key_uses_name_and_resolution) {
  CHECK_EQ(settings::monitor_fallback_stable_key("DELL U2720Q", 3840, 2160),
           std::string("name:DELL-U2720Q:3840x2160"));
  CHECK_EQ(settings::monitor_fallback_stable_key("", 1920, 1080),
           std::string("name:display:1920x1080"));
  CHECK_EQ(settings::monitor_fallback_stable_key("DELL U2720Q", 0, 0),
           std::string("name:DELL-U2720Q"));
}

TEST_CASE(monitor_identity_store_round_trips_and_creates_data_directory) {
  test_support::TempDir temp;
  const std::filesystem::path directory = temp.path() / "nested";
  settings::MonitorIdentityStore store(directory);
  CHECK_EQ(store.path().filename(), std::filesystem::path("monitors.json"));
  CHECK(store.load().empty());

  const std::vector<settings::MonitorIdentityEntry> entries = {
      make_entry("\\\\.\\DISPLAY1", "edid:DEL:A09B:305419896", "DELL U2720Q", 3840, 2160),
      make_entry("\\\\.\\DISPLAY2", "name:LG-UltraGear:2560x1440", "LG UltraGear", 2560, 1440),
  };
  CHECK(store.save(entries));
  CHECK(test_support::file_exists(directory / "monitors.json"));
  CHECK(!test_support::file_exists(directory / "settings.json"));
  const std::vector<settings::MonitorIdentityEntry> loaded = store.load();
  CHECK_EQ(loaded.size(), static_cast<std::size_t>(2));
  CHECK_EQ(loaded[0].device_name, std::string("\\\\.\\DISPLAY1"));
  CHECK_EQ(loaded[0].stable_id, std::string("edid:DEL:A09B:305419896"));
  CHECK_EQ(loaded[0].friendly_name, std::string("DELL U2720Q"));
  CHECK_EQ(loaded[0].width, 3840);
  CHECK_EQ(loaded[0].height, 2160);
  CHECK_EQ(loaded[1].device_name, std::string("\\\\.\\DISPLAY2"));
  CHECK_EQ(loaded[1].stable_id, std::string("name:LG-UltraGear:2560x1440"));
}

TEST_CASE(monitor_identity_store_ignores_corrupt_or_oversized_files_and_normalises) {
  test_support::TempDir temp;
  settings::MonitorIdentityStore store(temp.path());

  CHECK(test_support::write_file(store.path(), "{ not json"));
  CHECK(store.load().empty());

  CHECK(test_support::write_file(
      store.path(),
      R"({"version":1,"monitors":[{"deviceName":"\\\\.\\DISPLAY1","stableId":"edid:DEL:A09B:1"}]})"));
  CHECK_EQ(store.load().size(), static_cast<std::size_t>(1));

  std::string huge = "{\"version\":1,\"monitors\":[";
  huge += std::string(300 * 1024, ' ');
  huge += "]}";
  CHECK(test_support::write_file(store.path(), huge));
  CHECK(store.load().empty());

  std::vector<settings::MonitorIdentityEntry> many;
  for (int i = 0; i < 100; ++i) {
    many.push_back(make_entry("\\\\.\\DISPLAY" + std::to_string(i + 1),
                              "edid:DEL:A09B:" + std::to_string(i + 1), "Monitor", 1920, 1080));
  }
  many.push_back(many.front());  // duplicate device/stable pair
  CHECK(store.save(many));
  const std::vector<settings::MonitorIdentityEntry> loaded = store.load();
  CHECK_EQ(loaded.size(), settings::MonitorIdentityStore::kMaxEntries);
  CHECK(loaded.front() == many.front());
  CHECK_EQ(loaded[1].device_name, std::string("\\\\.\\DISPLAY2"));
}

TEST_CASE(monitor_identity_merge_keeps_current_first_and_old_aliases) {
  const std::vector<settings::MonitorIdentityEntry> remembered = {
      make_entry("\\\\.\\DISPLAY2", "edid:DEL:A09B:1", "DELL U2720Q", 3840, 2160),
      make_entry("\\\\.\\DISPLAY9", "edid:DEL:A09B:9", "Disconnected", 1920, 1080),
  };
  const std::vector<settings::MonitorIdentityEntry> current = {
      make_entry("\\\\.\\DISPLAY1", "edid:DEL:A09B:0", "Primary", 1920, 1080),
      make_entry("\\\\.\\DISPLAY3", "edid:DEL:A09B:1", "DELL U2720Q", 3840, 2160),
  };
  const std::vector<settings::MonitorIdentityEntry> merged =
      settings::MonitorIdentityStore::merge(remembered, current);
  CHECK_EQ(merged.size(), static_cast<std::size_t>(4));
  CHECK_EQ(merged[0].device_name, std::string("\\\\.\\DISPLAY1"));
  CHECK_EQ(merged[1].device_name, std::string("\\\\.\\DISPLAY3"));
  CHECK_EQ(merged[2].device_name, std::string("\\\\.\\DISPLAY2"));
  CHECK_EQ(merged[2].stable_id, std::string("edid:DEL:A09B:1"));
  CHECK_EQ(merged[3].device_name, std::string("\\\\.\\DISPLAY9"));

  // A current mapping replaces the remembered one for the same device name.
  const std::vector<settings::MonitorIdentityEntry> renumbered = {
      make_entry("\\\\.\\DISPLAY2", "edid:DEL:A09B:7", "New panel", 2560, 1440),
  };
  const std::vector<settings::MonitorIdentityEntry> replaced =
      settings::MonitorIdentityStore::merge(remembered, renumbered);
  CHECK_EQ(replaced.size(), static_cast<std::size_t>(2));
  CHECK_EQ(replaced[0].stable_id, std::string("edid:DEL:A09B:7"));
  CHECK_EQ(replaced[1].device_name, std::string("\\\\.\\DISPLAY9"));
}

TEST_CASE(monitor_identity_resolve_matches_exact_then_remembers_renumbered_display) {
  const std::vector<settings::MonitorIdentityEntry> remembered = {
      make_entry("\\\\.\\DISPLAY2", "edid:DEL:A09B:1", "DELL U2720Q", 3840, 2160),
  };
  const std::vector<settings::MonitorIdentityEntry> current = {
      make_entry("\\\\.\\DISPLAY1", "edid:DEL:A09B:0", "Primary", 1920, 1080),
      make_entry("\\\\.\\DISPLAY3", "edid:DEL:A09B:1", "DELL U2720Q", 3840, 2160),
  };
  CHECK_EQ(settings::MonitorIdentityStore::resolve_device_name("", current, remembered),
           std::string());
  CHECK_EQ(settings::MonitorIdentityStore::resolve_device_name("\\\\.\\MISSING", current,
                                                               remembered),
           std::string());
  CHECK_EQ(settings::MonitorIdentityStore::resolve_device_name("\\\\.\\display3", current,
                                                               remembered),
           std::string("\\\\.\\DISPLAY3"));
  CHECK_EQ(settings::MonitorIdentityStore::resolve_device_name("\\\\.\\DISPLAY2", current,
                                                               remembered),
           std::string("\\\\.\\DISPLAY3"));
  CHECK_EQ(settings::MonitorIdentityStore::resolve_device_name("edid:DEL:A09B:1", current,
                                                               remembered),
           std::string("\\\\.\\DISPLAY3"));
  CHECK_EQ(settings::MonitorIdentityStore::resolve_device_name("\\\\.\\DISPLAY1", current,
                                                               remembered),
           std::string("\\\\.\\DISPLAY1"));
}

TEST_CASE(monitor_identity_resolve_disambiguates_duplicate_stable_ids) {
  const std::vector<settings::MonitorIdentityEntry> remembered = {
      make_entry("\\\\.\\DISPLAY2", "edid:DEL:A09B:1", "LG UltraGear", 2560, 1440),
  };
  const std::vector<settings::MonitorIdentityEntry> current = {
      make_entry("\\\\.\\DISPLAY3", "edid:DEL:A09B:1", "DELL U2720Q", 3840, 2160),
      make_entry("\\\\.\\DISPLAY4", "edid:DEL:A09B:1", "LG UltraGear", 2560, 1440),
  };
  CHECK_EQ(settings::MonitorIdentityStore::resolve_device_name("\\\\.\\DISPLAY2", current,
                                                               remembered),
           std::string("\\\\.\\DISPLAY4"));
}

TEST_CASE(monitor_identity_store_never_touches_settings_json) {
  test_support::TempDir temp;
  settings::MonitorIdentityStore store(temp.path());
  CHECK(store.save({make_entry("\\\\.\\DISPLAY1", "edid:DEL:A09B:1", "DELL", 1920, 1080)}));
  CHECK(test_support::file_exists(store.path()));
  CHECK(!test_support::file_exists(temp.path() / "settings.json"));
  CHECK(!test_support::file_exists(temp.path() / "settings.ui.json"));
}

