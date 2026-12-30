// HTTP handlers of lib/WebServer, and the parsing and radio code behind them

#include <Arduino.h>
#include <FakeRadio.h>
#include <GroupAlias.h>
#include <MiLightClient.h>
#include <NativeClock.h>
#include <NativeFS.h>
#include <PacketSender.h>
#include <ParsedColor.h>
#include <RadioSwitchboard.h>
#include <Settings.h>
#include <StreamString.h>
#include <unity.h>

#include "lt8900.h"

// The server calls board functions that the shared Esp shim does not have
class FakeEsp : public EspClass {
public:
  void restart() {}
  void eraseConfig() {}
  uint32_t getFreeSketchSpace() { return 0x100000; }
};
static FakeEsp fakeEsp;
#define ESP fakeEsp

struct FakeUpdate {
  bool begin(uint32_t) { return true; }
  size_t write(uint8_t*, size_t size) { return size; }
  bool end(bool) { return true; }
  bool hasError() { return false; }
  void printError(Print&) {}
};
static FakeUpdate Update;

#include "../../lib/WebServer/MiLightHttpServer.cpp"

// 32 bytes, the longest name allowed
static const std::string LONGEST_NAME = "abcdefghijklmnopqrstuvwxyz012345";

// Like FakeRadioFactory, but a radio that announces packets and then fails to read them
class FailingRadioFactory : public MiLightRadioFactory {
public:
  size_t lastCapacity = 0;
  std::vector<uint8_t> leftover;

  std::shared_ptr<MiLightRadio> create(const MiLightRadioConfig& config) override {
    return std::make_shared<Radio>(*this, config);
  }

private:
  class Radio : public MiLightRadio {
  public:
    Radio(FailingRadioFactory& factory, const MiLightRadioConfig& config) : factory(factory), _config(config) {}
    int begin() override { return 0; }
    int configure() override { return 0; }
    int resend() override { return 0; }
    int write(uint8_t[], size_t) override { return 0; }
    const MiLightRadioConfig& config() override { return _config; }

    bool available() override {
      NativeClock::advance(1000);
      return true;
    }

    // The buffer can hold an earlier packet, as an uninitialised stack buffer does on the device
    int read(uint8_t frame[], size_t& length) override {
      factory.lastCapacity = length;
      std::copy(factory.leftover.begin(), factory.leftover.end(), frame);
      return -1;
    }

  private:
    FailingRadioFactory& factory;
    const MiLightRadioConfig& _config;
  };
};

class TestServer : public MiLightHttpServer {
public:
  using MiLightHttpServer::MiLightHttpServer;
  using MiLightHttpServer::server;
};

// A hub with everything the HTTP server needs
struct Hub {
  Settings settings;
  std::shared_ptr<FakeRadioFactory> radio = std::make_shared<FakeRadioFactory>();
  GroupStateStore* stateStore = new GroupStateStore(10, 0);
  RadioSwitchboard* radios;
  PacketSender* sender;
  TransitionController transitions;
  MiLightClient* client;
  std::unique_ptr<TestServer> http;

  explicit Hub(std::shared_ptr<MiLightRadioFactory> factory = nullptr) {
    radios = new RadioSwitchboard(factory ? factory : radio, stateStore, settings);
    sender = new PacketSender(*radios, settings, [](uint8_t*, const MiLightRemoteConfig&) {});
    client = new MiLightClient(*radios, *sender, stateStore, settings, transitions);
    http.reset(new TestServer(settings, client, stateStore, sender, radios, transitions));
    http->begin();
  }

  ~Hub() {
    http.reset();
    delete client;
    delete sender;
    delete radios;
    delete stateStore;
  }

  FakeResponse request(HTTPMethod method, const char* path, const std::string& body = "", const std::string& file = "") {
    return http->server.request(method, path, body, file);
  }

  size_t packetsSent() {
    while (sender->isSending()) {
      sender->loop();
    }
    return radio->sent.size();
  }
};

static std::string aliasBody(const std::string& nameJson, const char* type = "rgb_cct") {
  return "{\"alias\":" + nameJson + ",\"device_id\":1,\"group_id\":2,\"device_type\":\"" + type + "\"}";
}

static std::string quoted(const std::string& s) {
  return "\"" + s + "\"";
}

