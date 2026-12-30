#include <Arduino.h>
#include <ArduinoJson.h>
#include <GroupStateField.h>
#include <RF24PowerLevel.h>
#include <RF24Channel.h>
#include <Size.h>
#include <LEDStatus.h>
#include <AuthProviders.h>
#include <GroupAlias.h>

#include <MiLightRemoteType.h>
#include <BulbId.h>

#include <vector>
#include <memory>
#include <map>

#ifndef _SETTINGS_H_INCLUDED
#  define _SETTINGS_H_INCLUDED

#  define XQUOTE(x) #x
#  define QUOTE(x)  XQUOTE(x)

#  ifndef FIRMWARE_NAME
#    define FIRMWARE_NAME unknown
#  endif

#  ifndef FIRMWARE_VARIANT
#    define FIRMWARE_VARIANT unknown
#  endif

#  ifndef MILIGHT_HUB_VERSION
#    define MILIGHT_HUB_VERSION unknown
#  endif

#  ifdef ESP8266
#    define CSN_DEFAULT_PIN 15
#  elif defined(ESP32)
#    define CSN_DEFAULT_PIN 5
#  endif

#  ifndef MILIGHT_MAX_STATE_ITEMS
#    define MILIGHT_MAX_STATE_ITEMS 100
#  endif

#  ifndef MILIGHT_MAX_STALE_MQTT_GROUPS
// 50 covers burst scenarios where many bulbs change between rate-limited flushes
#    define MILIGHT_MAX_STALE_MQTT_GROUPS 50
#  endif

#  define SETTINGS_FILE       "/config.json"
#  define SETTINGS_TERMINATOR '\0'
#  define ALIASES_FILE        "/aliases.bin"
#  define BACKUP_FILE         "/backup.json"

// save() writes these, then renames them over the real files
#  define SETTINGS_TEMP_FILE "/config.json.tmp"
#  define ALIASES_TEMP_FILE  "/aliases.bin.tmp"

// A second copy of the settings file, for loadAtBoot()
#  define SETTINGS_COPY_FILE "/config.json.bak"

// Uploads are received here and only replace the real file once they are complete
#  define SETTINGS_UPLOAD_FILE "/config.json.upload"
#  define ALIASES_UPLOAD_FILE  "/aliases.bin.upload"

#  define WEB_INDEX_FILENAME "/web/index.html"

#  define MILIGHT_GITHUB_USER   "TohaUA"
#  define MILIGHT_GITHUB_REPO   "esp8266_milight_hub"
#  define MILIGHT_REPO_WEB_PATH "/data/web/index.html"

#  define MINIMUM_RESTART_PERIOD 1
#  define DEFAULT_MQTT_PORT      1883
#  define MAX_IP_ADDR_LEN        15

enum RadioInterfaceType {
  nRF24 = 0,
  LT8900 = 1,
};

enum class WifiMode { B, G, N };

extern const std::vector<GroupStateField> DEFAULT_GROUP_STATE_FIELDS;

struct GatewayConfig {
  GatewayConfig(uint16_t deviceId, uint16_t port, uint8_t protocolVersion);

  const uint16_t deviceId;
  const uint16_t port;
  const uint8_t protocolVersion;
};

