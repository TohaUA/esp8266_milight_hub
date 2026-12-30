#include <Arduino.h>
#include <BackupManager.h>
#include <NativeFS.h>
#include <ProjectFS.h>
#include <Settings.h>
#include <StreamString.h>
#include <unity.h>

#include <set>
#include <string>
#include <vector>

void setUp() {
  NativeFS::reset();
  Serial.nativeClear();
}

void tearDown() {}

static String patchWith(const char* json) {
  Settings s;
  JsonDocument doc;
  deserializeJson(doc, json);
  return s.patch(doc.as<JsonObject>());
}

// From test_embedded
void test_validation() {
  TEST_ASSERT_EQUAL_STRING("", patchWith("{\"packet_repeats\":50,\"hostname\":\"my-hub\"}").c_str());

  String err = patchWith("{\"radio_interface_type\":\"INVALID\"}");
  TEST_ASSERT_TRUE_MESSAGE(err.indexOf("radio_interface_type") >= 0, "Error should name the field");
}

void test_save_and_load() {
  Settings s;
  s.hostname = "native-hub";
  s.deviceIds = {0x1234, 5};
  s.addAlias("kitchen", BulbId(0x1234, 1, REMOTE_TYPE_RGB_CCT));
  s.save();
  TEST_ASSERT_FALSE(NativeFS::exists("/config.json.tmp"));

  Settings loaded;
  TEST_ASSERT_TRUE(Settings::load(loaded));
  TEST_ASSERT_EQUAL_STRING("native-hub", loaded.hostname.c_str());
  TEST_ASSERT_EQUAL(2, loaded.deviceIds.size());
  TEST_ASSERT_EQUAL_HEX16(0x1234, loaded.deviceIds[0]);
  TEST_ASSERT_EQUAL(1, loaded.groupIdAliases.count("kitchen"));
}

// DELETE and POST /aliases.bin reload the live settings
void test_load_keeps_pending_removals() {
  Settings s;
  s.addAlias("kitchen", BulbId(0x1234, 1, REMOTE_TYPE_RGB_CCT));
  s.addAlias("hall", BulbId(0x1234, 2, REMOTE_TYPE_RGB_CCT));
  s.deleteAlias(s.groupIdAliases.at("hall").id);
  s.save();
  TEST_ASSERT_EQUAL(1, s.deletedGroupIdAliases.size());

  TEST_ASSERT_TRUE(Settings::load(s));
  TEST_ASSERT_EQUAL(1, s.deletedGroupIdAliases.size());
  TEST_ASSERT_EQUAL(1, s.groupIdAliases.size());
}

void test_save_keeps_file_when_open_fails() {
  Settings s;
  s.hostname = "first";
  s.save();

  NativeFS::faults.failOpenForWrite = "/config.json.tmp";
  s.hostname = "second";
  TEST_ASSERT_FALSE(s.save());

  TEST_ASSERT_TRUE(Serial.nativeOutput().indexOf("Opening /config.json.tmp failed") >= 0);
  Settings loaded;
  Settings::load(loaded);
  TEST_ASSERT_EQUAL_STRING("first", loaded.hostname.c_str());
}

// From test_embedded
void test_rejected_backup_changes_nothing() {
  Settings s;
  s.hostname = "keep-me";
  s.adminUsername = "admin";
  s.save();

  // packet_repeats=0 fails validation, so the backup must be rejected as a whole
  StreamString backup;
  backup.print(F("{\"settings\":{\"hostname\":\"from-backup\",\"packet_repeats\":0}}"));

  BackupManager::RestoreStatus status = BackupManager::restoreBackup(s, backup);

  TEST_ASSERT_TRUE_MESSAGE(status == BackupManager::RestoreStatus::INVALID_SETTINGS, "Backup should be rejected");
  TEST_ASSERT_EQUAL_STRING_MESSAGE("keep-me", s.hostname.c_str(), "Live settings must survive a rejected backup");
  TEST_ASSERT_EQUAL_STRING_MESSAGE("admin", s.adminUsername.c_str(), "Admin user must survive a rejected backup");
}

