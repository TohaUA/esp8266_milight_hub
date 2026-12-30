#pragma once

#include <Arduino.h>

// Never connected, enough for AboutHelper to compile
class ESP8266WiFiClass {
public:
  IPAddress localIP() { return IPAddress(); }
  IPAddress gatewayIP() { return IPAddress(); }
  IPAddress subnetMask() { return IPAddress(); }
  IPAddress dnsIP() { return IPAddress(); }
  String SSID() { return String(); }
  String macAddress() { return "00:00:00:00:00:00"; }
  int32_t RSSI() { return 0; }
};

inline ESP8266WiFiClass WiFi;