// all keys that appear in JSON
namespace SettingsKeys {
static const char ADMIN_USERNAME[] PROGMEM = "admin_username";
static const char ADMIN_PASSWORD[] PROGMEM = "admin_password";
static const char CE_PIN[] PROGMEM = "ce_pin";
static const char CSN_PIN[] PROGMEM = "csn_pin";
static const char RESET_PIN[] PROGMEM = "reset_pin";
static const char LED_PIN[] PROGMEM = "led_pin";
static const char PACKET_REPEATS[] PROGMEM = "packet_repeats";
static const char HTTP_REPEAT_FACTOR[] PROGMEM = "http_repeat_factor";
static const char AUTO_RESTART_PERIOD[] PROGMEM = "auto_restart_period";
static const char MQTT_SERVER[] PROGMEM = "mqtt_server";
static const char MQTT_USERNAME[] PROGMEM = "mqtt_username";
static const char MQTT_PASSWORD[] PROGMEM = "mqtt_password";
static const char MQTT_TOPIC_PATTERN[] PROGMEM = "mqtt_topic_pattern";
static const char MQTT_UPDATE_TOPIC_PATTERN[] PROGMEM = "mqtt_update_topic_pattern";
static const char MQTT_STATE_TOPIC_PATTERN[] PROGMEM = "mqtt_state_topic_pattern";
static const char MQTT_CLIENT_STATUS_TOPIC[] PROGMEM = "mqtt_client_status_topic";
static const char SIMPLE_MQTT_CLIENT_STATUS[] PROGMEM = "simple_mqtt_client_status";
static const char DISCOVERY_PORT[] PROGMEM = "discovery_port";
static const char LISTEN_REPEATS[] PROGMEM = "listen_repeats";
static const char STATE_FLUSH_INTERVAL[] PROGMEM = "state_flush_interval";
static const char MQTT_STATE_RATE_LIMIT[] PROGMEM = "mqtt_state_rate_limit";
static const char MQTT_DEBOUNCE_DELAY[] PROGMEM = "mqtt_debounce_delay";
static const char MQTT_RETAIN[] PROGMEM = "mqtt_retain";
static const char PACKET_REPEAT_THROTTLE_THRESHOLD[] PROGMEM = "packet_repeat_throttle_threshold";
static const char PACKET_REPEAT_THROTTLE_SENSITIVITY[] PROGMEM = "packet_repeat_throttle_sensitivity";
static const char PACKET_REPEAT_MINIMUM[] PROGMEM = "packet_repeat_minimum";
static const char ENABLE_AUTOMATIC_MODE_SWITCHING[] PROGMEM = "enable_automatic_mode_switching";
static const char LED_MODE_PACKET_COUNT[] PROGMEM = "led_mode_packet_count";
static const char HOSTNAME[] PROGMEM = "hostname";
static const char WIFI_STATIC_IP[] PROGMEM = "wifi_static_ip";
static const char WIFI_STATIC_IP_GATEWAY[] PROGMEM = "wifi_static_ip_gateway";
static const char WIFI_STATIC_IP_NETMASK[] PROGMEM = "wifi_static_ip_netmask";
static const char WIFI_SSID[] PROGMEM = "wifi_ssid";
static const char WIFI_PASSWORD[] PROGMEM = "wifi_password";
static const char WIFI_SSID_SECONDARY[] PROGMEM = "wifi_ssid_secondary";
static const char WIFI_PASSWORD_SECONDARY[] PROGMEM = "wifi_password_secondary";
static const char WIFI_DNS[] PROGMEM = "wifi_dns";
static const char WIFI_PORTAL_ON_FAIL[] PROGMEM = "wifi_portal_on_fail";
static const char PACKET_REPEATS_PER_LOOP[] PROGMEM = "packet_repeats_per_loop";
static const char HOME_ASSISTANT_DISCOVERY_PREFIX[] PROGMEM = "home_assistant_discovery_prefix";
static const char DEFAULT_TRANSITION_PERIOD[] PROGMEM = "default_transition_period";
static const char WIFI_MODE[] PROGMEM = "wifi_mode";
static const char RF24_CHANNELS[] PROGMEM = "rf24_channels";
static const char RF24_LISTEN_CHANNEL[] PROGMEM = "rf24_listen_channel";
static const char RF24_POWER_LEVEL[] PROGMEM = "rf24_power_level";
static const char LED_MODE_WIFI_CONFIG[] PROGMEM = "led_mode_wifi_config";
static const char LED_MODE_WIFI_FAILED[] PROGMEM = "led_mode_wifi_failed";
static const char LED_MODE_OPERATING[] PROGMEM = "led_mode_operating";
static const char LED_MODE_PACKET[] PROGMEM = "led_mode_packet";
static const char RADIO_INTERFACE_TYPE[] PROGMEM = "radio_interface_type";
static const char DEVICE_IDS[] PROGMEM = "device_ids";
static const char GATEWAY_CONFIGS[] PROGMEM = "gateway_configs";
static const char GROUP_STATE_FIELDS[] PROGMEM = "group_state_fields";
static const char GROUP_ID_ALIASES[] PROGMEM = "group_id_aliases";
} // namespace SettingsKeys