// Fields of an aliases file joined by NUL, without one at the end
static std::string joined(const std::vector<std::string>& fields) {
  std::string result;
  for (size_t i = 0; i < fields.size(); ++i) {
    result += (i == 0 ? "" : std::string(1, '\0')) + fields[i];
  }
  return result;
}

static std::map<String, GroupAlias> loadAliases(const std::string& content) {
  StreamString stream;
  stream.write(reinterpret_cast<const uint8_t*>(content.data()), content.length());
  std::map<String, GroupAlias> aliases;
  GroupAlias::loadAliases(stream, aliases);
  return aliases;
}

void setUp() {
  NativeFS::reset();
  NativeClock::reset();
}

void tearDown() {}

// M2

void test_listen_rejects_unknown_type() {
  Hub hub;
  FakeResponse response = hub.request(HTTP_GET, "/gateway_traffic/bogus");

  TEST_ASSERT_EQUAL(400, response.code);
  TEST_ASSERT_TRUE(response.body.find("Unknown device type") != std::string::npos);
}

void test_listen_returns_packet() {
  Hub hub;
  hub.radio->incoming.push_back(
    {&FUT092Config.radioConfig, {0x00, 0xDB, 0xE1, 0x24, 0x64, 0x3C, 0x47, 0x66, 0x31}}
  );
  FakeResponse response = hub.request(HTTP_GET, "/gateway_traffic/rgb_cct");

  TEST_ASSERT_EQUAL(200, response.code);
  TEST_ASSERT_TRUE(response.body.find("rgb_cct packet received") != std::string::npos);
}

// M3

void test_batch_update_sends_to_every_gateway() {
  Hub hub;
  hub.settings.packetRepeats = 1;
  hub.settings.httpRepeatFactor = 1;
  FakeResponse response = hub.request(HTTP_PUT, "/gateways", R"([{"update":{"status":"on"},"gateways":[
    {"device_id":1,"group_id":1,"device_type":"rgb_cct"},
    {"device_id":2,"group_id":1,"device_type":"rgbw"}]}])");

  TEST_ASSERT_EQUAL(200, response.code);
  TEST_ASSERT_GREATER_OR_EQUAL(2, hub.packetsSent());
}

static void assertBatchRejected(const char* secondGateway) {
  Hub hub;
  std::string body = R"([{"update":{"status":"on"},"gateways":[{"device_id":1,"group_id":1,"device_type":"rgb_cct"}]},)";
  body += R"({"update":{"status":"on"},"gateways":[)" + std::string(secondGateway) + "]}]";
  FakeResponse response = hub.request(HTTP_PUT, "/gateways", body);

  TEST_ASSERT_EQUAL_MESSAGE(400, response.code, secondGateway);
  TEST_ASSERT_EQUAL_MESSAGE(0, hub.packetsSent(), secondGateway);
}

void test_batch_update_rejects_bad_type_and_sends_nothing() {
  assertBatchRejected(R"({"device_id":2,"group_id":1,"device_type":"bogus"})");
  assertBatchRejected(R"({"device_id":2,"group_id":1})");
  assertBatchRejected(R"({"device_id":2,"group_id":1,"device_type":2})");
}

// M5

void test_color_string_length_is_limited() {
  JsonDocument doc;

  doc["color"] = "255,128,0" + std::string(22, ' '); // 31 characters
  ParsedColor color = ParsedColor::fromJson(doc["color"]);
  TEST_ASSERT_TRUE(color.success);
  TEST_ASSERT_EQUAL(255, color.r);
  TEST_ASSERT_EQUAL(128, color.g);

  doc["color"] = "255,128,0" + std::string(23, ' ');
  TEST_ASSERT_FALSE(ParsedColor::fromJson(doc["color"]).success);

  doc["color"] = "255,128,0" + std::string(1500, ' ');
  TEST_ASSERT_FALSE(ParsedColor::fromJson(doc["color"]).success);
}

void test_too_long_color_sends_nothing() {
  Hub hub;
  hub.request(HTTP_PUT, "/gateways/1/rgb_cct/1", "{\"color\":\"255,128,0" + std::string(1500, ' ') + "\"}");
  TEST_ASSERT_EQUAL(0, hub.packetsSent());
}

