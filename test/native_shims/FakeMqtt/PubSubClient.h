#pragma once

#include <Arduino.h>
#include <Client.h>

#include <functional>
#include <string>
#include <vector>

#ifndef MQTT_MAX_PACKET_SIZE
#define MQTT_MAX_PACKET_SIZE 768  // as in platformio.ini [base]
#endif

#define MQTT_CONNECTION_TIMEOUT     -4
#define MQTT_CONNECTION_LOST        -3
#define MQTT_CONNECT_FAILED         -2
#define MQTT_DISCONNECTED           -1
#define MQTT_CONNECTED               0
#define MQTT_CONNECT_BAD_PROTOCOL    1
#define MQTT_CONNECT_BAD_CLIENT_ID   2
#define MQTT_CONNECT_UNAVAILABLE     3
#define MQTT_CONNECT_BAD_CREDENTIALS 4
#define MQTT_CONNECT_UNAUTHORIZED    5

// The broker behind every PubSubClient. Tests read the messages and switch the faults.
namespace FakeBroker {

struct Message {
  std::string topic;
  std::string payload;
  bool retained;
};

inline std::vector<Message> messages;
inline bool online = true;
// The connection stays up, but nothing can be published
inline bool failPublish = false;

inline void reset() {
  messages.clear();
  online = true;
  failPublish = false;
}

}

class PubSubClient {
public:
  explicit PubSubClient(Client&) {}

  PubSubClient& setServer(const char*, uint16_t) { return *this; }
  PubSubClient& setSocketTimeout(uint16_t) { return *this; }
  PubSubClient& setCallback(std::function<void(char*, uint8_t*, unsigned int)>) { return *this; }

  bool connect(const char*) { return isConnected = FakeBroker::online; }
  bool connect(const char* id, const char*, const char*) { return connect(id); }
  bool connect(const char* id, const char*, uint8_t, bool, const char*) { return connect(id); }
  bool connect(const char* id, const char*, const char*, const char*, uint8_t, bool, const char*) {
    return connect(id);
  }
  void disconnect() { isConnected = false; }
  bool connected() { return isConnected = isConnected && FakeBroker::online; }
  int state() { return connected() ? MQTT_CONNECTED : MQTT_DISCONNECTED; }
  bool loop() { return connected(); }
  bool subscribe(const char*, uint8_t) { return connected(); }

  bool publish(const char* topic, const char* payload, bool retained) {
    if (!connected() || FakeBroker::failPublish) {
      return false;
    }
    FakeBroker::messages.push_back({topic, payload, retained});
    return true;
  }

  bool beginPublish(const char* topic, unsigned int, bool retained) { return publish(topic, "", retained); }
  size_t write(const uint8_t* buffer, size_t size) {
    if (!connected() || FakeBroker::failPublish) {
      return 0;
    }
    FakeBroker::messages.back().payload.append(reinterpret_cast<const char*>(buffer), size);
    return size;
  }
  int endPublish() { return 1; }

private:
  bool isConnected = false;
};