// A configured hub: login, passwords, WiFi and two aliases, saved to flash
static void configure(Settings& s) {
  s.hostname = "live-hub";
  s.adminUsername = "admin";
  s.adminPassword = "admin-fixture";
  s.mqttPassword = "mqtt-fixture";
  s.wifiSsid = "net";
  s.wifiPassword = "wifi-fixture";
  s.wifiPasswordSecondary = "wifi2-fixture";
  s.packetRepeats = 77;
  s.groupIdAliasNextId = 1;
  s.addAlias("kitchen", BulbId(0x1234, 1, REMOTE_TYPE_RGB_CCT));
  s.addAlias("hall", BulbId(0x1234, 2, REMOTE_TYPE_RGB_CCT));
  TEST_ASSERT_TRUE(s.save());
}

static String toJson(const Settings& s) {
  StreamString out;
  s.serialize(out);
  return out;
}

static String replaceWith(Settings& s, const String& json) {
  StreamString body;
  body.print(json);
  return s.replaceFrom(body);
}

static void assertSameFile(const std::string& expected, const char* path, const char* message) {
  TEST_ASSERT_TRUE_MESSAGE(expected == NativeFS::read(path), message);
}

static void assertNoTempFiles(const char* message) {
  TEST_ASSERT_FALSE_MESSAGE(NativeFS::exists("/config.json.tmp"), message);
  TEST_ASSERT_FALSE_MESSAGE(NativeFS::exists("/aliases.bin.tmp"), message);
}

// One bad value for every field that is validated, except the login
static const char* const BAD_FIELDS[][2] = {
  {"mqtt_server", "1"},
  {"mqtt_username", "null"},
  {"mqtt_password", "null"},
  {"mqtt_topic_pattern", "null"},
  {"mqtt_update_topic_pattern", "1"},
  {"mqtt_state_topic_pattern", "1"},
  {"mqtt_client_status_topic", "1"},
  {"home_assistant_discovery_prefix", "1"},
  {"wifi_ssid", "\"123456789012345678901234567890123\""},
  {"wifi_password", "5"},
  {"wifi_ssid_secondary", "false"},
  {"wifi_password_secondary", "[]"},
  {"wifi_static_ip", "\"1234567890123456\""},
  {"wifi_static_ip_gateway", "1"},
  {"wifi_static_ip_netmask", "1"},
  {"wifi_dns", "1"},
  {"hostname", "\"\""},
  {"radio_interface_type", "\"x\""},
  {"wifi_mode", "\"x\""},
  {"rf24_power_level", "\"x\""},
  {"rf24_listen_channel", "\"x\""},
  {"led_mode_wifi_config", "\"Unknown\""},
  {"led_mode_wifi_failed", "\"Unknown\""},
  {"led_mode_operating", "\"Unknown\""},
  {"led_mode_packet", "\"a value that is much longer than the buffer the error message is built in, so it is cut\""},
  {"ce_pin", "40"},
  {"csn_pin", "40"},
  {"reset_pin", "-1"},
  {"led_pin", "99"},
  {"packet_repeats", "0"},
  {"http_repeat_factor", "0"},
  {"listen_repeats", "256"},
  {"discovery_port", "65536"},
  {"mqtt_state_rate_limit", "60001"},
  {"mqtt_debounce_delay", "60001"},
  {"packet_repeat_throttle_threshold", "10001"},
  {"packet_repeat_throttle_sensitivity", "\"high\""},
  {"packet_repeat_minimum", "0"},
  {"led_mode_packet_count", "101"},
  {"packet_repeats_per_loop", "0"},
  {"default_transition_period", "0"},
  {"auto_restart_period", "71583"},
  {"state_flush_interval", "5"},
  {"rf24_channels", "[\"x\"]"},
  {"device_ids", "7"},
  {"gateway_configs", "[[1,2,3]]"},
  {"group_state_fields", "[\"x\"]"},
  {"group_id_aliases", "{\"a\":[\"x\",1,1]}"},
};

static const char* const NOT_SETTINGS[] = {
  "", "null", "[]", "[{\"hostname\":\"x\"}]", "5", "\"text\"", "{\"hostname\":\"x\",\"packet_rep", "not json"
};

// --- Boot: load() ---