// M6

void test_switchboard_read_passes_capacity_and_reports_failure() {
  Settings settings;
  GroupStateStore stateStore(10, 0);
  auto factory = std::make_shared<FailingRadioFactory>();
  RadioSwitchboard radios(factory, &stateStore, settings);
  uint8_t packet[MILIGHT_MAX_PACKET_LENGTH];

  radios.switchRadio(static_cast<size_t>(0));
  TEST_ASSERT_EQUAL(0, radios.read(packet));
  TEST_ASSERT_EQUAL(MILIGHT_MAX_PACKET_LENGTH, factory->lastCapacity);
}

void test_listen_ignores_failed_read() {
  auto factory = std::make_shared<FailingRadioFactory>();
  factory->leftover = {0x00, 0xDB, 0xE1, 0x24, 0x64, 0x3C, 0x47, 0x66, 0x31};
  Hub hub(factory);

  TEST_ASSERT_EQUAL(408, hub.request(HTTP_GET, "/gateway_traffic/rgb_cct").code);
}

void test_lt8900_read() {
  auto radio = createLT8900(FUT096Config.radioConfig, {7, 1, 2, 3, 4, 5, 6, 7});
  uint8_t packet[MILIGHT_MAX_PACKET_LENGTH] = {0};
  const uint8_t expected[] = {1, 2, 3, 4, 5, 6, 7};
  size_t length = sizeof(packet);

  TEST_ASSERT_EQUAL(7, radio->read(packet, length));
  TEST_ASSERT_EQUAL(7, length);
  TEST_ASSERT_EQUAL_HEX8_ARRAY(expected, packet, 7);
}

void test_lt8900_read_respects_capacity() {
  auto radio = createLT8900(FUT096Config.radioConfig, {7, 1, 2, 3, 4, 5, 6, 7});
  uint8_t packet[MILIGHT_MAX_PACKET_LENGTH] = {0};
  const uint8_t expected[] = {1, 2, 3, 0, 0, 0, 0, 0, 0};
  size_t length = 3;

  radio->read(packet, length);
  TEST_ASSERT_EQUAL(3, length);
  TEST_ASSERT_EQUAL_HEX8_ARRAY(expected, packet, sizeof(packet));
}

void test_lt8900_failed_read_has_no_length() {
  auto radio = createLT8900(FUT096Config.radioConfig, {7, 1, 2, 3, 4, 5, 6, 7});
  // read() sees a packet, then the checksum error when it checks again before reading the FIFO
  failLT8900Status(1);
  uint8_t packet[MILIGHT_MAX_PACKET_LENGTH] = {0};
  size_t length = sizeof(packet);

  TEST_ASSERT_LESS_THAN(0, radio->read(packet, length));
  TEST_ASSERT_EQUAL(0, length);
}

// M7

void test_longest_alias_round_trip() {
  std::map<String, GroupAlias> aliases;
  aliases[LONGEST_NAME.c_str()] = GroupAlias(1, LONGEST_NAME.c_str(), BulbId(0x1234, 1, REMOTE_TYPE_RGB_CCT));
  aliases["b"] = GroupAlias(2, "b", BulbId(5, 3, REMOTE_TYPE_RGBW));

  StreamString stream;
  GroupAlias::saveAliases(stream, aliases);
  std::map<String, GroupAlias> loaded;
  GroupAlias::loadAliases(stream, loaded);

  TEST_ASSERT_EQUAL(2, loaded.size());
  TEST_ASSERT_TRUE(loaded[LONGEST_NAME.c_str()].bulbId == BulbId(0x1234, 1, REMOTE_TYPE_RGB_CCT));
  TEST_ASSERT_EQUAL(2, loaded["b"].id);
  TEST_ASSERT_TRUE(loaded["b"].bulbId == BulbId(5, 3, REMOTE_TYPE_RGBW));
}

void test_too_long_alias_in_file_is_cut() {
  auto aliases = loadAliases(joined({"2", "1", LONGEST_NAME + "678", "rgb", "7", "0", "2", "b", "rgbw", "5", "3", ""}));

  TEST_ASSERT_EQUAL(2, aliases.size());
  TEST_ASSERT_TRUE(aliases[LONGEST_NAME.c_str()].bulbId == BulbId(7, 0, REMOTE_TYPE_RGB));
  TEST_ASSERT_TRUE(aliases["b"].bulbId == BulbId(5, 3, REMOTE_TYPE_RGBW));
}

