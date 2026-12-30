#pragma once

#include <Client.h>

// PubSubClient only stores a reference to it
class WiFiClient : public Client {
public:
  int connect(IPAddress, uint16_t) override { return 0; }
  int connect(const char*, uint16_t) override { return 0; }
  uint8_t connected() override { return 0; }
  void stop() override {}
  operator bool() override { return false; }
  int available() override { return 0; }
  int read() override { return -1; }
  int peek() override { return -1; }
  int read(uint8_t*, size_t) override { return -1; }
  size_t write(uint8_t) override { return 0; }
};