void test_load_skips_only_the_invalid_field() {
  for (auto& bad : BAD_FIELDS) {
    NativeFS::reset();
    const std::string file = std::string("{\"admin_username\":\"admin\",\"") + bad[0] + "\":" + bad[1] +
                             ",\"admin_password\":\"admin-fixture\",\"mqtt_retain\":false}";
    NativeFS::write("/config.json", file);

    Settings s;
    TEST_ASSERT_TRUE_MESSAGE(Settings::load(s), bad[0]);
    TEST_ASSERT_TRUE_MESSAGE(s.isAuthenticationEnabled(), bad[0]);

    // Everything else is applied, and the bad field itself is at its default
    Settings expected;
    expected.adminUsername = "admin";
    expected.adminPassword = "admin-fixture";
    expected.mqttRetain = false;
    TEST_ASSERT_EQUAL_STRING_MESSAGE(toJson(expected).c_str(), toJson(s).c_str(), bad[0]);

    assertSameFile(file, "/config.json", bad[0]);
  }
}

void test_load_skips_several_invalid_fields() {
  NativeFS::write(
    "/config.json",
    "{\"packet_repeats\":0,\"hostname\":\"\",\"wifi_mode\":\"x\",\"admin_username\":\"admin\","
    "\"admin_password\":\"admin-fixture\",\"ce_pin\":16}"
  );

  Settings s;
  TEST_ASSERT_TRUE(Settings::load(s));
  TEST_ASSERT_TRUE(s.isAuthenticationEnabled());
  TEST_ASSERT_EQUAL(50, s.packetRepeats);
  TEST_ASSERT_EQUAL(16, s.cePin);
}

void test_load_keeps_secondary_wifi_without_primary() {
  NativeFS::write("/config.json", "{\"wifi_ssid\":5,\"wifi_ssid_secondary\":\"backup-net\"}");

  Settings s;
  Settings::load(s);
  TEST_ASSERT_EQUAL_STRING("", s.wifiSsid.c_str());
  TEST_ASSERT_EQUAL_STRING("backup-net", s.wifiSsidSecondary.c_str());
}

void test_load_keeps_login_that_is_too_long() {
  const std::string name(40, 'u');
  const std::string password(70, 'p');
  NativeFS::write("/config.json", "{\"admin_username\":\"" + name + "\",\"admin_password\":\"" + password + "\"}");

  Settings s;
  Settings::load(s);
  TEST_ASSERT_EQUAL_STRING(name.c_str(), s.adminUsername.c_str());
  TEST_ASSERT_EQUAL_STRING(password.c_str(), s.adminPassword.c_str());
}

void test_load_keeps_aliases_and_settings_when_file_is_unreadable() {
  for (const char* content : NOT_SETTINGS) {
    NativeFS::reset();
    Settings s;
    configure(s);
    const std::string aliases = NativeFS::read("/aliases.bin");
    NativeFS::write("/config.json", content);

    // As at boot
    Settings booted;
    TEST_ASSERT_FALSE_MESSAGE(Settings::load(booted), content);
    TEST_ASSERT_EQUAL_MESSAGE(2, booted.groupIdAliases.size(), content);

    // As in DELETE and POST /aliases.bin
    TEST_ASSERT_FALSE_MESSAGE(Settings::load(s), content);
    TEST_ASSERT_EQUAL_STRING_MESSAGE("live-hub", s.hostname.c_str(), content);
    TEST_ASSERT_TRUE_MESSAGE(s.isAuthenticationEnabled(), content);
    TEST_ASSERT_EQUAL_MESSAGE(2, s.groupIdAliases.size(), content);

    assertSameFile(content, "/config.json", content);
    assertSameFile(aliases, "/aliases.bin", content);
  }
}

// --- loadAtBoot() ---

void test_boot_uses_the_copy_when_the_file_is_damaged() {
  std::vector<const char*> damaged(std::begin(NOT_SETTINGS), std::end(NOT_SETTINGS));
  damaged.push_back(nullptr); // no file at all

  for (const char* content : damaged) {
    const char* message = content == nullptr ? "missing" : content;
    NativeFS::reset();
    Settings s;
    configure(s);
    const std::string config = NativeFS::read("/config.json");
    if (content == nullptr) {
      ProjectFS.remove("/config.json");
    }
    else {
      NativeFS::write("/config.json", content);
    }

    Settings booted;
    TEST_ASSERT_TRUE_MESSAGE(Settings::loadAtBoot(booted), message);
    TEST_ASSERT_TRUE_MESSAGE(booted.isAuthenticationEnabled(), message);
    TEST_ASSERT_EQUAL_STRING_MESSAGE("live-hub", booted.hostname.c_str(), message);
    TEST_ASSERT_EQUAL_MESSAGE(2, booted.groupIdAliases.size(), message);
    assertSameFile(config, "/config.json", message);
    assertNoTempFiles(message);
  }
}