class Settings {
public:
  Settings()
    : adminUsername(""),
      adminPassword(""),
      // CE and CSN pins from nrf24l01
      cePin(4),
      csnPin(CSN_DEFAULT_PIN),
      resetPin(0),
      ledPin(-2),
      radioInterfaceType(nRF24),
      packetRepeats(50),
      httpRepeatFactor(1),
      listenRepeats(3),
      discoveryPort(48899),
      mqttTopicPattern("milight/commands/:device_id/:device_type/:group_id"),
      mqttStateTopicPattern("milight/state/:device_id/:device_type/:group_id"),
      mqttClientStatusTopic("milight/client_status"),
      simpleMqttClientStatus(true),
      stateFlushInterval(10000),
      mqttStateRateLimit(500),
      mqttDebounceDelay(500),
      mqttRetain(true),
      packetRepeatThrottleThreshold(200),
      packetRepeatThrottleSensitivity(0),
      packetRepeatMinimum(3),
      enableAutomaticModeSwitching(false),
      ledModeWifiConfig(LEDStatus::LEDMode::FastToggle),
      ledModeWifiFailed(LEDStatus::LEDMode::On),
      ledModeOperating(LEDStatus::LEDMode::SlowBlip),
      ledModePacket(LEDStatus::LEDMode::Flicker),
      ledModePacketCount(3),
      hostname("milight-hub"),
      rf24PowerLevel(RF24PowerLevelHelpers::defaultValue()),
      rf24Channels(RF24ChannelHelpers::allValues()),
      groupStateFields(DEFAULT_GROUP_STATE_FIELDS),
      rf24ListenChannel(RF24Channel::RF24_LOW),
      packetRepeatsPerLoop(10),
      homeAssistantDiscoveryPrefix("homeassistant/"),
      wifiMode(WifiMode::G),
      wifiSsid(""),
      wifiPassword(""),
      wifiSsidSecondary(""),
      wifiPasswordSecondary(""),
      wifiDns(""),
      wifiPortalOnFail(true),
      defaultTransitionPeriod(500),
      groupIdAliasNextId(0),
      _autoRestartPeriod(0) {}

  ~Settings() = default;

  bool isAuthenticationEnabled() const;
  const String& getUsername() const;
  const String& getPassword() const;

  bool isAutoRestartEnabled();
  size_t getAutoRestartPeriod();

  // Loads the saved settings and aliases. An invalid field is skipped and keeps its default. If
  // the settings file is not a JSON object, the settings are left as they are, the aliases are
  // still loaded, and the result is false. The file is not rewritten in either case.
  static bool load(Settings& settings);

  // load() for use at boot. If the settings file is missing or damaged, it is first replaced by
  // the copy that save() keeps: without it the hub would run on defaults, with no login.
  static bool loadAtBoot(Settings& settings);
  static bool loadAliases(Settings& settings);

  static RadioInterfaceType typeFromString(const String& s);
  static String typeToString(RadioInterfaceType type);
  static std::vector<RF24Channel> defaultListenChannels();

  // Returns false if the settings and aliases were not both saved. Each file is then either the
  // old or the new one, never a partial one.
  bool save();
  // Returns false if memory ran out, so that keys are missing from the output
  bool serialize(Print& stream, const bool prettyPrint = false) const;
  // Resets every field to its default except the four passwords. patch() skips the "***"
  // sentinel, so a redacted document applied after this keeps the passwords currently in use.
  void resetPreservingPasswords();
  void updateDeviceIds(JsonArray arr);
  void updateGatewayConfigs(JsonArray arr);
  String patch(JsonObject obj);
  String validate(JsonObject obj) const;
  // Replaces and saves all settings: fields missing from the document return to their defaults,
  // except passwords and aliases, which are kept. Returns an error, with nothing changed in memory
  // or on disk, if the document is invalid or cannot be saved.
  String replaceFrom(Stream& stream);
  // The two steps of replaceFrom(), for settings inside a larger document. replaceAndSave()
  // expects validated settings and clears owner, the document that holds them.
  static String validateReplacement(JsonObject obj);
  bool replaceAndSave(JsonObject obj, JsonDocument& owner);
  String mqttServer();
  uint16_t mqttPort();
  std::map<String, GroupAlias>::const_iterator
  findAlias(MiLightRemoteType deviceType, uint16_t deviceId, uint8_t groupId);
  std::map<String, GroupAlias>::const_iterator findAliasById(size_t id);
  void addAlias(const char* alias, const BulbId& bulbId);
  bool deleteAlias(size_t id);