// As uploaded by test/remote/spec/rest_spec.rb
void test_alias_file_without_last_terminator() {
  std::vector<std::string> fields = {"20"};
  for (int i = 1; i <= 20; ++i) {
    for (const std::string& field : {std::to_string(i), "test" + std::to_string(i), std::string("rgb_cct"), std::to_string(i), std::string("1")}) {
      fields.push_back(field);
    }
  }
  Hub hub;
  FakeResponse response = hub.request(HTTP_POST, "/aliases.bin", "", joined(fields));

  TEST_ASSERT_EQUAL(200, response.code);
  TEST_ASSERT_EQUAL(20, hub.settings.groupIdAliases.size());
  TEST_ASSERT_TRUE(hub.settings.groupIdAliases["test20"].bulbId == BulbId(20, 1, REMOTE_TYPE_RGB_CCT));
}

// A bad upload changes neither the file nor the live aliases
void test_upload_rejects_damaged_alias_file() {
  const std::string good = joined({"2", "1", "first", "rgb", "71", "4", "2", "second", "rgbw", "52", "3", ""});
  Hub hub;
  TEST_ASSERT_EQUAL(200, hub.request(HTTP_POST, "/aliases.bin", "", good).code);
  const std::string stored = NativeFS::read("/aliases.bin");

  std::vector<std::string> bad = {"", "text", R"({"hostname":"hub","packet_repeats":50})", std::string("2 \0", 3)};
  // Without its last terminator the file is still complete
  for (size_t length = 1; length < good.length() - 1; ++length) {
    bad.push_back(good.substr(0, length));
  }

  for (const std::string& file : bad) {
    FakeResponse response = hub.request(HTTP_POST, "/aliases.bin", "", file);
    TEST_ASSERT_EQUAL_MESSAGE(400, response.code, file.c_str());
    TEST_ASSERT_TRUE_MESSAGE(response.body.find("error") != std::string::npos, file.c_str());
    TEST_ASSERT_TRUE_MESSAGE(stored == NativeFS::read("/aliases.bin"), file.c_str());
    TEST_ASSERT_EQUAL_MESSAGE(2, hub.settings.groupIdAliases.size(), file.c_str());
    TEST_ASSERT_FALSE_MESSAGE(NativeFS::exists("/aliases.bin.upload"), file.c_str());
  }

  // No aliases at all is valid
  TEST_ASSERT_EQUAL(200, hub.request(HTTP_POST, "/aliases.bin", "", joined({"0", ""})).code);
  TEST_ASSERT_EQUAL(0, hub.settings.groupIdAliases.size());
}

void test_firmware_upload_saves_bulb_state_first() {
  Hub hub;
  GroupState on;
  on.setState(ON);
  for (uint8_t group = 1; group <= 4; ++group) {
    hub.stateStore->set(BulbId(1, group, REMOTE_TYPE_RGB_CCT), on);
  }

  bool unsavedDuringUpdate = false;
  RichHttpConfig::OtaHandlerFn = [&](FakeRequestContext&) { unsavedDuringUpdate |= hub.stateStore->flush(); };
  hub.request(HTTP_POST, "/firmware", "", "image");
  RichHttpConfig::OtaHandlerFn = [](FakeRequestContext&) {};

  TEST_ASSERT_FALSE(unsavedDuringUpdate);
}

// Whatever is left of the file, only aliases that were in it are loaded, and loading ends
void test_cut_alias_file_gives_no_garbage() {
  const std::string file = joined({"2", "1", "first", "rgb", "71", "4", "2", "second", "rgbw", "52", "3", ""});

  for (size_t length = 0; length <= file.length(); ++length) {
    for (auto& alias : loadAliases(file.substr(0, length))) {
      const BulbId expected = alias.first == "first" ? BulbId(71, 4, REMOTE_TYPE_RGB) : BulbId(52, 3, REMOTE_TYPE_RGBW);
      TEST_ASSERT_TRUE(alias.first == "first" || alias.first == "second");
      TEST_ASSERT_TRUE(alias.second.bulbId == expected);
    }
  }
  TEST_ASSERT_EQUAL(2, loadAliases(file).size());
}