void test_copy_follows_every_save() {
  Settings s;
  configure(s);
  s.adminPassword = "changed-fixture";
  TEST_ASSERT_TRUE(s.save());
  assertSameFile(NativeFS::read("/config.json"), "/config.json.bak", "The copy must not hold an old login");
}

void test_boot_without_a_copy() {
  // First boot after an update from firmware that kept none
  Settings s;
  configure(s);
  ProjectFS.remove("/config.json.bak");
  Settings updated;
  TEST_ASSERT_TRUE(Settings::loadAtBoot(updated));
  assertSameFile(NativeFS::read("/config.json"), "/config.json.bak", "Copied at boot");

  // Nothing to fall back to: the damaged file is left for the user to repair
  NativeFS::write("/config.json", "{\"hostname");
  NativeFS::write("/config.json.bak", "{\"hostname");
  Settings damaged;
  TEST_ASSERT_FALSE(Settings::loadAtBoot(damaged));
  assertSameFile("{\"hostname", "/config.json", "Must not be overwritten");

  // A new device
  NativeFS::reset();
  Settings fresh;
  TEST_ASSERT_TRUE(Settings::loadAtBoot(fresh));
  TEST_ASSERT_TRUE(NativeFS::exists("/config.json"));
}

void test_load_never_prints_passwords() {
  Settings s;
  NativeFS::write("/config.json", "{\"admin_password\":\"admin-fixture\",\"wifi_password\":\"wifi-fix");
  Settings::load(s);
  TEST_ASSERT_TRUE(Serial.nativeOutput().indexOf("Error parsing saved settings file: IncompleteInput") >= 0);
  TEST_ASSERT_TRUE(Serial.nativeOutput().indexOf("admin-fixture") < 0);
  TEST_ASSERT_TRUE(Serial.nativeOutput().indexOf("wifi-fix") < 0);

  // Skipping an invalid password must not print it either
  Serial.nativeClear();
  NativeFS::write(
    "/config.json", "{\"mqtt_password\":[\"mqtt-fixture\"],\"wifi_password\":\"" + std::string(65, 'w') + "\"}"
  );
  Settings::load(s);
  TEST_ASSERT_TRUE(Serial.nativeOutput().indexOf("Ignoring invalid saved setting: mqtt_password") >= 0);
  TEST_ASSERT_TRUE(Serial.nativeOutput().indexOf("Ignoring invalid saved setting: wifi_password") >= 0);
  TEST_ASSERT_TRUE(Serial.nativeOutput().indexOf("mqtt-fixture") < 0);
  TEST_ASSERT_TRUE(Serial.nativeOutput().indexOf("wwww") < 0);
}

void test_legacy_aliases_get_unique_ids() {
  NativeFS::write("/config.json", "{\"group_id_aliases\":{\"a\":[\"rgb_cct\",1,1],\"b\":[\"rgb_cct\",1,2]}}");

  Settings s;
  TEST_ASSERT_TRUE(Settings::load(s));
  TEST_ASSERT_TRUE(NativeFS::exists("/aliases.bin"));

  s.addAlias("c", BulbId(1, 3, REMOTE_TYPE_RGB_CCT));
  s.addAlias("d", BulbId(1, 4, REMOTE_TYPE_RGB_CCT));
  std::set<size_t> ids;
  for (auto& alias : s.groupIdAliases) {
    ids.insert(alias.second.id);
  }
  TEST_ASSERT_EQUAL(4, ids.size());
  TEST_ASSERT_EQUAL(0, ids.count(0));
}