  String adminUsername;
  String adminPassword;
  uint8_t cePin;
  uint8_t csnPin;
  uint8_t resetPin;
  int8_t ledPin;
  RadioInterfaceType radioInterfaceType;
  size_t packetRepeats;
  size_t httpRepeatFactor;
  uint8_t listenRepeats;
  uint16_t discoveryPort;
  String _mqttServer;
  String mqttUsername;
  String mqttPassword;
  String mqttTopicPattern;
  String mqttUpdateTopicPattern;
  String mqttStateTopicPattern;
  String mqttClientStatusTopic;
  bool simpleMqttClientStatus;
  size_t stateFlushInterval;
  size_t mqttStateRateLimit;
  size_t mqttDebounceDelay;
  bool mqttRetain;
  size_t packetRepeatThrottleThreshold;
  size_t packetRepeatThrottleSensitivity;
  size_t packetRepeatMinimum;
  bool enableAutomaticModeSwitching;
  LEDStatus::LEDMode ledModeWifiConfig;
  LEDStatus::LEDMode ledModeWifiFailed;
  LEDStatus::LEDMode ledModeOperating;
  LEDStatus::LEDMode ledModePacket;
  size_t ledModePacketCount;
  String hostname;
  RF24PowerLevel rf24PowerLevel;
  std::vector<uint16_t> deviceIds;
  std::vector<RF24Channel> rf24Channels;
  std::vector<GroupStateField> groupStateFields;
  std::vector<std::shared_ptr<GatewayConfig>> gatewayConfigs;
  RF24Channel rf24ListenChannel;
  String wifiStaticIP;
  String wifiStaticIPNetmask;
  String wifiStaticIPGateway;
  String wifiSsid;
  String wifiPassword;
  String wifiSsidSecondary;
  String wifiPasswordSecondary;
  String wifiDns;
  bool wifiPortalOnFail;
  size_t packetRepeatsPerLoop;
  std::map<String, GroupAlias> groupIdAliases;
  std::map<uint32_t, BulbId> deletedGroupIdAliases;
  String homeAssistantDiscoveryPrefix;
  WifiMode wifiMode;
  uint16_t defaultTransitionPeriod;
  size_t groupIdAliasNextId;

  static WifiMode wifiModeFromString(const String& mode);
  static String wifiModeToString(WifiMode mode);

protected:
  size_t _autoRestartPeriod;

  void parseGroupIdAliases(JsonObject json);
  void dumpGroupIdAliases(JsonObject json);

  bool saveFiles(bool config, bool aliases);

  void applyFields(JsonObject obj);
  // Applies what is valid and removes the rest from obj. Returns true if every field was valid.
  bool patchValidFields(JsonObject obj);

  static String validateFields(JsonObject obj);
  static String validateWifiSsids(JsonObject obj, const String& currentSsid);

  static String validateStringLen(JsonObject obj, const __FlashStringHelper* key, size_t maxLen);
  static String validateRange(JsonObject obj, const __FlashStringHelper* key, long min, long max);
  static String
  validateEnum(JsonObject obj, const __FlashStringHelper* key, const char* const validValues[], size_t numValues);

  template <typename T> void setIfPresent(JsonObject obj, const __FlashStringHelper* key, T& var) {
    if (obj.containsKey(key)) {
      JsonVariant val = obj[key];

      // For booleans, parse string/int

      if (std::is_same<bool, T>::value) {
        if (val.is<bool>()) {
          var = val.as<bool>();
        }
        else if (val.is<const char*>()) {
          var = strcmp(val.as<const char*>(), "true") == 0;
        }
        else if (val.is<int>()) {
          var = val.as<int>() == 1;
        }
        else {
          var = false;
        }
      }
      else {
        var = val.as<T>();
      }
    }
  }
};

#endif