void test_corrupt_alias_file_stops_at_first_bad_record() {
  // The second record has no device ID terminator where one must be
  auto aliases = loadAliases(joined({"3", "1", "a", "rgb", "7", "0", "2", "b", "rgbw", "5x", "3", "3", "c", "rgb", "8", "0", ""}));

  TEST_ASSERT_EQUAL(1, aliases.size());
  TEST_ASSERT_EQUAL(1, aliases.count("a"));
}

// M8

void test_create_alias() {
  Hub hub;
  FakeResponse response = hub.request(HTTP_POST, "/aliases", aliasBody(quoted(LONGEST_NAME)));

  TEST_ASSERT_EQUAL(200, response.code);
  TEST_ASSERT_EQUAL(1, hub.settings.groupIdAliases.size());

  Settings rebooted;
  TEST_ASSERT_TRUE(Settings::loadAliases(rebooted));
  TEST_ASSERT_EQUAL(1, rebooted.groupIdAliases.count(LONGEST_NAME.c_str()));
}

void test_create_alias_rejects_bad_requests() {
  Hub hub;
  hub.request(HTTP_POST, "/aliases", aliasBody("\"used\""));

  const std::string bad[] = {
    R"({"device_id":1,"group_id":2,"device_type":"rgb_cct"})",
    aliasBody("5"),
    aliasBody("null"),
    aliasBody("\"\""),
    aliasBody(quoted(LONGEST_NAME + "6")),
    aliasBody("\"used\""),
    aliasBody("\"new\"", "bogus"),
  };
  for (const std::string& body : bad) {
    TEST_ASSERT_EQUAL_MESSAGE(400, hub.request(HTTP_POST, "/aliases", body).code, body.c_str());
    TEST_ASSERT_EQUAL_MESSAGE(1, hub.settings.groupIdAliases.size(), body.c_str());
  }
}

void test_failed_save_is_reported() {
  Hub hub;
  hub.request(HTTP_POST, "/aliases", aliasBody("\"old\""));
  const std::string path = "/aliases/" + std::to_string(hub.settings.groupIdAliases["old"].id);
  NativeFS::faults.failOpenForWrite = "*";

  TEST_ASSERT_EQUAL(500, hub.request(HTTP_PUT, "/settings", R"({"hostname":"new"})").code);
  TEST_ASSERT_EQUAL(500, hub.request(HTTP_POST, "/aliases", aliasBody("\"new\"")).code);
  TEST_ASSERT_EQUAL(500, hub.request(HTTP_PUT, path.c_str(), R"({"alias":"other"})").code);
  TEST_ASSERT_EQUAL(500, hub.request(HTTP_DELETE, path.c_str()).code);

  NativeFS::faults = NativeFS::Faults();
  TEST_ASSERT_EQUAL(200, hub.request(HTTP_PUT, "/settings", R"({"hostname":"new"})").code);
}

void test_update_alias() {
  Hub hub;
  hub.request(HTTP_POST, "/aliases", aliasBody("\"old\""));
  const std::string path = "/aliases/" + std::to_string(hub.settings.groupIdAliases["old"].id);

  // Its own name, no name, and a new name as long as allowed
  TEST_ASSERT_EQUAL(200, hub.request(HTTP_PUT, path.c_str(), R"({"alias":"old"})").code);
  TEST_ASSERT_EQUAL(200, hub.request(HTTP_PUT, path.c_str(), R"({"device_id":9})").code);
  TEST_ASSERT_EQUAL(200, hub.request(HTTP_PUT, path.c_str(), "{\"alias\":" + quoted(LONGEST_NAME) + "}").code);

  TEST_ASSERT_EQUAL(1, hub.settings.groupIdAliases.size());
  TEST_ASSERT_EQUAL(1, hub.settings.groupIdAliases.count(LONGEST_NAME.c_str()));
  const GroupAlias& alias = hub.settings.groupIdAliases[LONGEST_NAME.c_str()];
  TEST_ASSERT_EQUAL_STRING(LONGEST_NAME.c_str(), alias.alias);
  TEST_ASSERT_TRUE(BulbId(alias.bulbId) == BulbId(9, 2, REMOTE_TYPE_RGB_CCT));
}