void test_porting_legacy_aliases_does_not_overwrite_a_skipped_field() {
  const std::string file = "{\"packet_repeats\":0,\"group_id_aliases\":{\"a\":[\"rgb_cct\",1,1]}}";
  NativeFS::write("/config.json", file);

  Settings s;
  TEST_ASSERT_TRUE(Settings::load(s));
  TEST_ASSERT_EQUAL(1, s.groupIdAliases.size());
  assertSameFile(file, "/config.json", "The skipped field must stay in the file");
}

// --- POST /settings: replaceFrom() ---

void test_replace_rejects_bad_document_and_changes_nothing() {
  Settings s;
  configure(s);
  const String live = toJson(s);
  const std::string config = NativeFS::read("/config.json");
  const std::string aliases = NativeFS::read("/aliases.bin");

  std::vector<String> documents;
  for (const char* document : NOT_SETTINGS) {
    documents.push_back(document);
  }
  documents.push_back("{\"hostname\":\"new\",\"admin_username\":null}");
  documents.push_back("{\"hostname\":\"new\",\"admin_password\":5}");
  // The live wifi_ssid does not count, because the upload would reset it
  documents.push_back("{\"hostname\":\"new\",\"wifi_ssid_secondary\":\"backup-net\"}");
  for (auto& bad : BAD_FIELDS) {
    documents.push_back(String("{\"mqtt_retain\":false,\"") + bad[0] + "\":" + bad[1] + "}");
  }

  for (auto& document : documents) {
    TEST_ASSERT_TRUE_MESSAGE(replaceWith(s, document).length() > 0, document.c_str());
    TEST_ASSERT_EQUAL_STRING_MESSAGE(live.c_str(), toJson(s).c_str(), document.c_str());
    TEST_ASSERT_EQUAL_MESSAGE(2, s.groupIdAliases.size(), document.c_str());
    assertSameFile(config, "/config.json", document.c_str());
    assertSameFile(aliases, "/aliases.bin", document.c_str());
    assertNoTempFiles(document.c_str());
  }
}

void test_replace_resets_missing_fields_but_not_passwords_or_aliases() {
  Settings s;
  configure(s);

  String error = replaceWith(s, "{\"hostname\":\"new\",\"admin_username\":\"boss\",\"admin_password\":\"***\"}");
  TEST_ASSERT_EQUAL_STRING("", error.c_str());

  Settings reloaded;
  Settings::load(reloaded);
  for (Settings* result : {&s, &reloaded}) {
    TEST_ASSERT_EQUAL_STRING("new", result->hostname.c_str());
    TEST_ASSERT_EQUAL_STRING("boss", result->adminUsername.c_str());
    TEST_ASSERT_EQUAL(50, result->packetRepeats);
    TEST_ASSERT_EQUAL_STRING("", result->wifiSsid.c_str());
    TEST_ASSERT_EQUAL_STRING("admin-fixture", result->adminPassword.c_str());
    TEST_ASSERT_EQUAL_STRING("mqtt-fixture", result->mqttPassword.c_str());
    TEST_ASSERT_EQUAL_STRING("wifi-fixture", result->wifiPassword.c_str());
    TEST_ASSERT_EQUAL_STRING("wifi2-fixture", result->wifiPasswordSecondary.c_str());
    TEST_ASSERT_EQUAL(2, result->groupIdAliases.size());
    TEST_ASSERT_EQUAL_STRING("hall", result->findAliasById(2)->first.c_str());
    TEST_ASSERT_EQUAL(3, result->groupIdAliasNextId);
  }
}

// Documented behaviour: the upload replaces everything, and a hub without a username has no login
void test_replace_without_username_disables_login() {
  Settings s;
  configure(s);
  TEST_ASSERT_EQUAL_STRING("", replaceWith(s, "{\"hostname\":\"new\"}").c_str());
  TEST_ASSERT_FALSE(s.isAuthenticationEnabled());
}

// HA discovery walks both maps across loop() iterations, so replacing the settings must not free
// their nodes. AddressSanitizer stops the test if it does.
void test_replace_keeps_alias_iterators_valid() {
  Settings s;
  configure(s);
  TEST_ASSERT_TRUE(s.deleteAlias(1));
  auto alias = s.groupIdAliases.cbegin();
  auto deleted = s.deletedGroupIdAliases.cbegin();

  TEST_ASSERT_EQUAL_STRING("", replaceWith(s, "{\"hostname\":\"new\"}").c_str());

  TEST_ASSERT_EQUAL(1, s.deletedGroupIdAliases.size());
  TEST_ASSERT_EQUAL_STRING("hall", alias->first.c_str());
  TEST_ASSERT_EQUAL(1, deleted->second.groupId);
}

