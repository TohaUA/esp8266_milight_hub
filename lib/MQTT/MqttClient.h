#include <MiLightClient.h>
#include <Settings.h>
#include <PubSubClient.h>
#include <WiFiClient.h>
#include <MiLightRadioConfig.h>
#include <ESPId.h>
#include <map>
#include <pgmspace.h>

#ifndef MQTT_CONNECTION_ATTEMPT_FREQUENCY
#define MQTT_CONNECTION_ATTEMPT_FREQUENCY 5000
#endif

#ifndef MQTT_PACKET_CHUNK_SIZE
#define MQTT_PACKET_CHUNK_SIZE 128
#endif

#ifndef _MQTT_CLIENT_H
#define _MQTT_CLIENT_H

extern const std::map<int, const __FlashStringHelper*> MQTT_STATUS_STRINGS;

enum MqttConnectionStatus : int {
  ConnectionTimeout     = MQTT_CONNECTION_TIMEOUT,
  ConnectionLost        = MQTT_CONNECTION_LOST,
  ConnectFailed         = MQTT_CONNECT_FAILED,
  Disconnected          = MQTT_DISCONNECTED,
  Connected             = MQTT_CONNECTED,
  ConnectBadProtocol    = MQTT_CONNECT_BAD_PROTOCOL,
  ConnectBadClientId    = MQTT_CONNECT_BAD_CLIENT_ID,
  ConnectUnavailable    = MQTT_CONNECT_UNAVAILABLE,
  ConnectBadCredentials = MQTT_CONNECT_BAD_CREDENTIALS,
  ConnectUnauthorized   = MQTT_CONNECT_UNAUTHORIZED
};

class MqttClient {
public:
  using OnConnectFn = std::function<void()>;

  MqttClient(Settings& settings, MiLightClient*& milightClient);
  ~MqttClient();

  void begin();
  void handleClient();
  void reconnect();
  void sendUpdate(const MiLightRemoteConfig& remoteConfig, uint16_t deviceId, uint16_t groupId, const char* update);
  void sendState(const MiLightRemoteConfig& remoteConfig, uint16_t deviceId, uint16_t groupId, const char* update);
  // Returns false if the message could not be published
  bool send(const char* topic, const char* message, const bool retain = false);
  void onConnect(OnConnectFn fn);
  bool isConnected();
  MqttConnectionStatus getConnectionStatus();
  const __FlashStringHelper* getConnectionStatusString();

  String bindTopicString(const String& topicPattern, const BulbId& bulbId);

private:
  WiFiClient tcpClient;
  PubSubClient mqttClient;
  MiLightClient*& milightClient;
  Settings& settings;
  char* domain;
  unsigned long lastConnectAttempt;
  OnConnectFn onConnectFn;
  bool connected;

  void sendBirthMessage();
  bool connect();
  void subscribe();
  void publishCallback(char* topic, byte* payload, int length);
  void publish(
    const String& topic,
    const MiLightRemoteConfig& remoteConfig,
    uint16_t deviceId,
    uint16_t groupId,
    const char* update,
    const bool retain = false
  );

  String generateConnectionStatusMessage(const char* status);
};

#endif