void test_update_alias_rejects_bad_requests() {
  Hub hub;
  hub.request(HTTP_POST, "/aliases", aliasBody("\"one\""));
  hub.request(HTTP_POST, "/aliases", aliasBody("\"two\""));
  const std::string path = "/aliases/" + std::to_string(hub.settings.groupIdAliases["one"].id);

  const std::string bad[] = {
    R"({"alias":5})",
    R"({"alias":null})",
    R"({"alias":""})",
    "{\"alias\":" + quoted(LONGEST_NAME + "6") + "}",
    R"({"alias":"two"})",
    R"({"device_type":"bogus"})",
    R"({"device_type":3})",
  };
  for (const std::string& body : bad) {
    TEST_ASSERT_EQUAL_MESSAGE(400, hub.request(HTTP_PUT, path.c_str(), body).code, body.c_str());
    TEST_ASSERT_EQUAL_MESSAGE(2, hub.settings.groupIdAliases.size(), body.c_str());
    TEST_ASSERT_TRUE_MESSAGE(
      hub.settings.groupIdAliases["one"].bulbId == BulbId(1, 2, REMOTE_TYPE_RGB_CCT), body.c_str()
    );
  }
}

// D2

void test_page_is_revalidated_and_bundles_are_cached() {
  Hub hub;

  FakeResponse page = hub.request(HTTP_GET, "/");
  TEST_ASSERT_EQUAL(200, page.code);
  TEST_ASSERT_EQUAL_STRING("no-cache", page.headers["Cache-Control"].c_str());

  for (const char* bundle : {bundle_css_filename, bundle_js_filename}) {
    FakeResponse response = hub.request(HTTP_GET, bundle);
    TEST_ASSERT_EQUAL(200, response.code);
    TEST_ASSERT_EQUAL_STRING("public, max-age=31536000", response.headers["Cache-Control"].c_str());
  }
}

// GET /aliases.bin

void test_get_aliases_file() {
  Hub hub;
  FakeResponse missing = hub.request(HTTP_GET, "/aliases.bin");
  TEST_ASSERT_EQUAL(404, missing.code);
  TEST_ASSERT_TRUE(missing.body.find("error") != std::string::npos);

  NativeFS::write("/aliases.bin", "content");
  FakeResponse found = hub.request(HTTP_GET, "/aliases.bin");
  TEST_ASSERT_EQUAL(200, found.code);
  TEST_ASSERT_EQUAL_STRING("content", found.body.c_str());
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_listen_returns_packet);
  RUN_TEST(test_batch_update_sends_to_every_gateway);
  RUN_TEST(test_batch_update_rejects_bad_type_and_sends_nothing);
  RUN_TEST(test_color_string_length_is_limited);
  RUN_TEST(test_too_long_color_sends_nothing);
  RUN_TEST(test_switchboard_read_passes_capacity_and_reports_failure);
  RUN_TEST(test_listen_ignores_failed_read);
  RUN_TEST(test_lt8900_read);
  RUN_TEST(test_lt8900_read_respects_capacity);
  RUN_TEST(test_lt8900_failed_read_has_no_length);
  RUN_TEST(test_longest_alias_round_trip);
  RUN_TEST(test_too_long_alias_in_file_is_cut);
  RUN_TEST(test_alias_file_without_last_terminator);
  RUN_TEST(test_upload_rejects_damaged_alias_file);
  RUN_TEST(test_firmware_upload_saves_bulb_state_first);
  RUN_TEST(test_cut_alias_file_gives_no_garbage);
  RUN_TEST(test_corrupt_alias_file_stops_at_first_bad_record);
  RUN_TEST(test_create_alias);
  RUN_TEST(test_create_alias_rejects_bad_requests);
  RUN_TEST(test_failed_save_is_reported);
  RUN_TEST(test_update_alias);
  RUN_TEST(test_update_alias_rejects_bad_requests);
  RUN_TEST(test_page_is_revalidated_and_bundles_are_cached);
  RUN_TEST(test_get_aliases_file);
  RUN_TEST(test_listen_rejects_unknown_type);
  return UNITY_END();
}