void test_replace_changes_nothing_when_it_cannot_be_saved() {
  Settings s;
  configure(s);
  const String live = toJson(s);
  const std::string config = NativeFS::read("/config.json");
  const std::string aliases = NativeFS::read("/aliases.bin");

  std::vector<NativeFS::Faults> cases(5);
  cases[0].writeBudget = 0;
  cases[1].writeBudget = 100;
  cases[2].writeBudget = config.size() - 100;
  cases[3].failOpenForWrite = "/config.json.tmp";
  cases[4].failRename = "/config.json";

  for (size_t i = 0; i < cases.size(); i++) {
    const std::string message = "case " + std::to_string(i);
    NativeFS::faults = cases[i];
    const String error = replaceWith(s, "{\"hostname\":\"new\"}");
    NativeFS::faults = NativeFS::Faults();

    TEST_ASSERT_EQUAL_STRING_MESSAGE("failed to save settings", error.c_str(), message.c_str());
    TEST_ASSERT_EQUAL_STRING_MESSAGE(live.c_str(), toJson(s).c_str(), message.c_str());
    TEST_ASSERT_EQUAL_MESSAGE(2, s.groupIdAliases.size(), message.c_str());
    assertSameFile(config, "/config.json", message.c_str());
    assertSameFile(aliases, "/aliases.bin", message.c_str());
    assertNoTempFiles(message.c_str());
  }
}

// --- save() ---

void test_power_cut_while_saving_leaves_old_or_new_settings() {
  bool sawOld = false;
  bool sawNew = false;

  for (long changes = 0; changes < 16; changes++) {
    const std::string message = "power cut after " + std::to_string(changes);
    NativeFS::reset();
    Settings s;
    configure(s);

    NativeFS::faults.powerCutAfter = changes;
    s.hostname = "new-hub";
    s.save();
    NativeFS::faults = NativeFS::Faults();

    Settings booted;
    TEST_ASSERT_TRUE_MESSAGE(Settings::loadAtBoot(booted), message.c_str());
    TEST_ASSERT_TRUE_MESSAGE(booted.isAuthenticationEnabled(), message.c_str());
    TEST_ASSERT_EQUAL_MESSAGE(2, booted.groupIdAliases.size(), message.c_str());

    const bool isOld = strcmp(booted.hostname.c_str(), "live-hub") == 0;
    const bool isNew = strcmp(booted.hostname.c_str(), "new-hub") == 0;
    TEST_ASSERT_TRUE_MESSAGE(isOld || isNew, message.c_str());
    sawOld |= isOld;
    sawNew |= isNew;
  }
  TEST_ASSERT_TRUE(sawOld && sawNew);
}

// ArduinoJson reports a string over 65535 bytes the way it reports running out of memory
void test_save_fails_when_the_document_is_incomplete() {
  Settings s;
  configure(s);
  const std::string config = NativeFS::read("/config.json");

  s.mqttTopicPattern = std::string(70000, 'x').c_str();
  TEST_ASSERT_FALSE(s.save());
  assertSameFile(config, "/config.json", "Incomplete settings must not replace the file");
  assertNoTempFiles("after the failed save");
}

// --- POST /backup: restoreBackup() ---

void test_restore_replaces_settings_and_aliases() {
  Settings s;
  configure(s);
  StreamString backup;
  backup.print(
    F("{\"settings\":{\"hostname\":\"new\",\"admin_password\":\"***\"},\"aliases\":{\"den\":[\"rgbw\",9,3]}}")
  );

  TEST_ASSERT_TRUE(BackupManager::restoreBackup(s, backup) == BackupManager::RestoreStatus::OK);

  Settings reloaded;
  Settings::load(reloaded);
  for (Settings* result : {&s, &reloaded}) {
    TEST_ASSERT_EQUAL_STRING("new", result->hostname.c_str());
    TEST_ASSERT_EQUAL_STRING("admin-fixture", result->adminPassword.c_str());
    TEST_ASSERT_EQUAL(1, result->groupIdAliases.size());
    TEST_ASSERT_EQUAL(1, result->groupIdAliases.count("den"));
    TEST_ASSERT_EQUAL(2, result->groupIdAliasNextId);
  }
}

void test_restore_marks_old_aliases_for_removal() {
  Settings s;
  s.addAlias("kitchen", BulbId(1, 1, REMOTE_TYPE_RGB_CCT));
  s.addAlias("hall", BulbId(1, 2, REMOTE_TYPE_RGB_CCT));
  s.deleteAlias(s.groupIdAliases.at("hall").id);
  StreamString backup;
  backup.print(F("{\"settings\":{},\"aliases\":{\"den\":[\"rgbw\",9,3]}}"));

  TEST_ASSERT_TRUE(BackupManager::restoreBackup(s, backup) == BackupManager::RestoreStatus::OK);

  TEST_ASSERT_EQUAL(1, s.deletedGroupIdAliases.count(BulbId(1, 1, REMOTE_TYPE_RGB_CCT).getCompactId()));
  TEST_ASSERT_EQUAL(1, s.deletedGroupIdAliases.count(BulbId(1, 2, REMOTE_TYPE_RGB_CCT).getCompactId()));
}

void test_restore_that_cannot_be_saved_changes_nothing() {
  Settings s;
  configure(s);
  const String live = toJson(s);
  const std::string config = NativeFS::read("/config.json");
  const std::string aliases = NativeFS::read("/aliases.bin");

  for (const char* target : {"/config.json", "/aliases.bin"}) {
    StreamString backup;
    backup.print(F("{\"settings\":{\"hostname\":\"new\"},\"aliases\":{\"den\":[\"rgbw\",9,3]}}"));
    NativeFS::faults.failRename = target;
    BackupManager::RestoreStatus status = BackupManager::restoreBackup(s, backup);
    NativeFS::faults = NativeFS::Faults();

    TEST_ASSERT_TRUE_MESSAGE(status == BackupManager::RestoreStatus::SAVE_FAILED, target);
    TEST_ASSERT_EQUAL_STRING_MESSAGE(live.c_str(), toJson(s).c_str(), target);
    TEST_ASSERT_EQUAL_MESSAGE(1, s.groupIdAliases.count("kitchen"), target);
    assertSameFile(config, "/config.json", target);
    assertSameFile(aliases, "/aliases.bin", target);
    assertNoTempFiles(target);
  }
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_validation);
  RUN_TEST(test_save_and_load);
  RUN_TEST(test_load_keeps_pending_removals);
  RUN_TEST(test_save_keeps_file_when_open_fails);
  RUN_TEST(test_rejected_backup_changes_nothing);
  RUN_TEST(test_load_skips_only_the_invalid_field);
  RUN_TEST(test_load_skips_several_invalid_fields);
  RUN_TEST(test_load_keeps_secondary_wifi_without_primary);
  RUN_TEST(test_load_keeps_login_that_is_too_long);
  RUN_TEST(test_load_keeps_aliases_and_settings_when_file_is_unreadable);
  RUN_TEST(test_boot_uses_the_copy_when_the_file_is_damaged);
  RUN_TEST(test_copy_follows_every_save);
  RUN_TEST(test_boot_without_a_copy);
  RUN_TEST(test_load_never_prints_passwords);
  RUN_TEST(test_legacy_aliases_get_unique_ids);
  RUN_TEST(test_porting_legacy_aliases_does_not_overwrite_a_skipped_field);
  RUN_TEST(test_replace_rejects_bad_document_and_changes_nothing);
  RUN_TEST(test_replace_resets_missing_fields_but_not_passwords_or_aliases);
  RUN_TEST(test_replace_without_username_disables_login);
  RUN_TEST(test_replace_keeps_alias_iterators_valid);
  RUN_TEST(test_replace_changes_nothing_when_it_cannot_be_saved);
  RUN_TEST(test_power_cut_while_saving_leaves_old_or_new_settings);
  RUN_TEST(test_save_fails_when_the_document_is_incomplete);
  RUN_TEST(test_restore_replaces_settings_and_aliases);
  RUN_TEST(test_restore_marks_old_aliases_for_removal);
  RUN_TEST(test_restore_that_cannot_be_saved_changes_nothing);
  return UNITY_END();
}
